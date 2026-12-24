#include "gauntlet/editor/core/asset_migration.hpp"
#include "gauntlet/editor/core/asset_importer.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/asset_header.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/framework/placed_objects.hpp>
#include <gauntlet/framework/gameobject.hpp>
#include <gauntlet/framework/resources/animation.hpp>
#include <gauntlet/framework/resources/skeleton.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/json.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <functional>
#include <sstream>

namespace
{
	bool IsSpace(char c)
	{
		return c == ' ' || c == '\t' || c == '\r' || c == '\n';
	}

	SizeType SkipSpace(const String& text, SizeType i)
	{
		while (i < text.size() && IsSpace(text[i]))
			i++;
		return i;
	}

	// The end (one past the closing quote) of the JSON string starting at [i], or npos.
	SizeType StringEnd(const String& text, SizeType i)
	{
		if (i >= text.size() || text[i] != '"')
			return String::npos;
		for (SizeType j = i + 1; j < text.size(); j++)
		{
			if (text[j] == '\\')
				j++;
			else if (text[j] == '"')
				return j + 1;
		}
		return String::npos;
	}

	String ReadText(const String& path)
	{
		std::ifstream stream(File::GetPath(path), std::ios::binary);
		std::stringstream buffer;
		buffer << stream.rdbuf();
		return buffer.str();
	}

	using IdForPath = std::function<String(const String& path)>;

	// Rewrites every old reference, { "storage": N, "filename": "..." } (or { "storage": 0 } for
	// none), into { "uuid": "...", "path": "..." }, keeping the file's own spacing.
	SizeType RewriteStorageReferences(String& text, const IdForPath& idForPath)
	{
		static const String key = "\"storage\"";
		SizeType count = 0;
		SizeType copied = 0;
		String out;
		out.reserve(text.size() + text.size() / 8);

		for (SizeType pos = text.find(key); pos != String::npos; pos = text.find(key, pos))
		{
			SizeType open = pos;
			while (open > 0 && IsSpace(text[open - 1]))
				open--;
			if (open == 0 || text[open - 1] != '{')
			{
				pos += key.size();
				continue;
			}
			open--;
			const String lead = text.substr(open + 1, pos - open - 1);	// spacing before the first member

			SizeType i = SkipSpace(text, pos + key.size());
			if (i >= text.size() || text[i] != ':')
			{
				pos += key.size();
				continue;
			}
			i = SkipSpace(text, i + 1);
			const SizeType digits = i;
			while (i < text.size() && text[i] >= '0' && text[i] <= '9')
				i++;
			if (i == digits)
			{
				pos += key.size();
				continue;
			}
			const int storage = std::atoi(text.substr(digits, i - digits).c_str());

			String filename;
			String between = lead;	// spacing before the second member
			SizeType j = SkipSpace(text, i);
			SizeType tailStart = i;
			if (j < text.size() && text[j] == ',')
			{
				const SizeType k = SkipSpace(text, j + 1);
				between = text.substr(j + 1, k - j - 1);
				static const String fileKey = "\"filename\"";
				if (text.compare(k, fileKey.size(), fileKey) != 0)
				{
					pos += key.size();
					continue;
				}
				SizeType m = SkipSpace(text, k + fileKey.size());
				if (m >= text.size() || text[m] != ':')
				{
					pos += key.size();
					continue;
				}
				m = SkipSpace(text, m + 1);
				const SizeType end = StringEnd(text, m);
				if (end == String::npos)
				{
					pos += key.size();
					continue;
				}
				filename = text.substr(m + 1, end - m - 2);
				tailStart = end;
				j = SkipSpace(text, end);
			}
			if (j >= text.size() || text[j] != '}')
			{
				pos += key.size();
				continue;
			}
			const String tail = text.substr(tailStart, j - tailStart);	// spacing before the '}'

			String uuid;
			if (storage == 1 && !filename.empty())
				uuid = idForPath(filename);
			else
				filename.clear();

			out += text.substr(copied, open - copied);
			out += "{" + lead + "\"uuid\": \"" + uuid + "\"," + between + "\"path\": \"" + filename + "\"" + tail + "}";
			copied = j + 1;
			pos = j + 1;
			count++;
		}
		if (count == 0)
			return 0;
		out += text.substr(copied);
		text.swap(out);
		return count;
	}

