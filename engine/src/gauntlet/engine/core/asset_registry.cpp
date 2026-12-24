#include "gauntlet/engine/core/asset_registry.hpp"
#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/json.hpp"
#include "gauntlet/engine/core/log.hpp"
#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_set>

namespace fs = std::filesystem;

const char* AssetProblemKindName(AssetProblemKind kind)
{
	switch (kind)
	{
	case AssetProblemKind::MISSING_REFERENCE: return "Missing reference";
	case AssetProblemKind::MISSING_PATH: return "Missing path";
	case AssetProblemKind::DUPLICATE_ID: return "Duplicate id";
	case AssetProblemKind::MISSING_SOURCE: return "Missing source";
	case AssetProblemKind::BAD_HEADER: return "Bad header";
	case AssetProblemKind::PATH_LOOKUP_FAILED: return "Path lookup failed";
	case AssetProblemKind::LOAD_FAILED: return "Load failed";
	case AssetProblemKind::DUPLICATE_NAME: return "Duplicate name";
	}
	return "?";
}

namespace
{
	constexpr const char* ASSETS_ROOT = "[assets]";
	constexpr i64 CACHE_FORMAT = 4;	// 3: .animation and .skeleton files can be binary; 4: shaders found by name

	struct ExtInfo
	{
		String type;
		AssetHeaderKind kind = AssetHeaderKind::NONE;
	};

	HashMap<String, ExtInfo>& Extensions()
	{
		static HashMap<String, ExtInfo> extensions;
		return extensions;
	}

	String Lower(String s)
	{
		for (char& c : s)
			if (c >= 'A' && c <= 'Z')
				c = char(c - 'A' + 'a');
		return s;
	}

	String FileNameOf(const String& path)
	{
		const SizeType slash = path.find_last_of("/\\");
		return slash == String::npos ? path : path.substr(slash + 1);
	}

	String ExtOf(const String& path)
	{
		const SizeType slash = path.find_last_of("/\\");
		const SizeType dot = path.find_last_of('.');
		if (dot == String::npos || (slash != String::npos && dot < slash))
			return String();
		return Lower(path.substr(dot));
	}

	const ExtInfo* FindExt(const String& path)
	{
		const auto it = Extensions().find(ExtOf(path));
		return it != Extensions().end() ? &it->second : nullptr;
	}

	struct Stamp
	{
		u64 mtime = 0;
		u64 size = 0;
		bool operator==(const Stamp& o) const { return mtime == o.mtime && size == o.size; }
	};

	struct RegistryState
	{
		HashMap<AssetId, AssetRecord> records;
		HashMap<String, Stamp> stamps;					// by file path
		HashMap<String, List<AssetId>> fileRecords;		// file path -> its record and subresources
		HashMap<String, AssetId> byPath;
		HashMap<String, AssetId> byPathLower;
		HashMap<String, AssetId> byName;					// lower-case file name -> a file found by name
		HashMap<AssetId, AssetId> formerIds;			// the header id a named file had -> its id now
		HashMap<AssetId, List<AssetId>> referencedBy;
		List<AssetProblem> scanProblems;				// found while scanning (duplicates, orphans, bad headers)
		List<AssetProblem> problems;					// scanProblems plus missing references
	};
	using StatePtr = std::shared_ptr<const RegistryState>;

	// A change the editor makes on disk after a scan: new ids for a file that lost a duplicate.
	struct Fix
	{
		String path;
		AssetHeaderKind headerKind = AssetHeaderKind::NONE;
		List<AssetId> ids;				// the ids the file must give up
	};

	struct ScanResult
	{
		std::shared_ptr<RegistryState> state;
		List<Fix> fixes;
		bool changed = false;
	};

	StatePtr s_state = std::make_shared<RegistryState>();
	List<AssetProblem> s_runtimeProblems;
	u64 s_revision = 1;
	bool s_writable = false;
	bool s_initialized = false;

	std::mutex s_pendingMutex;
	std::thread s_thread;
	std::atomic<bool> s_scanning{ false };
	std::unique_ptr<ScanResult> s_pending;
	u64 s_pendingBase = 0;
	std::chrono::steady_clock::time_point s_lastScan;
	List<AssetRegistry::MoveListener> s_moveListeners;

	u64 FileTime(const fs::path& path)
	{
		std::error_code ec;
		const auto time = fs::last_write_time(path, ec);
		return ec ? 0 : static_cast<u64>(time.time_since_epoch().count());
	}

	String ReadText(const fs::path& path)
	{
		std::ifstream stream(path, std::ios::binary);
		if (!stream)
			return String();
		std::stringstream buffer;
		buffer << stream.rdbuf();
		return buffer.str();
	}

	bool StartsWith(std::string_view s, std::string_view prefix)
	{
		return s.size() >= prefix.size() && s.substr(0, prefix.size()) == prefix;
	}

	// Collects the ids and asset paths a JSON value refers to. A reference object is
	// { "uuid": "...", "path": "..." }: its path is only a hint, so it isn't counted on its own
	// unless the id is empty (an old-style or not yet converted reference).
	void CollectReferences(const JsonValue& value, AssetRecord& rec)
	{
		if (value.IsObject())
		{
			AssetId id;
			const JsonValue uuid = value["uuid"];
			const bool isReference = uuid.IsString() && AssetId::Parse(uuid.GetStringView(), id);
			if (isReference)
				rec.references.push_back(id);
			value.ForEachMember([&](std::string_view key, JsonValue member)
			{
				if (key == "uuid" || (isReference && key == "path"))
					return;
				// "assetUuid" and the like: an id stored next to a path.
				AssetId other;
				if (key.size() > 4 && key.substr(key.size() - 4) == "Uuid" && AssetId::Parse(member.GetStringView(), other))
				{
					rec.references.push_back(other);
					return;
				}
				CollectReferences(member, rec);
			});
		}
		else if (value.IsArray())
		{
			value.ForEachElement([&](JsonValue element) { CollectReferences(element, rec); });
		}
		else if (value.IsString())
		{
			const std::string_view s = value.GetStringView();
			if (StartsWith(s, "[assets]/"))
				rec.pathReferences.emplace_back(s);
			else if (StartsWith(s, "uuid:"))
			{
				AssetId id;
				if (AssetId::Parse(s.substr(5), id))
					rec.references.push_back(id);
			}
		}
	}

