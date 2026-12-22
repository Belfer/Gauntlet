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
	case AssetProblemKind::ORPHAN_SIDECAR: return "Orphan sidecar";
	case AssetProblemKind::MISSING_SOURCE: return "Missing source";
	case AssetProblemKind::BAD_HEADER: return "Bad header";
	case AssetProblemKind::PATH_LOOKUP_FAILED: return "Path lookup failed";
	case AssetProblemKind::LOAD_FAILED: return "Load failed";
	}
	return "?";
}

namespace
{
	constexpr const char* ASSETS_ROOT = "[assets]";
	constexpr i64 CACHE_FORMAT = 1;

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
		u64 sidecarMtime = 0;
		bool operator==(const Stamp& o) const { return mtime == o.mtime && size == o.size && sidecarMtime == o.sidecarMtime; }
	};

	struct RegistryState
	{
		HashMap<AssetId, AssetRecord> records;
		HashMap<String, Stamp> stamps;					// by file path
		HashMap<String, List<AssetId>> fileRecords;		// file path -> its record and subresources
		HashMap<String, AssetId> byPath;
		HashMap<String, AssetId> byPathLower;
		HashMap<AssetId, List<AssetId>> referencedBy;
		List<AssetProblem> scanProblems;				// found while scanning (duplicates, orphans, bad headers)
		List<AssetProblem> problems;					// scanProblems plus missing references
	};
	using StatePtr = std::shared_ptr<const RegistryState>;

	// A change the editor makes on disk after a scan.
	struct Fix
	{
		enum class Kind { DUPLICATE, ADOPT } kind = Kind::DUPLICATE;
		String path;					// DUPLICATE: the losing file; ADOPT: the source that lost its sidecar
		AssetHeaderKind headerKind = AssetHeaderKind::NONE;
		List<AssetId> ids;				// DUPLICATE: the ids the file must give up
		String orphanSidecar;			// ADOPT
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

		case AssetHeaderKind::SIDECAR:
		{
			fs::path sidecar = full;
			sidecar += AssetFile::SIDECAR_EXT;
			std::error_code ec;
			if (fs::exists(sidecar, ec))
			{
				rec.hasSidecar = true;
				const JsonDocument doc = JsonDocument::Parse(ReadText(sidecar));
				hasHeader = doc && AssetHeader::Read(doc.Root()["meta"], header);
				if (!hasHeader)
					problems.push_back({ AssetProblemKind::BAD_HEADER, AssetId(), path + AssetFile::SIDECAR_EXT, "The sidecar has no valid header" });
			}
			if (ExtOf(path) == ".wren")
				CollectScriptPaths(ReadText(full), rec);
			break;
		}

		default:
			break;
		}

		if (hasHeader)
		{
			rec.id = header.id;
			if (!header.type.empty())
				rec.type = header.type;
			rec.sourceId = header.sourceId;
			rec.sourcePath = header.sourcePath;
			rec.sourceKey = header.sourceKey;
		}
		else
		{
			rec.legacy = true;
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
	}

	// Rebuilds the indexes and the reference problems from the records.
	void Finalize(RegistryState& state)
	{
		state.byPath.clear();
		state.byPathLower.clear();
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
			for (const AssetId& ref : rec.references)
			{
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
			if (rec.sourceId.IsValid() && state.records.find(rec.sourceId) == state.records.end())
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
		std::unordered_set<String> sidecars;
		std::unordered_set<String> seen;
		List<String> sourcesWithoutSidecar;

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
			if (AssetFile::IsSidecar(path))
			{
				sidecars.insert(path.substr(0, path.size() - 5));
				continue;
			}
			const ExtInfo* ext = FindExt(path);
			if (!ext || ext->kind == AssetHeaderKind::NONE)
				continue;
			seen.insert(path);

			// The directory entry already has the time and size (no extra call per file on Windows).
			Stamp stamp;
			const auto writeTime = it->last_write_time(ec);
			stamp.mtime = ec ? 0 : static_cast<u64>(writeTime.time_since_epoch().count());
			stamp.size = static_cast<u64>(it->file_size(ec));
			if (ext->kind == AssetHeaderKind::SIDECAR)
			{
				fs::path sidecar = full;
				sidecar += AssetFile::SIDECAR_EXT;
				stamp.sidecarMtime = FileTime(sidecar);
			}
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
			if (ext->kind == AssetHeaderKind::SIDECAR && !scanned.empty() && scanned.back().path == path && !scanned.back().hasSidecar)
				sourcesWithoutSidecar.push_back(path);
		}
		if (previous->stamps.size() != state.stamps.size())
			result.changed = true;

		// Sidecars whose file is gone, and sources that lost theirs (moved outside the editor).
		List<String> orphans;
		for (const String& source : sidecars)
		{
			if (seen.count(source))
				continue;
			if (fs::exists(fs::u8path(File::GetPath(source)), ec))
				continue;	// a file type that isn't an asset
			orphans.push_back(source);
		}
		std::sort(orphans.begin(), orphans.end());
		if (!orphans.empty() && !sourcesWithoutSidecar.empty())
		{
			HashMap<String, String> orphanByHash;
			for (const String& orphan : orphans)
			{
				const JsonDocument doc = JsonDocument::ParseFile(AssetFile::SidecarPath(orphan));
				const String hash = doc.Root()["import"]["sourceHash"].GetString();
				if (!hash.empty())
					orphanByHash[hash] = orphan;
			}
			for (const String& source : sourcesWithoutSidecar)
			{
				const auto it = orphanByHash.find(AssetFile::ContentHash(source));
				if (it == orphanByHash.end())
					continue;
				Fix fix;
				fix.kind = Fix::Kind::ADOPT;
				fix.path = source;
				fix.orphanSidecar = AssetFile::SidecarPath(it->second);
				result.fixes.push_back(fix);
				orphans.erase(std::remove(orphans.begin(), orphans.end(), it->second), orphans.end());
				orphanByHash.erase(it);
			}
		}
		for (const String& orphan : orphans)
			state.scanProblems.push_back({ AssetProblemKind::ORPHAN_SIDECAR, AssetId(), AssetFile::SidecarPath(orphan), "Its file " + orphan + " is gone" });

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
			fix.kind = Fix::Kind::DUPLICATE;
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
		if (rec.sourceId.IsValid() || !rec.sourcePath.empty())
		{
			obj.Set("sourceUuid", rec.sourceId.ToString());
			obj.Set("sourcePath", rec.sourcePath);
			obj.Set("sourceKey", rec.sourceKey);
		}
		if (rec.legacy)
			obj.Set("legacy", true);
		if (rec.hasSidecar)
			obj.Set("sidecar", true);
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
		AssetId::Parse(obj["sourceUuid"].GetStringView(), rec.sourceId);
		rec.sourcePath = obj["sourcePath"].GetString();
		rec.sourceKey = obj["sourceKey"].GetString();
		rec.legacy = obj["legacy"].GetBool();
		rec.hasSidecar = obj["sidecar"].GetBool();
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
			Stamp stamp;
			stamp.mtime = file["mtime"].GetUint();
			stamp.size = file["size"].GetUint();
			stamp.sidecarMtime = file["sidecarMtime"].GetUint();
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
			if (stamp.sidecarMtime)
				file.Set("sidecarMtime", stamp.sidecarMtime);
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
		s_state = std::move(state);
		s_revision++;
	}

	std::shared_ptr<RegistryState> CopyState()
	{
		return std::make_shared<RegistryState>(*s_state);
	}

	// Writes new ids into the files that lost a duplicate, and moves adopted sidecars.
	bool ApplyFixes(const List<Fix>& fixes)
	{
		bool any = false;
		for (const Fix& fix : fixes)
		{
			if (fix.kind == Fix::Kind::ADOPT)
			{
				std::error_code ec;
				fs::rename(fs::u8path(File::GetPath(fix.orphanSidecar)), fs::u8path(File::GetPath(AssetFile::SidecarPath(fix.path))), ec);
				if (ec)
					GAUNTLET_LOGW("Couldn't move {} next to {}: {}", fix.orphanSidecar, fix.path, ec.message());
				else
				{
					GAUNTLET_LOGI("{} was moved without its sidecar; found it and moved it along, so it keeps its id", fix.path);
					any = true;
				}
				continue;
			}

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
			if (ext->kind == AssetHeaderKind::SIDECAR)
			{
				fs::path sidecar = full;
				sidecar += AssetFile::SIDECAR_EXT;
				stamp.sidecarMtime = FileTime(sidecar);
			}
			List<AssetRecord> scanned;
			ScanFile(path, full, *ext, stamp, scanned, state->scanProblems);
			for (AssetRecord& rec : scanned)
			{
				const auto clash = state->records.find(rec.id);
				if (clash != state->records.end() && clash->second.path != path)
				{
					// Saved under an id another file has: keep the other, and say so.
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
	const auto it = s_state->records.find(id);
	return it != s_state->records.end() ? &it->second : nullptr;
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
	return rec && !rec->legacy && !rec->IsSubresource() ? rec->id.ToString() : String();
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
		header.sourceId = rec->sourceId;
		header.sourcePath = rec->sourcePath;
		header.sourceKey = rec->sourceKey;
		if (rec->sourceId.IsValid())
		{
			const String sourcePath = GetPath(rec->sourceId);
			if (!sourcePath.empty())
				header.sourcePath = sourcePath;
		}
		if (!header.sourcePath.empty())
			header.import = AssetFile::SidecarPath(header.sourcePath);
	}
	else
	{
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
	fs::rename(srcFull, dstFull, ec);
	if (ec)
	{
		GAUNTLET_LOGW("Couldn't move {} to {}: {}", src, dst, ec.message());
		return false;
	}
	if (!isDirectory)
	{
		fs::path srcSidecar = srcFull, dstSidecar = dstFull;
		srcSidecar += AssetFile::SIDECAR_EXT;
		dstSidecar += AssetFile::SIDECAR_EXT;
		if (fs::exists(srcSidecar, ec))
		{
			fs::rename(srcSidecar, dstSidecar, ec);
			if (ec)
				GAUNTLET_LOGW("Moved {} but not its sidecar: {}", src, ec.message());
		}
	}

	// Same ids, new paths: nothing that refers to them changes.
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
	for (auto& [id, rec] : state->records)
	{
		String moved;
		if (remap(rec.path, moved))
		{
			if (!rec.IsSubresource())
				movedFiles.emplace_back(rec.path, moved);
			rec.path = moved;
			legacyMoved |= rec.legacy;
		}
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
		GAUNTLET_LOGW("Moved {}: files without a header are still found by path, so references to them may break until the project is converted", src);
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

void AssetRegistry::NotifyDeleted(const String& path)
{
	const String normal = NormalizePath(path);
	std::error_code ec;
	const fs::path sidecar = fs::u8path(File::GetPath(AssetFile::SidecarPath(normal)));
	if (fs::exists(sidecar, ec))
		fs::remove(sidecar, ec);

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