	// Adds "assetUuid" after every "asset": "<path>" member (the .gameobject an object was made
	// from), so the link survives the asset being moved.
	SizeType AddAssetIds(String& text, const IdForPath& idForPath)
	{
		static const String key = "\"asset\"";
		SizeType count = 0;
		for (SizeType pos = text.find(key); pos != String::npos; pos = text.find(key, pos + key.size()))
		{
			SizeType before = pos;
			while (before > 0 && (text[before - 1] == ' ' || text[before - 1] == '\t'))
				before--;
			if (before == 0 || text[before - 1] != '\n')
				continue;	// not a member on its own line
			const String indent = text.substr(before, pos - before);
			SizeType i = SkipSpace(text, pos + key.size());
			if (i >= text.size() || text[i] != ':')
				continue;
			i = SkipSpace(text, i + 1);
			const SizeType end = StringEnd(text, i);
			if (end == String::npos)
				continue;
			const String path = text.substr(i + 1, end - i - 2);
			if (path.empty())
				continue;
			const SizeType next = SkipSpace(text, end + (end < text.size() && text[end] == ',' ? 1 : 0));
			if (text.compare(next, 11, "\"assetUuid\"") == 0)
				continue;	// already converted
			const String uuid = idForPath(path);
			if (uuid.empty())
				continue;
			const String newline = before >= 2 && text[before - 2] == '\r' ? "\r\n" : "\n";
			text.insert(end, "," + newline + indent + "\"assetUuid\": \"" + uuid + "\"");
			count++;
		}
		return count;
	}

}

namespace
{
	// Loads a clip or rig and saves it in the other form, under the header it has.
	template <typename T>
	bool ConvertForm(const String& path, bool binary)
	{
		AssetHeader header;
		AssetFile::ReadHeader(path, AssetHeaderKind::JSON, header);	// reads a binary header too
		T data;
		try
		{
			if (!Resource<T>::Load(path, data))
				return false;
			data.SetBinaryFile(binary);
			return Resource<T>::Save(path, data, header);
		}
		catch (std::exception&)
		{
			return false;
		}
	}
}

SizeType AssetMigration::CountLegacy()
{
	SizeType count = 0;
	AssetRegistry::ForEach([&](const AssetRecord& rec)
	{
		// Files found by name that still have the header they had before count too.
		if (rec.legacy || rec.formerId.IsValid())
			count++;
	});
	return count;
}