	// "[assets]/..." string literals in a script, which the script loads by path. Ones built at
	// runtime ("...%(name).gameobject") can't be followed and are left out.
	void CollectScriptPaths(const String& text, AssetRecord& rec)
	{
		static constexpr std::string_view open = "\"[assets]/";
		SizeType pos = 0;
		while ((pos = text.find(open, pos)) != String::npos)
		{
			const SizeType start = pos + 1;
			const SizeType end = text.find('"', start);
			if (end == String::npos)
				break;
			const String literal = text.substr(start, end - start);
			if (literal.find("%(") == String::npos && literal.find('\n') == String::npos && FindExt(literal))
				rec.pathReferences.push_back(literal);
			pos = end + 1;
		}
	}

	void Dedupe(AssetRecord& rec)
	{
		std::sort(rec.references.begin(), rec.references.end());
		rec.references.erase(std::unique(rec.references.begin(), rec.references.end()), rec.references.end());
		rec.references.erase(std::remove(rec.references.begin(), rec.references.end(), rec.id), rec.references.end());
		std::sort(rec.pathReferences.begin(), rec.pathReferences.end());
		rec.pathReferences.erase(std::unique(rec.pathReferences.begin(), rec.pathReferences.end()), rec.pathReferences.end());
		rec.pathReferences.erase(std::remove(rec.pathReferences.begin(), rec.pathReferences.end(), rec.path), rec.pathReferences.end());
	}

	// Reads one file's header and references. [out] gets the file's record first, then its
	// subresources.
	void ScanFile(const String& path, const fs::path& full, const ExtInfo& ext, const Stamp& stamp,
		List<AssetRecord>& out, List<AssetProblem>& problems)
	{
		AssetRecord rec;
		rec.path = path;
		rec.type = ext.type;
		rec.kind = ext.kind;
		rec.mtime = stamp.mtime;
		rec.size = stamp.size;

		AssetHeader header;
		bool hasHeader = false;
		List<AssetRecord> subs;

		switch (ext.kind)
		{
		case AssetHeaderKind::JSON:
		{
			const String text = ReadText(full);
			// Types with a binary form too (.animation, .skeleton): the binary header, no references.
			if (text.compare(0, 4, "GRES") == 0)
			{
				std::ifstream stream(full, std::ios::binary);
				hasHeader = stream && AssetFile::ReadBinaryHeader(stream, &header) && header.IsValid();
				if (!hasHeader)
					problems.push_back({ AssetProblemKind::BAD_HEADER, AssetId(), path, "The binary header has no valid uuid" });
				break;
			}
			String error;
			const JsonDocument doc = JsonDocument::Parse(text, &error);
			if (!doc)
			{
				problems.push_back({ AssetProblemKind::BAD_HEADER, AssetId(), path, "Not valid JSON: " + error });
				break;
			}
			const JsonValue root = doc.Root();
			const JsonValue meta = root["meta"];
			if (meta.Exists())
			{
				hasHeader = AssetHeader::Read(meta, header);
				if (!hasHeader)
					problems.push_back({ AssetProblemKind::BAD_HEADER, AssetId(), path, "The \"meta\" header has no valid uuid" });
			}
			root.ForEachMember([&](std::string_view key, JsonValue member)
			{
				if (key == "meta" || key == "payloads")
					return;
				if (key == "resources" && member.IsArray())
				{
					member.ForEachElement([&](JsonValue entry)
					{
						AssetRecord sub;
						if (!AssetId::Parse(entry["uuid"].GetStringView(), sub.id))
						{
							problems.push_back({ AssetProblemKind::BAD_HEADER, AssetId(), path, "A subresource without a valid uuid" });
							return;
						}
						sub.type = entry["type"].GetString();
						sub.name = entry["name"].GetString();
						sub.path = path;
						sub.kind = AssetHeaderKind::JSON;
						sub.mtime = stamp.mtime;
						CollectReferences(entry["data"], sub);
						subs.push_back(sub);
					});
					return;
				}
				CollectReferences(member, rec);
			});
			break;
		}

		case AssetHeaderKind::BINARY:
		{
			std::ifstream stream(full, std::ios::binary);
			hasHeader = stream && AssetFile::ReadBinaryHeader(stream, &header) && header.IsValid();
			break;
		}

		case AssetHeaderKind::COMMENT:
		{
			std::ifstream stream(full, std::ios::binary);
			String line;
			if (stream && std::getline(stream, line))
				hasHeader = AssetFile::ReadCommentHeader(line, header);
			break;
		}

		case AssetHeaderKind::NAMED:
		{
			// Found by its file name. A header left from before is only read for the id it had,
			// which references written then still use. Scripts may load other files by literal paths.
			const String text = ReadText(full);
			AssetHeader former;
			if (AssetFile::ReadCommentHeader(text, former))
				rec.formerId = former.id;
			if (ExtOf(path) == ".wren")
				CollectScriptPaths(text, rec);
			break;
		}

		case AssetHeaderKind::EXTERNAL:
		{
			// No header: found by its path. Scripts may load other files by literal paths.
			if (ExtOf(path) == ".wren")
				CollectScriptPaths(ReadText(full), rec);
			break;
		}

		default:
			break;
		}

		if (ext.kind == AssetHeaderKind::NAMED)
			rec.id = AssetId::FromName(FileNameOf(path));
		else if (hasHeader)
		{
			rec.id = header.id;
			if (!header.type.empty())
				rec.type = header.type;
			rec.sourcePath = header.sourcePath;
			rec.sourceKey = header.sourceKey;
		}
		else
		{
			rec.legacy = ext.kind != AssetHeaderKind::EXTERNAL;
			rec.id = AssetId::FromLegacyPath(path);
		}

		for (AssetRecord& sub : subs)
		{
			sub.parent = rec.id;
			rec.subresources.push_back(sub.id);
			Dedupe(sub);
		}
		Dedupe(rec);
		out.push_back(rec);
		out.insert(out.end(), subs.begin(), subs.end());
	}

	void AddIndex(RegistryState& state, const AssetRecord& rec)
	{
		if (rec.IsSubresource())
			return;
		state.byPath[rec.path] = rec.id;
		state.byPathLower[Lower(rec.path)] = rec.id;
		if (rec.IsNamed())
		{
			// Two files with one name: the one whose id is the name's keeps it (see Build).
			const String name = Lower(FileNameOf(rec.path));
			if (rec.id == AssetId::FromName(name) || state.byName.find(name) == state.byName.end())
				state.byName[name] = rec.id;
			if (rec.formerId.IsValid())
				state.formerIds[rec.formerId] = rec.id;
		}
	}

