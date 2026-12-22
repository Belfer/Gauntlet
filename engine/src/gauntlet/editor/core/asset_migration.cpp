#include "gauntlet/editor/core/asset_migration.hpp"
#include "gauntlet/editor/core/asset_importer.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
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

	struct SourcePlan
	{
		String path;
		AssetHeader header;
		String importer;
		List<AssetImportOutput> outputs;
		bool write = false;		// it has no sidecar yet (or gains outputs)
	};
}

SizeType AssetMigration::CountLegacy()
{
	SizeType count = 0;
	AssetRegistry::ForEach([&](const AssetRecord& rec)
	{
		if (rec.legacy)
			count++;
	});
	return count;
}

bool AssetMigration::Run(AssetMigrationReport& report)
{
	report = AssetMigrationReport();
	const auto start = std::chrono::steady_clock::now();
	AssetRegistry::Scan();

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

	// 1. Sources: their id (a new one unless they already have a sidecar).
	HashMap<String, SourcePlan> sources;
	HashMap<String, List<String>> sourcesByFolder;
	for (const AssetRecord& rec : records)
	{
		if (rec.kind != AssetHeaderKind::SIDECAR)
			continue;
		SourcePlan plan;
		plan.path = rec.path;
		plan.importer = rec.type;
		if (!rec.legacy && AssetFile::ReadHeader(rec.path, AssetHeaderKind::SIDECAR, plan.header))
		{
			const JsonDocument sidecar = JsonDocument::ParseFile(AssetFile::SidecarPath(rec.path));
			sidecar.Root()["import"]["outputs"].ForEachElement([&](JsonValue o)
			{
				plan.outputs.push_back({ o["key"].GetString(), o["type"].GetString(), AssetId::FromString(o["uuid"].GetStringView()), o["path"].GetString() });
			});
		}
		else
		{
			plan.header = AssetHeader();
			plan.header.id = AssetId::Generate();
			plan.header.type = rec.type;
			plan.write = true;
		}
		sources[rec.path] = plan;
		if (rec.type == "Model" || rec.type == "Image")
			sourcesByFolder[folderOf(rec.path)].push_back(rec.path);
	}

	// 2. Every other asset without a header: an imported output (linked to the source in its
	// folder whose name its own starts with, the longest such) or an asset of its own.
	HashMap<String, AssetHeader> headers;	// new headers, by path
	HashMap<String, String> idByPath;
	for (const AssetRecord& rec : records)
	{
		if (!rec.legacy)
			idByPath[rec.path] = rec.id.ToString();
		if (rec.kind == AssetHeaderKind::SIDECAR)
		{
			idByPath[rec.path] = sources[rec.path].header.id.ToString();
			continue;
		}
		if (!rec.legacy)
			continue;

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
			SourcePlan& plan = sources[*best];
			const String key = AssetImporter::OutputKey(rec.type, plan.path, rec.path);
			header.id = AssetId::Derive(plan.header.id, key);
			header.sourceId = plan.header.id;
			header.sourcePath = plan.path;
			header.sourceKey = key;
			header.import = AssetFile::SidecarPath(plan.path);
			plan.outputs.push_back({ key, rec.type, header.id, rec.path });
			plan.write = true;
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
		const auto it = idByPath.find(AssetRegistry::NormalizePath(path));
		if (it != idByPath.end())
			return it->second;
		if (!unresolvedSeen[path])
		{
			unresolvedSeen[path] = true;
			report.unresolved.push_back(path);
		}
		return String();
	};

	// 3. Write: JSON files get their references rewritten and their header in one go; binary and
	// text files get their header in front; sources get their sidecars.
	for (const AssetRecord& rec : records)
	{
		const auto header = headers.find(rec.path);
		if (rec.kind == AssetHeaderKind::JSON)
		{
			String text = ReadText(rec.path);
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

	List<String> sourcePaths;
	for (const auto& [path, plan] : sources)
		sourcePaths.push_back(path);
	std::sort(sourcePaths.begin(), sourcePaths.end());
	for (const String& path : sourcePaths)
	{
		SourcePlan& plan = sources[path];
		if (!plan.write)
			continue;
		std::sort(plan.outputs.begin(), plan.outputs.end(), [](const AssetImportOutput& a, const AssetImportOutput& b) { return a.key < b.key; });
		if (AssetImporter::WriteSidecar(plan.path, plan.header, plan.importer, plan.outputs))
			report.sources++;
		else
			report.failures.push_back(AssetFile::SidecarPath(plan.path));
	}

	AssetRegistry::Scan();

	const f64 seconds = std::chrono::duration<f64>(std::chrono::steady_clock::now() - start).count();
	GAUNTLET_LOGI("Converted the project to asset ids in {:.1f} s: {} sidecars, {} imported outputs linked to their source, {} other assets, {} references in {} files",
		seconds, report.sources, report.outputs, report.assets, report.references, report.files);
	for (const String& path : report.unresolved)
		GAUNTLET_LOGW("  A reference to {}, which doesn't exist, was kept as a path", path);
	for (const String& path : report.failures)
		GAUNTLET_LOGE("  Couldn't convert {}", path);
	return report.failures.empty();
}