bool AssetMigration::Run(AssetMigrationReport& report)
{
	report = AssetMigrationReport();
	const auto start = std::chrono::steady_clock::now();
	AssetRegistry::Scan();

	// 0. Clips and rigs (.animation, .skeleton) have a text and a binary form. Imported ones are
	// put in the form their header's import setting names, else the project's default ("Binary
	// Imported Animations"); ones made by hand keep theirs.
	{
		SizeType changed = 0, toBinary = 0;
		AssetRegistry::ForEach([&](const AssetRecord& rec)
		{
			if (rec.IsSubresource() || rec.sourcePath.empty() || (rec.type != "Animation" && rec.type != "Skeleton"))
				return;
			const String text = ReadText(rec.path);
			const SizeType first = text.find_first_not_of(" \t\r\n\xEF\xBB\xBF");
			const bool isBinary = first != String::npos && text[first] != '{';
			const bool binaryImports = AssetImporter::WantsBinary(rec.path);
			if (isBinary == binaryImports)
				return;
			const bool ok = rec.type == "Animation" ? ConvertForm<Animation>(rec.path, binaryImports) : ConvertForm<Skeleton>(rec.path, binaryImports);
			if (ok)
			{
				changed++;
				toBinary += binaryImports ? 1 : 0;
			}
			else
				report.failures.push_back(rec.path + (binaryImports ? " (couldn't write it in binary)" : " (couldn't write it as JSON)"));
		});
		report.converted = changed;
		report.convertedToBinary = toBinary;
		if (changed > 0)
			AssetRegistry::Scan();
	}

	List<AssetRecord> records;
	AssetRegistry::ForEach([&](const AssetRecord& rec)
	{
		if (!rec.IsSubresource())
			records.push_back(rec);
	});
	std::sort(records.begin(), records.end(), [](const AssetRecord& a, const AssetRecord& b) { return a.path < b.path; });

	auto folderOf = [](const String& path) { return path.substr(0, path.find_last_of('/')); };
	auto stemOf = [](const String& path)
	{
		const String name = path.substr(path.find_last_of('/') + 1);
		return name.substr(0, name.find_last_of('.'));
	};

	// 1. Sources (someone else's formats) keep no header: imported outputs name them by path.
	HashMap<String, List<String>> sourcesByFolder;
	HashMap<String, bool> external;
	for (const AssetRecord& rec : records)
	{
		if (!rec.IsExternal())
			continue;
		external[rec.path] = true;
		if (rec.type == "Model" || rec.type == "Image")
			sourcesByFolder[folderOf(rec.path)].push_back(rec.path);
	}

	// 2. Every one of our assets without a header: an imported output (linked to the source in its
	// folder whose name its own starts with, the longest such) or an asset of its own.
	HashMap<String, AssetHeader> headers;	// new headers, by path
	HashMap<String, String> idByPath;
	for (const AssetRecord& rec : records)
	{
		if (rec.IsExternal())
			continue;
		if (!rec.legacy)
		{
			idByPath[rec.path] = rec.id.ToString();
			continue;
		}

		AssetHeader header;
		header.type = rec.type;
		const String stem = stemOf(rec.path);
		const String* best = nullptr;
		const bool importable = rec.type == "Mesh" || rec.type == "Material" || rec.type == "Skeleton" || rec.type == "Animation" || rec.type == "Texture";
		if (importable)
		{
			for (const String& source : sourcesByFolder[folderOf(rec.path)])
			{
				const String sourceStem = stemOf(source);
				const bool matches = stem == sourceStem || (stem.size() > sourceStem.size() && stem.compare(0, sourceStem.size(), sourceStem) == 0 && stem[sourceStem.size()] == '_');
				if (matches && (!best || sourceStem.size() > stemOf(*best).size()))
					best = &source;
			}
		}
		if (best)
		{
			// The id the importer would give it, so a reimport keeps it.
			const String key = AssetImporter::OutputKey(rec.type, *best, rec.path);
			header.id = AssetId::Derive(AssetId::FromLegacyPath(*best), key);
			header.sourcePath = *best;
			header.sourceKey = key;
			report.outputs++;
		}
		else
		{
			header.id = AssetId::Generate();
			report.assets++;
		}
		headers[rec.path] = header;
		idByPath[rec.path] = header.id.ToString();
	}

	HashMap<String, bool> unresolvedSeen;
	const IdForPath idForPath = [&](const String& path) -> String
	{
		const String normal = AssetRegistry::NormalizePath(path);
		const auto it = idByPath.find(normal);
		if (it != idByPath.end())
			return it->second;
		if (external.find(normal) != external.end())
			return String();	// found by its path, so the reference keeps only that
		if (!unresolvedSeen[path])
		{
			unresolvedSeen[path] = true;
			report.unresolved.push_back(path);
		}
		return String();
	};

	// 3. Write: JSON files get their references rewritten and their header in one go; binary and
	// text files get their header in front. Someone else's files are never touched.
	for (const AssetRecord& rec : records)
	{
		const auto header = headers.find(rec.path);
		if (rec.kind == AssetHeaderKind::JSON)
		{
			String text = ReadText(rec.path);
			// A clip or rig in its binary form: only its header, and only if it changed.
			if (text.compare(0, 4, "GRES") == 0)
			{
				AssetHeader current;
				if (header != headers.end() && (!AssetFile::ReadHeader(rec.path, AssetHeaderKind::JSON, current)
					|| current.ToJson(false) != header->second.ToJson(false))
					&& !AssetFile::RewriteHeader(rec.path, rec.kind, header->second))
					report.failures.push_back(rec.path);
				continue;
			}
			const String before = text;
			const SizeType refs = RewriteStorageReferences(text, idForPath) + AddAssetIds(text, idForPath);
			if (header != headers.end() && !AssetFile::SpliceJsonHeader(text, header->second))
			{
				report.failures.push_back(rec.path + " (not a JSON object)");
				continue;
			}
			if (text == before)
				continue;
			if (!WriteFileAtomic(rec.path, text))
			{
				report.failures.push_back(rec.path);
				continue;
			}
			if (refs)
			{
				report.files++;
				report.references += refs;
			}
		}
		else if (header != headers.end())
		{
			if (!AssetFile::RewriteHeader(rec.path, rec.kind, header->second))
				report.failures.push_back(rec.path);
		}
	}

	// 4. A .gameobject lists the components its script class declares (#!components), defaults
	// where it had none, so the file shows what every object made from it has.
	for (const AssetRecord& rec : records)
	{
		if (rec.path.size() < 11 || rec.path.compare(rec.path.size() - 11, 11, ".gameobject") != 0)
			continue;
		try
		{
			GameObjectData data = GameObjectData::Load(rec.path);
			if (!GameObject::AddDeclaredComponents(data))
				continue;
			GameObjectData::Save(rec.path, data);
			GameObject::InvalidateAsset(rec.path);
			report.gameObjects++;
		}
		catch (std::exception& e)
		{
			GAUNTLET_LOGW("Can't read {}: {}", rec.path, e.what());
			report.failures.push_back(rec.path);
		}
	}

	// 5. Scenes keep the objects placed from a .gameobject as the asset plus what they change.
	// Rewritten only when that changes something, so a converted project is left as it is.
	for (const AssetRecord& rec : records)
	{
		if (rec.path.size() < 6 || rec.path.compare(rec.path.size() - 6, 6, ".scene") != 0)
			continue;
		const String text = ReadText(rec.path);
		PlacedObjects::Stats stats;
		// Expanded first, so scenes already kept this way lose overrides that match the asset.
		const String compact = PlacedObjects::Compact(PlacedObjects::Expand(text), &stats);
		String plain = text;	// as written, without the line endings a checkout may have added
		plain.erase(std::remove(plain.begin(), plain.end(), '\r'), plain.end());
		if (stats.instances == 0 || compact == plain)
			continue;
		if (!WriteFileAtomic(rec.path, compact))
		{
			report.failures.push_back(rec.path);
			continue;
		}
		report.scenes++;
		report.instances += stats.instances;
	}

	// 6. Files found by their name (shaders) lose the header they had before; references to the id
	// in it get the id of the name.
	{
		HashMap<String, String> renamed;	// old id -> new, as text
		for (const AssetRecord& rec : records)
		{
			if (!rec.IsNamed() || !rec.formerId.IsValid())
				continue;
			String text = ReadText(rec.path);
			AssetHeader former;
			SizeType payloadStart = 0;
			if (AssetFile::ReadCommentHeader(text, former, &payloadStart) && WriteFileAtomic(rec.path, text.substr(payloadStart)))
			{
				renamed[rec.formerId.ToString()] = rec.id.ToString();
				report.named++;
			}
			else
				report.failures.push_back(rec.path + " (couldn't remove its old header)");
		}
		if (!renamed.empty())
		{
			AssetRegistry::ForEach([&](const AssetRecord& rec)
			{
				if (rec.IsSubresource() || rec.kind != AssetHeaderKind::JSON)
					return;
				String text = ReadText(rec.path);
				if (text.compare(0, 4, "GRES") == 0)
					return;
				SizeType count = 0;
				for (const auto& [from, to] : renamed)
					for (SizeType pos = text.find(from); pos != String::npos; pos = text.find(from, pos + to.size()))
					{
						text.replace(pos, from.size(), to);
						count++;
					}
				if (count == 0)
					return;
				if (WriteFileAtomic(rec.path, text))
					report.namedReferences += count;
				else
					report.failures.push_back(rec.path);
			});
		}
	}

	AssetRegistry::Scan();

	const f64 seconds = std::chrono::duration<f64>(std::chrono::steady_clock::now() - start).count();
	GAUNTLET_LOGI("Converted the project to asset ids in {:.1f} s: {} imported outputs linked to their source, {} other assets, {} references in {} files",
		seconds, report.outputs, report.assets, report.references, report.files);
	if (report.converted > 0)
		GAUNTLET_LOGI("  {} imported clips and rigs put in their import form ({} binary, {} JSON)", report.converted, report.convertedToBinary, report.converted - report.convertedToBinary);
	if (report.gameObjects > 0)
		GAUNTLET_LOGI("  {} .gameobject assets given the components their script declares", report.gameObjects);
	if (report.scenes > 0)
		GAUNTLET_LOGI("  {} objects in {} scenes kept as their asset plus overrides", report.instances, report.scenes);
	if (report.named > 0)
		GAUNTLET_LOGI("  {} shaders found by name now, without their old header; {} references to them rewritten", report.named, report.namedReferences);
	for (const String& path : report.unresolved)
		GAUNTLET_LOGW("  A reference to {}, which doesn't exist, was kept as a path", path);
	for (const String& path : report.failures)
		GAUNTLET_LOGE("  Couldn't convert {}", path);
	return report.failures.empty();
}