	// What a reference names: the id itself, or the named file that had it as its header id.
	AssetId Canonical(const RegistryState& state, const AssetId& id)
	{
		if (state.records.find(id) != state.records.end())
			return id;
		const auto former = state.formerIds.find(id);
		return former != state.formerIds.end() ? former->second : id;
	}

	// Rebuilds the indexes and the reference problems from the records.
	void Finalize(RegistryState& state)
	{
		state.byPath.clear();
		state.byPathLower.clear();
		state.byName.clear();
		state.formerIds.clear();
		state.referencedBy.clear();
		state.fileRecords.clear();
		for (const auto& [id, rec] : state.records)
		{
			AddIndex(state, rec);
			state.fileRecords[rec.path].push_back(id);
		}

		state.problems = state.scanProblems;
		for (const auto& [id, rec] : state.records)
		{
			for (const AssetId& written : rec.references)
			{
				const AssetId ref = Canonical(state, written);
				state.referencedBy[ref].push_back(id);
				if (state.records.find(ref) == state.records.end())
					state.problems.push_back({ AssetProblemKind::MISSING_REFERENCE, ref, rec.DisplayPath(), "Refers to an id no asset has" });
			}
			for (const String& path : rec.pathReferences)
			{
				if (state.byPath.find(path) != state.byPath.end())
					continue;
				std::error_code ec;
				if (!fs::exists(fs::u8path(File::GetPath(path)), ec))
					state.problems.push_back({ AssetProblemKind::MISSING_PATH, AssetId(), rec.DisplayPath(), "Refers to " + path + ", which doesn't exist" });
			}
			if (!rec.sourcePath.empty() && state.byPath.find(rec.sourcePath) == state.byPath.end())
				state.problems.push_back({ AssetProblemKind::MISSING_SOURCE, id, rec.path, "Imported from " + rec.sourcePath + ", which is gone" });
		}
		for (auto& [id, list] : state.referencedBy)
			std::sort(list.begin(), list.end(), [&](const AssetId& a, const AssetId& b)
			{
				return state.records.at(a).DisplayPath() < state.records.at(b).DisplayPath();
			});
	}

	ScanResult Build(const StatePtr& previous, bool allowFixes)
	{
		ScanResult result;
		result.state = std::make_shared<RegistryState>();
		RegistryState& state = *result.state;

		const fs::path root = fs::u8path(File::GetPath(ASSETS_ROOT));
		std::error_code ec;
		if (!fs::is_directory(root, ec))
			return result;

		const String rootText = root.generic_u8string();
		List<AssetRecord> scanned;

		for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec))
		{
			if (ec)
				break;
			if (!it->is_regular_file(ec))
				continue;
			const fs::path& full = it->path();
			// The path below the root by string: fs::relative canonicalises every path, which on
			// Windows asks the file system about each folder (seconds for a project).
			String rel = full.generic_u8string();
			rel = rel.size() > rootText.size() ? rel.substr(rootText.size() + 1) : String();
			const String path = String(ASSETS_ROOT) + "/" + rel;
			const ExtInfo* ext = FindExt(path);
			if (!ext || ext->kind == AssetHeaderKind::NONE)
				continue;

			// The directory entry already has the time and size (no extra call per file on Windows).
			Stamp stamp;
			const auto writeTime = it->last_write_time(ec);
			stamp.mtime = ec ? 0 : static_cast<u64>(writeTime.time_since_epoch().count());
			stamp.size = static_cast<u64>(it->file_size(ec));
			state.stamps[path] = stamp;

			// Unchanged since the last scan (or the cache): keep what was read then.
			const auto prevStamp = previous->stamps.find(path);
			const auto prevFile = previous->fileRecords.find(path);
			if (prevStamp != previous->stamps.end() && prevStamp->second == stamp && prevFile != previous->fileRecords.end())
			{
				bool complete = true;
				List<AssetRecord> reused;
				for (const AssetId& id : prevFile->second)
				{
					const auto rec = previous->records.find(id);
					if (rec == previous->records.end()) { complete = false; break; }
					reused.push_back(rec->second);
				}
				// Losers of a duplicate were given a stand-in id; read them again.
				if (complete)
				{
					std::stable_sort(reused.begin(), reused.end(), [](const AssetRecord& a, const AssetRecord& b) { return !a.IsSubresource() && b.IsSubresource(); });
					scanned.insert(scanned.end(), reused.begin(), reused.end());
					continue;
				}
			}

			result.changed = true;
			ScanFile(path, full, *ext, stamp, scanned, state.scanProblems);
		}
		if (previous->stamps.size() != state.stamps.size())
			result.changed = true;

		// Group by id. A file copied outside the editor shares its ids with the original: the one
		// the registry last saw at that id keeps it, otherwise the alphabetically first path.
		HashMap<AssetId, List<SizeType>> byId;
		for (SizeType i = 0; i < scanned.size(); i++)
			byId[scanned[i].id].push_back(i);

		std::unordered_set<String> losers;
		for (auto& [id, indices] : byId)
		{
			if (indices.size() < 2)
				continue;
			SizeType winner = indices[0];
			const auto prev = previous->records.find(id);
			for (SizeType i : indices)
			{
				if (prev != previous->records.end() && scanned[i].path == prev->second.path)
				{
					winner = i;
					break;
				}
				if (scanned[i].path < scanned[winner].path)
					winner = i;
			}
			for (SizeType i : indices)
			{
				if (i == winner || scanned[i].path == scanned[winner].path)
					continue;
				if (scanned[i].IsNamed())
				{
					// Found by name: there's no header to give it a new id in, so it stays unfound
					// (under a stand-in id) until one of the two is renamed.
					state.scanProblems.push_back({ AssetProblemKind::DUPLICATE_NAME, id, scanned[i].path,
						"Has the same name as " + scanned[winner].path + "; rename one, only " + scanned[winner].path + " is found by it" });
					scanned[i].id = AssetId::Derive(id, scanned[i].path);
					continue;
				}
				losers.insert(scanned[i].path);
				state.scanProblems.push_back({ AssetProblemKind::DUPLICATE_ID, id, scanned[i].path,
					"Has the same id as " + scanned[winner].path + (allowFixes ? "; given a new one" : "") });
			}
		}

		// The losing files get stand-in ids for now (derived, so this run can still find them by
		// path); the editor writes real new ones into them.
		HashMap<String, Fix> loserFixes;
		for (AssetRecord& rec : scanned)
		{
			if (!losers.count(rec.path))
				continue;
			Fix& fix = loserFixes[rec.path];
			fix.path = rec.path;
			fix.headerKind = rec.kind;
			fix.ids.push_back(rec.id);
			const AssetId standIn = AssetId::Derive(rec.id, rec.path);
			if (rec.IsSubresource())
				rec.parent = AssetId::Derive(rec.parent, rec.path);
			for (AssetId& sub : rec.subresources)
				sub = AssetId::Derive(sub, rec.path);
			rec.id = standIn;
		}
		for (auto& [path, fix] : loserFixes)
			result.fixes.push_back(fix);

		for (AssetRecord& rec : scanned)
			state.records[rec.id] = std::move(rec);
		Finalize(state);
		return result;
	}

	// Cache ------------------------------------------------------------------

	String CachePath()
	{
		const String dir = File::GetProjectDir();
		return dir.empty() ? String() : dir + "/user/asset_cache.json";
	}

	void WriteRecord(JsonMutValue obj, const AssetRecord& rec)
	{
		obj.Set("uuid", rec.id.ToString());
		obj.Set("type", rec.type);
		obj.Set("kind", i64(rec.kind));
		if (rec.IsSubresource())
		{
			obj.Set("parent", rec.parent.ToString());
			obj.Set("name", rec.name);
		}
		if (!rec.sourcePath.empty())
		{
			obj.Set("sourcePath", rec.sourcePath);
			obj.Set("sourceKey", rec.sourceKey);
		}
		if (rec.legacy)
			obj.Set("legacy", true);
		if (rec.formerId.IsValid())
			obj.Set("formerId", rec.formerId.ToString());
		if (!rec.references.empty())
		{
			JsonMutValue refs = obj.AddArray("refs");
			for (const AssetId& id : rec.references)
				refs.Push(id.ToString());
		}
		if (!rec.pathReferences.empty())
		{
			JsonMutValue refs = obj.AddArray("pathRefs");
			for (const String& path : rec.pathReferences)
				refs.Push(path);
		}
	}

	bool ReadRecord(const JsonValue& obj, AssetRecord& rec)
	{
		if (!AssetId::Parse(obj["uuid"].GetStringView(), rec.id))
			return false;
		rec.type = obj["type"].GetString();
		rec.kind = static_cast<AssetHeaderKind>(obj["kind"].GetInt());
		AssetId::Parse(obj["parent"].GetStringView(), rec.parent);
		rec.name = obj["name"].GetString();
		rec.sourcePath = obj["sourcePath"].GetString();
		rec.sourceKey = obj["sourceKey"].GetString();
		rec.legacy = obj["legacy"].GetBool();
		AssetId::Parse(obj["formerId"].GetStringView(), rec.formerId);
		obj["refs"].ForEachElement([&](JsonValue v) { AssetId id; if (AssetId::Parse(v.GetStringView(), id)) rec.references.push_back(id); });
		obj["pathRefs"].ForEachElement([&](JsonValue v) { rec.pathReferences.push_back(v.GetString()); });
		return true;
	}

	StatePtr LoadCache()
	{
		auto state = std::make_shared<RegistryState>();
		const String path = CachePath();
		if (path.empty() || !File::Exists(path))
			return state;
		const JsonDocument doc = JsonDocument::ParseFile(path);
		if (!doc || doc.Root()["format"].GetInt() != CACHE_FORMAT)
			return state;
		doc.Root()["files"].ForEachElement([&](JsonValue file)
		{
			const String filePath = file["path"].GetString();
			// A file whose type changed format since (binary to JSON) is read again.
			const ExtInfo* ext = FindExt(filePath);
			bool stale = false;
			file["records"].ForEachElement([&](JsonValue r)
			{
				stale |= ext && !r["parent"].GetStringView().size() && static_cast<AssetHeaderKind>(r["kind"].GetInt()) != ext->kind;
			});
			if (stale)
				return;
			Stamp stamp;
			stamp.mtime = file["mtime"].GetUint();
			stamp.size = file["size"].GetUint();
			List<AssetId> ids;
			file["records"].ForEachElement([&](JsonValue r)
			{
				AssetRecord rec;
				if (!ReadRecord(r, rec))
					return;
				rec.path = filePath;
				rec.mtime = stamp.mtime;
				rec.size = stamp.size;
				ids.push_back(rec.id);
				state->records[rec.id] = rec;
			});
			for (const AssetId& id : ids)
			{
				AssetRecord& rec = state->records[id];
				if (rec.IsSubresource())
					state->records[rec.parent].subresources.push_back(id);
			}
			state->stamps[filePath] = stamp;
			state->fileRecords[filePath] = ids;
		});
		return state;
	}

	void SaveCache(const RegistryState& state)
	{
		const String path = CachePath();
		if (path.empty())
			return;
		std::error_code ec;
		fs::create_directories(fs::u8path(File::GetPath(path)).parent_path(), ec);

		JsonWriter writer;
		JsonMutValue root = writer.Root();
		root.Set("format", CACHE_FORMAT);
		root.Set("note", "Rebuilt by scanning the assets; safe to delete.");
		JsonMutValue files = root.AddArray("files");

		List<String> paths;
		for (const auto& [filePath, stamp] : state.stamps)
			paths.push_back(filePath);
		std::sort(paths.begin(), paths.end());
		for (const String& filePath : paths)
		{
			const auto ids = state.fileRecords.find(filePath);
			if (ids == state.fileRecords.end())
				continue;
			const Stamp& stamp = state.stamps.at(filePath);
			JsonMutValue file = files.PushObject();
			file.Set("path", filePath);
			file.Set("mtime", stamp.mtime);
			file.Set("size", stamp.size);
			JsonMutValue records = file.AddArray("records");
			for (const AssetId& id : ids->second)
			{
				const auto rec = state.records.find(id);
				if (rec != state.records.end())
					WriteRecord(records.PushObject(), rec->second);
			}
		}
		writer.WriteFile(path, false);
	}

	// Package registry -------------------------------------------------------

	bool LoadPackageRegistry(RegistryState& state)
	{
		const String path = String(ASSETS_ROOT) + "/registry.json";
		if (!File::Exists(path))
			return false;
		const JsonDocument doc = JsonDocument::ParseFile(path);
		if (!doc)
			return false;
		doc.Root()["assets"].ForEachElement([&](JsonValue entry)
		{
			AssetRecord rec;
			if (!AssetId::Parse(entry["uuid"].GetStringView(), rec.id))
				return;
			rec.type = entry["type"].GetString();
			rec.path = entry["path"].GetString();
			rec.kind = static_cast<AssetHeaderKind>(entry["kind"].GetInt());
			AssetId::Parse(entry["parent"].GetStringView(), rec.parent);
			rec.name = entry["name"].GetString();
			rec.legacy = entry["legacy"].GetBool();
			AssetId::Parse(entry["formerId"].GetStringView(), rec.formerId);
			state.records[rec.id] = rec;
		});
		for (auto& [id, rec] : state.records)
			if (rec.IsSubresource())
				state.records[rec.parent].subresources.push_back(id);
		for (const auto& [id, rec] : state.records)
		{
			AddIndex(state, rec);
			state.fileRecords[rec.path].push_back(id);
		}
		return true;
	}

	// Applying changes -------------------------------------------------------

	void Publish(std::shared_ptr<RegistryState> state)
	{
		// Two files with one name are an error the console shows once, when the scan first finds it
		// (at start, or after a file was copied or renamed outside the editor).
		std::unordered_set<String> known;
		for (const AssetProblem& p : s_state->problems)
			if (p.kind == AssetProblemKind::DUPLICATE_NAME)
				known.insert(p.path);
		for (const AssetProblem& p : state->problems)
			if (p.kind == AssetProblemKind::DUPLICATE_NAME && !known.count(p.path))
				GAUNTLET_LOGE("{}: {}", p.path, p.detail);
		s_state = std::move(state);
		s_revision++;
	}

	std::shared_ptr<RegistryState> CopyState()
	{
		return std::make_shared<RegistryState>(*s_state);
	}

	// Writes new ids into the files that lost a duplicate.
	bool ApplyFixes(const List<Fix>& fixes)
	{
		bool any = false;
		for (const Fix& fix : fixes)
		{
			if (fix.headerKind == AssetHeaderKind::JSON)
			{
				// Every id the file owns (its own and its subresources') appears as text in it,
				// in the header, the resources section and its references to its own resources.
				String text = ReadText(fs::u8path(File::GetPath(fix.path)));
				for (const AssetId& id : fix.ids)
				{
					const String from = id.ToString();
					const String to = AssetId::Generate().ToString();
					for (SizeType pos = text.find(from); pos != String::npos; pos = text.find(from, pos + to.size()))
						text.replace(pos, from.size(), to);
				}
				if (!WriteFileAtomic(fix.path, text))
					continue;
			}
			else
			{
				AssetHeader header;
				if (!AssetFile::ReadHeader(fix.path, fix.headerKind, header))
					continue;
				header.id = AssetId::Generate();
				if (!AssetFile::RewriteHeader(fix.path, fix.headerKind, header))
					continue;
			}
			GAUNTLET_LOGW("{} had the same id as another asset (copied outside the editor?); gave it a new one", fix.path);
			any = true;
		}
		return any;
	}

	void ScanNow()
	{
		ScanResult result = Build(s_state, s_writable);
		const List<Fix> fixes = result.fixes;
		Publish(result.state);
		if (s_writable && !fixes.empty() && ApplyFixes(fixes))
			Publish(Build(s_state, false).state);
	}

	void JoinThread()
	{
		if (s_thread.joinable())
			s_thread.join();
	}

	// Re-reads one file (and its subresources) into a copy of the state.
	void RescanFile(const String& path)
	{
		auto state = CopyState();
		const auto old = state->fileRecords.find(path);
		if (old != state->fileRecords.end())
		{
			for (const AssetId& id : old->second)
				state->records.erase(id);
		}
		state->stamps.erase(path);

		const fs::path full = fs::u8path(File::GetPath(path));
		std::error_code ec;
		const ExtInfo* ext = FindExt(path);
		if (ext && ext->kind != AssetHeaderKind::NONE && fs::is_regular_file(full, ec))
		{
			Stamp stamp;
			stamp.mtime = FileTime(full);
			stamp.size = static_cast<u64>(fs::file_size(full, ec));
			List<AssetRecord> scanned;
			ScanFile(path, full, *ext, stamp, scanned, state->scanProblems);
			for (AssetRecord& rec : scanned)
			{
				const auto clash = state->records.find(rec.id);
				if (clash != state->records.end() && clash->second.path != path)
				{
					// Saved under an id another file has (or named like it): keep the other, and say so.
					if (rec.IsNamed())
						state->scanProblems.push_back({ AssetProblemKind::DUPLICATE_NAME, rec.id, path, "Has the same name as " + clash->second.path + "; rename one" });
					else
						state->scanProblems.push_back({ AssetProblemKind::DUPLICATE_ID, rec.id, path, "Has the same id as " + clash->second.path });
					continue;
				}
				state->records[rec.id] = std::move(rec);
			}
			state->stamps[path] = stamp;
		}
		Finalize(*state);
		Publish(state);
	}
}

// AssetRegistry --------------------------------------------------------------

void AssetRegistry::RegisterExtension(const String& ext, const String& type, AssetHeaderKind kind)
{
	String key = Lower(ext);
	if (!key.empty() && key[0] != '.')
		key = "." + key;
	Extensions()[key] = ExtInfo{ type, kind };
}

AssetHeaderKind AssetRegistry::GetHeaderKind(const String& path)
{
	const ExtInfo* ext = FindExt(path);
	return ext ? ext->kind : AssetHeaderKind::NONE;
}

String AssetRegistry::GetTypeForPath(const String& path)
{
	const ExtInfo* ext = FindExt(path);
	return ext ? ext->type : String();
}

void AssetRegistry::Initialize()
{
	if (s_initialized)
		return;
	s_initialized = true;

	const auto start = std::chrono::steady_clock::now();
	if (File::IsPackaged())
	{
		auto state = std::make_shared<RegistryState>();
		if (LoadPackageRegistry(*state))
		{
			Publish(state);
			GAUNTLET_LOGI("Asset registry: {} assets from the package", s_state->records.size());
			return;
		}
	}

	s_state = LoadCache();
	ScanNow();
	s_lastScan = std::chrono::steady_clock::now();
	const double ms = std::chrono::duration<double, std::milli>(s_lastScan - start).count();

	SizeType legacy = 0;
	for (const auto& [id, rec] : s_state->records)
		if (rec.legacy)
			legacy++;
	GAUNTLET_LOGI("Asset registry: {} assets ({} without a header yet), {} problems, in {:.0f} ms",
		s_state->records.size(), legacy, s_state->problems.size(), ms);
	if (!File::IsPackaged())
		SaveCache(*s_state);
}

void AssetRegistry::Shutdown()
{
	JoinThread();
	if (s_initialized && !File::IsPackaged())
		SaveCache(*s_state);
}

void AssetRegistry::Scan()
{
	JoinThread();
	ScanNow();
	s_lastScan = std::chrono::steady_clock::now();
}

void AssetRegistry::Update(f64 minSeconds)
{
	if (!s_initialized || File::IsPackaged())
		return;

	// Hand over a finished background scan, unless the registry changed since it started (then
	// its picture may be older than ours; the next one will catch up).
	std::unique_ptr<ScanResult> done;
	{
		std::lock_guard<std::mutex> lock(s_pendingMutex);
		done = std::move(s_pending);
	}
	if (done)
	{
		JoinThread();
		if (s_pendingBase == s_revision && (done->changed || !done->fixes.empty()))
		{
			const List<Fix> fixes = done->fixes;
			Publish(done->state);
			if (s_writable && !fixes.empty() && ApplyFixes(fixes))
				ScanNow();
		}
	}

	const auto now = std::chrono::steady_clock::now();
	if (s_scanning || std::chrono::duration<f64>(now - s_lastScan).count() < minSeconds)
		return;

	JoinThread();
	s_scanning = true;
	s_lastScan = now;
	s_pendingBase = s_revision;
	StatePtr snapshot = s_state;
	const bool writable = s_writable;
	s_thread = std::thread([snapshot, writable]()
	{
		auto result = std::make_unique<ScanResult>(Build(snapshot, writable));
		{
			std::lock_guard<std::mutex> lock(s_pendingMutex);
			s_pending = std::move(result);
		}
		s_scanning = false;
	});
}

void AssetRegistry::SetWritable(bool writable)
{
	s_writable = writable;
}

const AssetRecord* AssetRegistry::Find(const AssetId& id)
{
	auto it = s_state->records.find(id);
	if (it == s_state->records.end())
	{
		// The header id a shader had before shaders were found by name.
		const auto former = s_state->formerIds.find(id);
		if (former == s_state->formerIds.end())
			return nullptr;
		it = s_state->records.find(former->second);
	}
	return it != s_state->records.end() ? &it->second : nullptr;
}

const AssetRecord* AssetRegistry::FindByName(const String& fileName)
{
	const auto it = s_state->byName.find(Lower(fileName));
	return it != s_state->byName.end() ? Find(it->second) : nullptr;
}

List<String> AssetRegistry::GetUsers(const String& path)
{
	const StatePtr state = s_state;	// stays alive while this reads it
	const String normal = NormalizePath(path);
	auto inside = [&](const String& p)
	{
		return p == normal || (p.size() > normal.size() && StartsWith(p, normal) && p[normal.size()] == '/');
	};

	std::unordered_set<String> users;
	List<String> names;	// the files found by name that are going, lower case
	List<String> modules;	// the scripts that are going, as an import names them: import "player"
	for (const auto& [id, rec] : state->records)
	{
		if (!inside(rec.path))
			continue;
		const auto refs = state->referencedBy.find(id);
		if (refs != state->referencedBy.end())
		{
			for (const AssetId& user : refs->second)
			{
				const auto it = state->records.find(user);
				if (it != state->records.end() && !inside(it->second.path))
					users.insert(it->second.path);
			}
		}
		if (rec.IsNamed() && !rec.IsSubresource())
		{
			const String name = Lower(FileNameOf(rec.path));
			names.push_back(name);
			if (ExtOf(name) == ".wren")
				modules.push_back("import \"" + name.substr(0, name.size() - 5) + "\"");
		}
	}
	for (const auto& [id, rec] : state->records)
	{
		if (rec.IsSubresource() || inside(rec.path))
			continue;
		for (const String& ref : rec.pathReferences)
			if (inside(ref))
				users.insert(rec.path);
		if (names.empty() || !rec.IsNamed() || users.count(rec.path))
			continue;
		const String text = Lower(ReadText(fs::u8path(File::GetPath(rec.path))));
		bool uses = false;
		for (const String& name : names)
			uses |= text.find("\"" + name + "\"") != String::npos || text.find("/" + name + "\"") != String::npos;
		if (ExtOf(rec.path) == ".wren")
			for (const String& module : modules)
				uses |= text.find(module) != String::npos;
		if (uses)
			users.insert(rec.path);
	}
	List<String> out(users.begin(), users.end());
	std::sort(out.begin(), out.end());
	return out;
}

String AssetRegistry::NameTakenBy(const String& path)
{
	const String normal = NormalizePath(path);
	if (GetHeaderKind(normal) != AssetHeaderKind::NAMED)
		return String();
	const AssetRecord* rec = FindByName(FileNameOf(normal));
	return rec && Lower(rec->path) != Lower(normal) ? rec->path : String();
}

const AssetRecord* AssetRegistry::FindByPath(const String& path)
{
	const String normal = NormalizePath(path);
	auto it = s_state->byPath.find(normal);
	if (it == s_state->byPath.end())
	{
		it = s_state->byPathLower.find(Lower(normal));
		if (it == s_state->byPathLower.end())
			return nullptr;
	}
	return Find(it->second);
}

AssetId AssetRegistry::Resolve(const String& pathOrId)
{
	if (pathOrId.empty())
		return AssetId();
	std::string_view text = pathOrId;
	if (StartsWith(text, "uuid:"))
		return AssetId::FromString(text.substr(5));
	if (text.size() == 36 && text[8] == '-' && text[0] != '[')
	{
		AssetId id;
		if (AssetId::Parse(text, id))
			return id;
	}

	String normal = NormalizePath(pathOrId);
	// "file#name": a subresource by its container and name.
	const SizeType hash = normal.rfind('#');
	if (hash != String::npos && normal.find('/', hash) == String::npos)
	{
		const AssetRecord* container = FindByPath(normal.substr(0, hash));
		if (!container)
			return AssetId();
		const String name = normal.substr(hash + 1);
		for (const AssetId& sub : container->subresources)
		{
			const AssetRecord* rec = Find(sub);
			if (rec && rec->name == name)
				return sub;
		}
		return AssetId();
	}

	if (const AssetRecord* rec = FindByPath(normal))
		return rec->id;

	// A bare file name ("Sky.shader"): a file found by its name.
	if (normal.find('/') == String::npos && normal.find('[') == String::npos)
	{
		if (const AssetRecord* rec = FindByName(normal))
			return rec->id;
	}

	// Made since the last scan (a file a script or the editor just wrote): read it now.
	if (s_initialized && !File::IsPackaged() && FindExt(normal) && File::Exists(normal))
	{
		RescanFile(normal);
		if (const AssetRecord* rec = FindByPath(normal))
			return rec->id;
	}
	return AssetId();
}

String AssetRegistry::PersistentId(const String& path)
{
	if (path.empty())
		return String();
	const AssetRecord* rec = FindByPath(path);
	return rec && !rec->IsPathBased() && !rec->IsSubresource() ? rec->id.ToString() : String();
}

String AssetRegistry::FollowId(const String& uuid, const String& pathHint)
{
	const AssetRecord* rec = Find(AssetId::FromString(uuid));
	return rec && !rec->IsSubresource() ? rec->path : pathHint;
}

String AssetRegistry::GetPath(const AssetId& id)
{
	const AssetRecord* rec = Find(id);
	return rec ? rec->DisplayPath() : String();
}

List<AssetId> AssetRegistry::GetReferencedBy(const AssetId& id)
{
	const auto it = s_state->referencedBy.find(id);
	return it != s_state->referencedBy.end() ? it->second : List<AssetId>();
}

List<AssetProblem> AssetRegistry::GetProblems()
{
	List<AssetProblem> problems = s_state->problems;
	problems.insert(problems.end(), s_runtimeProblems.begin(), s_runtimeProblems.end());
	return problems;
}

void AssetRegistry::ForEach(const std::function<void(const AssetRecord&)>& fn)
{
	const StatePtr state = s_state;	// stays alive even if fn changes the registry
	for (const auto& [id, rec] : state->records)
		fn(rec);
}

SizeType AssetRegistry::GetCount()
{
	return s_state->records.size();
}

u64 AssetRegistry::GetRevision()
{
	return s_revision;
}

AssetHeader AssetRegistry::HeaderForSave(const String& path, const String& type)
{
	AssetHeader header;
	header.type = type;
	const AssetRecord* rec = FindByPath(path);
	if (rec && !rec->legacy)
	{
		header.id = rec->id;
		header.sourcePath = rec->sourcePath;
		header.sourceKey = rec->sourceKey;
	}
	// What only the file has: its import settings, and its id if the registry hasn't seen it yet.
	AssetHeader existing;
	const AssetHeaderKind kind = GetHeaderKind(path);
	const bool hasExisting = kind != AssetHeaderKind::NONE && kind != AssetHeaderKind::EXTERNAL
		&& File::Exists(path) && AssetFile::ReadHeader(path, kind, existing);
	if (hasExisting)
		header.import = existing.import;
	if (!header.id.IsValid())
	{
		if (hasExisting)
		{
			header.id = existing.id;
			header.sourcePath = existing.sourcePath;
			header.sourceKey = existing.sourceKey;
		}
		else
			header.id = AssetId::Generate();
	}
	return header;
}

bool AssetRegistry::Move(const String& from, const String& to)
{
	const String src = NormalizePath(from);
	const String dst = NormalizePath(to);
	if (src == dst)
		return true;

	const fs::path srcFull = fs::u8path(File::GetPath(src));
	const fs::path dstFull = fs::u8path(File::GetPath(dst));
	std::error_code ec;
	if (fs::exists(dstFull, ec))
	{
		GAUNTLET_LOGW("Can't move {} to {}: something is already there", src, dst);
		return false;
	}
	const bool isDirectory = fs::is_directory(srcFull, ec);
	// A file found by its name can't take a name another file has: neither would be found by it.
	if (!isDirectory && Lower(FileNameOf(src)) != Lower(FileNameOf(dst)))
	{
		const String taken = NameTakenBy(dst);
		if (!taken.empty())
		{
			GAUNTLET_LOGE("Can't rename {} to {}: {} already has that name, and shaders, includes and scripts are found by their name", src, FileNameOf(dst), taken);
			return false;
		}
	}
	fs::rename(srcFull, dstFull, ec);
	if (ec)
	{
		GAUNTLET_LOGW("Couldn't move {} to {}: {}", src, dst, ec.message());
		return false;
	}
	// Same ids, new paths: nothing that refers to them by id changes. Files found by their path
	// (someone else's formats, plain text, unconverted files) get the id of their new path.
	auto state = CopyState();
	auto remap = [&](const String& path, String& out) -> bool
	{
		if (path == src) { out = dst; return true; }
		if (isDirectory && path.size() > src.size() && StartsWith(path, src) && path[src.size()] == '/')
		{
			out = dst + path.substr(src.size());
			return true;
		}
		return false;
	};
	bool legacyMoved = false;
	List<std::pair<String, String>> movedFiles;
	List<AssetRecord> rekeyed;
	HashMap<AssetId, AssetId> renamed;	// files found by name that got another name: old id -> new
	for (auto it = state->records.begin(); it != state->records.end();)
	{
		AssetRecord& rec = it->second;
		String moved;
		if (!remap(rec.path, moved))
		{
			++it;
			continue;
		}
		if (!rec.IsSubresource())
			movedFiles.emplace_back(rec.path, moved);
		rec.path = moved;
		legacyMoved |= rec.legacy;
		if (rec.IsPathBased() && !rec.IsSubresource())
		{
			rec.id = AssetId::FromLegacyPath(moved);
			rekeyed.push_back(rec);
			it = state->records.erase(it);
			continue;
		}
		// Found by name: the same name keeps its id; a new name is a new id.
		if (rec.IsNamed() && !rec.IsSubresource() && rec.id != AssetId::FromName(FileNameOf(moved)))
		{
			const AssetId newId = AssetId::FromName(FileNameOf(moved));
			renamed[rec.id] = newId;
			if (rec.formerId.IsValid())
				renamed[rec.formerId] = newId;
			rec.id = newId;
			rec.formerId = AssetId();
			rekeyed.push_back(rec);
			it = state->records.erase(it);
			continue;
		}
		++it;
	}
	for (const AssetRecord& rec : rekeyed)
		state->records[rec.id] = rec;

	// Files that refer to a renamed one by id: write its new id into them.
	if (!renamed.empty())
	{
		std::unordered_set<String> referring;
		for (auto& [id, rec] : state->records)
		{
			if (rec.kind != AssetHeaderKind::JSON)
				continue;
			for (AssetId& ref : rec.references)
			{
				const auto to = renamed.find(ref);
				if (to == renamed.end())
					continue;
				ref = to->second;
				referring.insert(rec.path);
			}
		}
		for (const String& path : referring)
		{
			String text = ReadText(fs::u8path(File::GetPath(path)));
			if (text.compare(0, 4, "GRES") == 0)
				continue;
			for (const auto& [oldId, newId] : renamed)
			{
				const String from = oldId.ToString(), to = newId.ToString();
				for (SizeType pos = text.find(from); pos != String::npos; pos = text.find(from, pos + to.size()))
					text.replace(pos, from.size(), to);
			}
			if (!WriteFileAtomic(path, text))
				GAUNTLET_LOGW("Couldn't point {} at the renamed {}", path, dst);
		}
	}

	// Imported outputs name their source by path: point the ones whose source moved at its new place.
	for (auto& [id, rec] : state->records)
	{
		String moved;
		if (rec.sourcePath.empty() || rec.IsSubresource() || !remap(rec.sourcePath, moved))
			continue;
		AssetHeader header;
		if (!AssetFile::ReadHeader(rec.path, rec.kind, header))
			continue;
		header.sourcePath = moved;
		if (AssetFile::RewriteHeader(rec.path, rec.kind, header))
			rec.sourcePath = moved;
		else
			GAUNTLET_LOGW("Couldn't point {} at its moved source {}", rec.path, moved);
	}

	// Scripts that load a moved file by a literal path won't find it any more: say which.
	for (const auto& [id, rec] : state->records)
	{
		for (const String& ref : rec.pathReferences)
		{
			String moved;
			if (remap(ref, moved))
				GAUNTLET_LOGW("{} loads {} by path; change it to {} (or load it by id)", rec.path, ref, moved);
		}
	}
	HashMap<String, Stamp> stamps;
	for (const auto& [path, stamp] : state->stamps)
	{
		String moved;
		stamps[remap(path, moved) ? moved : path] = stamp;
	}
	state->stamps = std::move(stamps);
	Finalize(*state);
	Publish(state);

	if (legacyMoved)
		GAUNTLET_LOGW("Moved {}: files without a header yet are found by path, so references to them may break until the project is converted", src);
	std::sort(movedFiles.begin(), movedFiles.end());
	for (const auto& listener : s_moveListeners)
		for (const auto& [oldPath, newPath] : movedFiles)
			listener(oldPath, newPath);
	return true;
}

void AssetRegistry::AddMoveListener(const MoveListener& listener)
{
	s_moveListeners.push_back(listener);
}

void AssetRegistry::NotifySaved(const String& path)
{
	if (!s_initialized || File::IsPackaged())
		return;
	RescanFile(NormalizePath(path));
}

void AssetRegistry::ForgetSubresource(const AssetId& id)
{
	const AssetRecord* rec = Find(id);
	if (!rec || !rec->IsSubresource())
		return;
	auto state = CopyState();
	const AssetId parent = rec->parent;
	const String path = rec->path;
	state->records.erase(id);
	const auto owner = state->records.find(parent);
	if (owner != state->records.end())
	{
		auto& subs = owner->second.subresources;
		subs.erase(std::remove(subs.begin(), subs.end(), id), subs.end());
	}
	Finalize(*state);	// rebuilds fileRecords, so an unchanged container isn't read again for it
	Publish(state);
}

void AssetRegistry::NotifyDeleted(const String& path)
{
	const String normal = NormalizePath(path);
	auto state = CopyState();
	for (auto it = state->records.begin(); it != state->records.end();)
	{
		const String& p = it->second.path;
		if (p == normal || (p.size() > normal.size() && StartsWith(p, normal) && p[normal.size()] == '/'))
			it = state->records.erase(it);
		else
			++it;
	}
	for (auto it = state->stamps.begin(); it != state->stamps.end();)
	{
		const String& p = it->first;
		if (p == normal || (p.size() > normal.size() && StartsWith(p, normal) && p[normal.size()] == '/'))
			it = state->stamps.erase(it);
		else
			++it;
	}
	Finalize(*state);
	Publish(state);
}

void AssetRegistry::ReportPathLookupFailed(const String& path, const String& who)
{
	for (const AssetProblem& p : s_runtimeProblems)
		if (p.kind == AssetProblemKind::PATH_LOOKUP_FAILED && p.detail == path)
			return;
	s_runtimeProblems.push_back({ AssetProblemKind::PATH_LOOKUP_FAILED, AssetId(), who, path });
	s_revision++;
}

void AssetRegistry::ReportLoadFailed(const AssetId& id, const String& path)
{
	for (const AssetProblem& p : s_runtimeProblems)
		if (p.kind == AssetProblemKind::LOAD_FAILED && p.id == id)
			return;
	s_runtimeProblems.push_back({ AssetProblemKind::LOAD_FAILED, id, path, "The loader failed" });
	s_revision++;
}

bool AssetRegistry::WritePackageRegistry(const String& filename)
{
	JsonWriter writer;
	JsonMutValue root = writer.Root();
	root.Set("format", i64(AssetHeader::CURRENT_FORMAT));
	JsonMutValue assets = root.AddArray("assets");

	List<const AssetRecord*> records;
	for (const auto& [id, rec] : s_state->records)
		records.push_back(&rec);
	std::sort(records.begin(), records.end(), [](const AssetRecord* a, const AssetRecord* b)
	{
		return a->DisplayPath() < b->DisplayPath();
	});
	for (const AssetRecord* rec : records)
	{
		JsonMutValue entry = assets.PushObject();
		entry.Set("uuid", rec->id.ToString());
		entry.Set("type", rec->type);
		entry.Set("path", rec->path);
		entry.Set("kind", i64(rec->kind));
		if (rec->IsSubresource())
		{
			entry.Set("parent", rec->parent.ToString());
			entry.Set("name", rec->name);
		}
		if (rec->legacy)
			entry.Set("legacy", true);
		if (rec->formerId.IsValid())
			entry.Set("formerId", rec->formerId.ToString());
	}
	return writer.WriteFile(filename, false);
}

String AssetRegistry::NormalizePath(const String& path)
{
	String out = path;
	for (char& c : out)
		if (c == '\\')
			c = '/';
	// Collapse doubled separators ("[assets]//x").
	SizeType pos;
	while ((pos = out.find("//")) != String::npos)
		out.erase(pos, 1);
	return out;
}
