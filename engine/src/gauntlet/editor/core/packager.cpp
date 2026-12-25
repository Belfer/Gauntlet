#include "gauntlet/editor/core/packager.hpp"
#include "gauntlet/editor/core/pack_writer.hpp"
#include "gauntlet/editor/core/texture_cook.hpp"
#include "gauntlet/editor/core/hardened_key.hpp"
#include "gauntlet/editor/core/shader_cook.hpp"

#include <gauntlet/engine/core/asset_header.hpp>
#include <gauntlet/engine/core/asset_id.hpp>
#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/secrets.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/json.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>
#include <gauntlet/framework/resources/shader.hpp>

#include <cereal/external/rapidjson/document.h>
#include <cereal/external/rapidjson/prettywriter.h>
#include <cereal/external/rapidjson/stringbuffer.h>

#include <atomic>
#include <map>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>

#if defined(GAUNTLET_PLATFORM_PC)
#include <windows.h>
#undef CreateDirectory
#endif

namespace fs = std::filesystem;

// Written by the editor's build (see gauntlet_add_executables in GauntletPackage.cmake).
extern const char* const g_gameExecutable;

// The title as a file name (File::FileNameFromTitle), with the player's extension.
static String ExecutableName(const String& title)
{
	return File::FileNameFromTitle(title) + fs::path(g_gameExecutable).extension().string();
}

namespace
{
	std::thread s_thread;
	std::atomic<PackageState> s_state{ PackageState::IDLE };
	std::atomic<float> s_progress{ 0.0f };
	std::mutex s_mutex;
	String s_status;
	String s_packageDir;
	String s_zipPath;
	String s_reportPath;
	bool s_logged = true;

	void SetStatus(const String& status)
	{
		std::lock_guard<std::mutex> lock(s_mutex);
		s_status = status;
	}

	String Generic(const fs::path& path)
	{
		return path.lexically_normal().generic_string();
	}

	// '*' and '?' wildcards, case-insensitive (Windows file names).
	bool Match(const char* pattern, const char* name)
	{
		if (*pattern == '\0')
			return *name == '\0';
		if (*pattern == '*')
			return Match(pattern + 1, name) || (*name != '\0' && Match(pattern, name + 1));
		if (*name == '\0')
			return false;
		if (*pattern == '?' || std::tolower((unsigned char)*pattern) == std::tolower((unsigned char)*name))
			return Match(pattern + 1, name + 1);
		return false;
	}

	List<String> SplitPatterns(const String& text)
	{
		List<String> patterns;
		String current;
		for (char c : text + ";")
		{
			if (c == ';' || c == ',')
			{
				while (!current.empty() && current.back() == ' ') current.pop_back();
				if (!current.empty()) patterns.emplace_back(current);
				current.clear();
			}
			else if (!(c == ' ' && current.empty()))
			{
				current += c;
			}
		}
		return patterns;
	}

	bool Excluded(const fs::path& file, const List<String>& patterns)
	{
		const String name = file.filename().string();
		for (const auto& pattern : patterns)
			if (Match(pattern.c_str(), name.c_str()))
				return true;
		return false;
	}

	// Runs a command line without a console window and waits for it.
	bool RunHidden(const String& commandLine, const String& workDir)
	{
#if defined(GAUNTLET_PLATFORM_PC)
		STARTUPINFOA si{};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi{};
		String cmd = commandLine;
		if (!CreateProcessA(NULL, cmd.data(), NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, workDir.c_str(), &si, &pi))
			return false;
		WaitForSingleObject(pi.hProcess, INFINITE);
		DWORD code = 1;
		GetExitCodeProcess(pi.hProcess, &code);
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		return code == 0;
#else
		const String cmd = "cd \"" + workDir + "\" && " + commandLine;
		return std::system(cmd.c_str()) == 0;
#endif
	}

	// Writes the pack key into the copied player's key slot.
	bool PatchKeySlot(const fs::path& exe, const Pack::Key& key, String& error)
	{
		List<char> bytes;
		{
			std::ifstream in(exe, std::ios::binary | std::ios::ate);
			if (!in)
				return error = "can't read the copied player", false;
			bytes.resize(static_cast<size_t>(in.tellg()));
			in.seekg(0);
			in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
		}
		if (!Pack::WriteKeySlot(bytes, key))
			return error = "the player has no key slot (it's older than encrypted packs): build it again", false;
		std::ofstream out(exe, std::ios::binary | std::ios::trunc);
		if (!out || !out.write(bytes.data(), static_cast<std::streamsize>(bytes.size())))
			return error = "can't write the copied player", false;
		return true;
	}

	// package_report: what's in the pack, by type and the biggest files, before and after cooking.
	String PackageReport(const String& title, const String& packName, const PackWriteResult& result, bool encrypted, bool hardened, bool patch,
		const List<String>& secretNames, uintmax_t programBytes, size_t leftOut, f64 seconds)
	{
		struct Totals { u64 files = 0, source = 0, cooked = 0, stored = 0, fromCache = 0, cookedNow = 0; };
		std::map<String, Totals> byType;
		for (const auto& e : result.entries)
		{
			String ext = e.hidden ? String("(hidden)") : fs::path(fs::u8path(e.relative)).extension().u8string();
			for (auto& c : ext)
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			Totals& t = byType[ext.empty() ? String("(none)") : ext];
			t.files++;
			t.source += e.sourceBytes;
			t.cooked += e.rawBytes;
			t.stored += e.storedBytes;
			t.fromCache += e.cached ? 1 : 0;
			t.cookedNow += e.cooked ? 1 : 0;
		}
		List<const PackEntryResult*> biggest;
		for (const auto& e : result.entries)
			if (!e.hidden)
				biggest.push_back(&e);
		std::sort(biggest.begin(), biggest.end(), [](auto* a, auto* b) { return a->storedBytes > b->storedBytes; });
		if (biggest.size() > 20)
			biggest.resize(20);

		const auto n = [](u64 v) { return std::to_string(v); };
		String out = "{\n    \"title\": ";
		Json::AppendString(out, title);
		out += ",\n    \"pack\": ";
		Json::AppendString(out, "paks/" + packName);
		out += String(",\n    \"patch\": ") + (patch ? "true" : "false");
		out += String(",\n    \"encrypted\": ") + (encrypted ? "true" : "false");
		out += String(",\n    \"hardenedPlayer\": ") + (hardened ? "true" : "false");
		char secondsText[32];
		std::snprintf(secondsText, sizeof(secondsText), "%.1f", seconds);
		out += String(",\n    \"seconds\": ") + secondsText;
		out += ",\n    \"files\": " + n(result.files) + ",\n    \"sourceBytes\": ";
		u64 source = 0;
		for (const auto& e : result.entries)
			source += e.sourceBytes;
		out += n(source) + ",\n    \"cookedBytes\": " + n(result.rawBytes) + ",\n    \"packBytes\": " + n(result.storedBytes);
		out += ",\n    \"programBytes\": " + n(programBytes) + ",\n    \"fromCookCache\": " + n(result.cached) + ",\n    \"cooked\": " + n(result.cooked);
		out += ",\n    \"unchangedLeftOut\": " + n(result.unchanged) + ",\n    \"sourceFilesLeftOut\": " + n(leftOut);
		out += ",\n    \"secrets\": [";
		for (SizeType i = 0; i < secretNames.size(); i++)
		{
			out += i ? ", " : "";
			Json::AppendString(out, secretNames[i]);
		}
		out += "],\n    \"byType\": {";
		bool first = true;
		for (const auto& [ext, t] : byType)
		{
			out += first ? "\n        " : ",\n        ";
			first = false;
			Json::AppendString(out, ext);
			out += ": { \"files\": " + n(t.files) + ", \"sourceBytes\": " + n(t.source) + ", \"cookedBytes\": " + n(t.cooked) + ", \"packBytes\": " + n(t.stored)
				+ ", \"fromCookCache\": " + n(t.fromCache) + ", \"cooked\": " + n(t.cookedNow) + " }";
		}
		out += "\n    },\n    \"biggest\": [";
		for (SizeType i = 0; i < biggest.size(); i++)
		{
			out += i ? ",\n        { \"path\": " : "\n        { \"path\": ";
			Json::AppendString(out, biggest[i]->relative);
			out += ", \"sourceBytes\": " + n(biggest[i]->sourceBytes) + ", \"cookedBytes\": " + n(biggest[i]->rawBytes) + ", \"packBytes\": " + n(biggest[i]->storedBytes) + " }";
		}
		out += "\n    ]\n}\n";
		return out;
	}

	void Run(PackageOptions options, String gameExe, String title, String excludeText,
		String assetsDir, String projectFile, String registryFile, String cacheDir,
		Pack::Key key, String secretsJson, bool hardened, TextureCookSettings textures, bool meshes, bool animations,
		List<String> secretNames, std::map<String, String> slangShaders)
	{
		std::error_code ec;
		const auto started = std::chrono::steady_clock::now();
		const List<String> excludes = SplitPatterns(excludeText);

		const fs::path outDir = fs::path(options.outputDir);
		const fs::path packageDir = outDir / title;
		const fs::path exeDir = fs::path(gameExe).parent_path();

		const auto fail = [&](const String& message)
		{
			SetStatus(message);
			s_state = PackageState::FAILED;
		};

		// A patch: the packs of the package it patches are set aside first (it may be the folder
		// being replaced), and the new pack holds only what they don't already have.
		const fs::path asidePaks = fs::temp_directory_path() / fs::u8path("gauntlet_patch_" + title);
		List<fs::path> previousPacks;
		HashMap<String, u64> previous;
		String packName = "base.gpak";
		if (!options.patchFrom.empty())
		{
			if (!options.pack)
				return fail("A patch is a pack: turn on Pack assets.");
			const fs::path from = fs::u8path(options.patchFrom) / "paks";
			fs::remove_all(asidePaks, ec);
			fs::create_directories(asidePaks, ec);
			int patches = 0;
			for (const auto& entry : fs::directory_iterator(from, ec))
			{
				if (!entry.is_regular_file() || entry.path().extension() != ".gpak")
					continue;
				fs::copy_file(entry.path(), asidePaks / entry.path().filename(), fs::copy_options::overwrite_existing, ec);
				if (ec)
					return fail("Could not copy " + Generic(entry.path()) + ": " + ec.message());
				previousPacks.push_back(asidePaks / entry.path().filename());
				patches += entry.path().filename().string().rfind("patch_", 0) == 0 ? 1 : 0;
			}
			if (previousPacks.empty())
				return fail("'" + Generic(from) + "' has no packs to patch. Pick the folder of a packed package.");
			// In the order the game mounts them: base first, then the rest by name.
			std::sort(previousPacks.begin(), previousPacks.end(), [](const fs::path& a, const fs::path& b)
			{
				const bool aBase = a.filename() == "base.gpak", bBase = b.filename() == "base.gpak";
				return aBase != bBase ? aBase : a.filename() < b.filename();
			});
			for (const auto& path : previousPacks)
			{
				PackMount pack;
				String error;
				if (!pack.Open(path.u8string(), key, &error))
					return fail("Could not open " + path.filename().u8string() + " of the package to patch: " + error + " (a patch needs the pack key that package was made with)");
				for (const auto& entry : pack.GetEntries())
				{
					String lower = entry.path;
					for (auto& c : lower)
						c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
					previous[lower] = entry.hash;
				}
			}
			char name[32];
			std::snprintf(name, sizeof(name), "patch_%03d.gpak", patches + 1);
			packName = name;
		}

		// Only ever delete a folder this packager made before.
		if (fs::exists(packageDir))
		{
			// Packed packages carry paks/base.gpak beside the player, loose ones <Title>.project
			// (older ones settings/game.json).
			const bool isPackage = fs::exists(packageDir / fs::u8path(title + ".project"))
				|| (fs::exists(packageDir / "paks" / "base.gpak") && fs::exists(packageDir / ExecutableName(title)))
				|| fs::exists(packageDir / "settings" / "game.json") || fs::is_empty(packageDir, ec);
			if (!isPackage)
				return fail("'" + Generic(packageDir) + "' exists and isn't a package. Pick another folder.");

			SetStatus("Removing the old package");
			fs::remove_all(packageDir, ec);
			if (ec)
				return fail("Could not remove the old package (is the game still running?): " + ec.message());
		}

		fs::create_directories(packageDir, ec);
		if (ec)
			return fail("Could not create '" + Generic(packageDir) + "': " + ec.message());

		// Slang shaders, cooked for the player's GPU: the package gets them in place of their source.
		const String shaderTarget = "gles";
		std::map<String, String> cookedShaders;
		SizeType shaderCount = 0;
		for (const auto& [relative, prepared] : slangShaders)
		{
			SetStatus("Cooking shader " + std::to_string(++shaderCount) + " of " + std::to_string(slangShaders.size()) + ": " + relative);
			String cooked, error;
			if (!ShaderCook::Cook(prepared, shaderTarget, cacheDir + "/shaders", cooked, error))
				return fail("Could not cook " + relative + " for " + shaderTarget + ": " + error);
			cookedShaders[relative] = std::move(cooked);
		}

		// Collect the files first so progress is real.
		struct Copy { fs::path from, to; };
		List<Copy> copies;
		copies.push_back({ gameExe, packageDir / ExecutableName(title) });
		// The project settings, without the editor's own: packed, a hidden entry of the pack (no
		// file for players to edit); loose, <Title>.project beside the player.
		String projectJson;
		{
			std::ifstream in(fs::u8path(projectFile), std::ios::binary);
			projectJson.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
		}
		const String shippedSettings = Packager::ShippedSettings(projectJson);
		if (shippedSettings.empty())
			return fail("Could not read the project settings from " + projectFile);
		if (!options.pack)
		{
			std::ofstream out(packageDir / fs::u8path(title + ".project"), std::ios::binary | std::ios::trunc);
			if (!out || !(out << shippedSettings))
				return fail("Could not write " + title + ".project into the package");
		}

		const fs::path redist = exeDir / "redist";
		if (fs::exists(redist))
			for (const auto& entry : fs::directory_iterator(redist, ec))
				if (entry.is_regular_file())
					copies.push_back({ entry.path(), packageDir / entry.path().filename() });

		size_t skipped = 0;
		List<PackInput> packed;
		for (auto it = fs::recursive_directory_iterator(assetsDir, ec); it != fs::recursive_directory_iterator(); it.increment(ec))
		{
			if (ec) break;
			if (!it->is_regular_file()) continue;
			if (Excluded(it->path(), excludes)) { skipped++; continue; }
			// The package gets its own registry.json, written below.
			if (it->path().filename() == "registry.json") continue;
			const fs::path relative = fs::relative(it->path(), assetsDir);
			// The self-test's scratch folder, if a run was cut short.
			if (relative.begin() != relative.end() && *relative.begin() == ".asset-selftest") continue;
			// Slang is only the source of cooked shaders: the game never reads it.
			if (it->path().extension() == ".slang") { skipped++; continue; }
			const auto cookedShader = cookedShaders.find(relative.generic_u8string());
			if (cookedShader != cookedShaders.end())
			{
				if (options.pack)
				{
					PackInput input;
					input.relative = relative.generic_u8string();
					input.data.assign(cookedShader->second.begin(), cookedShader->second.end());
					packed.push_back(std::move(input));
				}
				else
				{
					const fs::path to = packageDir / "assets" / relative;
					fs::create_directories(to.parent_path(), ec);
					std::ofstream out(to, std::ios::binary | std::ios::trunc);
					if (!out || !out.write(cookedShader->second.data(), static_cast<std::streamsize>(cookedShader->second.size())))
						return fail("Could not write " + relative.generic_u8string() + " into the package");
				}
				continue;
			}
			if (options.pack)
				packed.push_back({ relative.generic_u8string(), it->path().u8string() });
			else
				copies.push_back({ it->path(), packageDir / "assets" / relative });
		}
		if (ec)
			return fail("Could not read the assets folder: " + ec.message());
		if (!registryFile.empty())
		{
			if (options.pack)
				packed.push_back({ "registry.json", registryFile });
			else
				copies.push_back({ fs::u8path(registryFile), packageDir / "assets" / "registry.json" });
		}

		// Packed: cooking and compressing is most of the work, so it gets most of the bar.
		const float copyShare = options.pack ? 0.15f : 0.9f;
		PackWriteResult packResult;
		if (options.pack)
		{
			fs::create_directories(packageDir / "paks", ec);
			for (const auto& path : previousPacks)
			{
				fs::copy_file(path, packageDir / "paks" / path.filename(), fs::copy_options::overwrite_existing, ec);
				if (ec)
					return fail("Could not copy " + path.filename().u8string() + " into the package: " + ec.message());
			}
			{
				PackInput settings;
				settings.relative = Pack::PROJECT_ENTRY;
				settings.data.assign(shippedSettings.begin(), shippedSettings.end());
				settings.hidden = true;
				packed.push_back(std::move(settings));
			}
			if (!secretsJson.empty())
			{
				PackInput secrets;
				secrets.relative = Pack::SECRETS_ENTRY;
				secrets.data.assign(secretsJson.begin(), secretsJson.end());
				secrets.hidden = true;
				packed.push_back(std::move(secrets));
			}
			PackWriteOptions packOptions;
			packOptions.cacheDir = cacheDir;
			packOptions.key = key;
			packOptions.textures = textures;
			packOptions.meshes = meshes;
			packOptions.animations = animations;
			if (!options.patchFrom.empty())
			{
				packOptions.unchanged = [&](const String& relative, u64 hash)
				{
					String lower = relative;
					for (auto& c : lower)
						c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
					const auto it = previous.find(lower);
					return it != previous.end() && it->second == hash;
				};
			}
			packOptions.progress = [&](float progress, const String& status)
			{
				SetStatus(status);
				s_progress = 0.05f + 0.8f * progress;
			};
			if (!PackWriter::Write((packageDir / "paks" / fs::u8path(packName)).u8string(), packed, packOptions, packResult))
				return fail("Could not write the pack: " + packResult.error);
			fs::remove_all(asidePaks, ec);
			// Nothing changed: no empty patch.
			if (!options.patchFrom.empty() && packResult.files == 0)
				fs::remove(packageDir / "paks" / fs::u8path(packName), ec);
		}

		uintmax_t bytes = 0;
		for (size_t i = 0; i < copies.size(); i++)
		{
			const auto& copy = copies[i];
			SetStatus("Copying " + copy.from.filename().string());
			fs::create_directories(copy.to.parent_path(), ec);
			fs::copy_file(copy.from, copy.to, fs::copy_options::overwrite_existing, ec);
			if (ec)
				return fail("Could not copy '" + Generic(copy.from) + "': " + ec.message());
			bytes += fs::file_size(copy.to, ec);
			s_progress = (options.pack ? 0.85f : 0.0f) + copyShare * (float)(i + 1) / (float)copies.size();
		}

		if (key.valid && !hardened)
		{
			SetStatus("Writing the key into the player");
			String error;
			if (!PatchKeySlot(packageDir / ExecutableName(title), key, error))
				return fail("Could not key the player: " + error);
		}

		String zipPath;
		if (options.zip)
		{
			SetStatus("Zipping");
#if defined(GAUNTLET_PLATFORM_PC)
			zipPath = Generic(outDir / (title + ".zip"));
			fs::remove(zipPath, ec);
			// bsdtar ships with Windows 10 and later; -a picks zip from the extension.
			const String cmd = "tar.exe -a -c -f \"" + zipPath + "\" \"" + title + "\"";
#else
			zipPath = Generic(outDir / (title + ".tar.gz"));
			fs::remove(zipPath, ec);
			const String cmd = "tar -czf \"" + zipPath + "\" \"" + title + "\"";
#endif
			if (!RunHidden(cmd, Generic(outDir)))
				return fail("The package folder is ready, but zipping it failed.");
		}

		// The report, beside the package (it isn't shipped).
		String reportPath;
		if (options.pack)
		{
			const f64 seconds = std::chrono::duration<f64>(std::chrono::steady_clock::now() - started).count();
			reportPath = Generic(outDir / fs::u8path(title + ".report.json"));
			const String report = PackageReport(title, packName, packResult, key.valid, hardened, !options.patchFrom.empty(), secretNames, bytes, skipped, seconds);
			std::ofstream out(fs::u8path(reportPath), std::ios::binary | std::ios::trunc);
			if (!out || !(out << report))
				reportPath.clear();
		}

		{
			std::lock_guard<std::mutex> lock(s_mutex);
			s_packageDir = Generic(packageDir);
			s_zipPath = zipPath;
			s_reportPath = reportPath;
			const auto mb = [](u64 b) { return std::to_string((b + (1 << 19)) >> 20); };
			if (options.pack)
				s_status = String(options.patchFrom.empty() ? "" : packResult.files ? packName + " (" + std::to_string(packResult.unchanged) + " unchanged files left out), " : String("nothing changed, no patch, "))
					+ String(key.valid ? (hardened ? "encrypted, hardened player, " : "encrypted, ") : "") + std::to_string(packResult.files) + " assets packed, " + mb(packResult.rawBytes) + " MB into " + mb(packResult.storedBytes)
					+ " MB (" + std::to_string(packResult.cached) + " from the cook cache" + (packResult.cooked ? ", " + std::to_string(packResult.cooked) + " cooked" : String()) + "), " + mb(bytes) + " MB of program files"
					+ (skipped ? ", " + std::to_string(skipped) + " source files left out" : "");
			else
				s_status = std::to_string(copies.size()) + " files, " + mb(bytes) + " MB"
					+ (skipped ? ", " + std::to_string(skipped) + " source files left out" : "");
		}
		s_progress = 1.0f;
		s_state = PackageState::DONE;
	}
}

String Packager::ShippedSettings(const String& projectJson)
{
	rapidjson::Document doc;
	doc.Parse(projectJson.c_str());
	if (doc.HasParseError() || !doc.IsObject())
		return String();
	const auto editorOnly = [](const char* name)
	{
		return std::strncmp(name, "Cook ", 5) == 0 || std::strncmp(name, "Package ", 8) == 0 || std::strcmp(name, "Project Id") == 0;
	};
	for (auto group = doc.MemberBegin(); group != doc.MemberEnd(); ++group)
	{
		if (!group->value.IsObject())
			continue;
		for (auto it = group->value.MemberBegin(); it != group->value.MemberEnd();)
			it = editorOnly(it->name.GetString()) ? group->value.EraseMember(it) : it + 1;
	}
	rapidjson::StringBuffer buffer;
	rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
	writer.SetIndent(' ', 4);
	doc.Accept(writer);
	return String(buffer.GetString(), buffer.GetSize()) + "\n";
}

bool Packager::EnsureProjectId()
{
	String& id = Data::GetString("Project Id", "", DataTarget::GAME);
	if (id.empty())
	{
		id = AssetId::Generate().ToString();
		Data::Save(DataTarget::GAME);
		GAUNTLET_LOGI("The project's id is now {} (names its secrets store)", id);
	}
	Secrets::SetProjectId(id);
	return !id.empty();
}

bool Packager::ProjectKey(Pack::Key& key, String& error)
{
	String hex;
	if (Secrets::Get(Secrets::PACK_KEY, hex))
	{
		key = Pack::Key::FromHex(hex);
		if (!key.valid)
			return error = "The pack key (" + Secrets::Source(Secrets::PACK_KEY) + ") isn't 64 hex digits.", false;
		return true;
	}
	// The first time: the project gets a key, kept in this user's store.
	if (!EnsureProjectId())
		return error = "Could not give the project an id for its secrets.", false;
	key = Pack::Key::Generate();
	if (!Secrets::Set(Secrets::PACK_KEY, key.ToHex()))
		return error = "Could not save the new pack key in " + Secrets::StorePath(), false;
	GAUNTLET_LOGI("Made the project's pack key, kept in {} (Settings > Secrets). Packages that patch this one need the same key.", Secrets::StorePath());
	return true;
}

String Packager::GetHardenedExecutable()
{
	const fs::path name(g_gameExecutable);
	return File::GetExecutableDir() + "/" + name.stem().string() + "Hardened" + name.extension().string();
}

String Packager::GetReportPath()
{
	std::lock_guard<std::mutex> lock(s_mutex);
	return s_reportPath;
}

String Packager::GetGameExecutable()
{
	return File::GetExecutableDir() + "/" + g_gameExecutable;
}

String Packager::GetPackagedExecutableName()
{
	return ExecutableName(Data::GetString("Title", "Game", DataTarget::GAME));
}

bool Packager::IsDebugBuild()
{
#ifdef GAUNTLET_DEBUG_BUILD
	return true;
#else
	return false;
#endif
}

bool Packager::Start(const PackageOptions& options)
{
	if (s_state == PackageState::RUNNING)
		return false;
	if (s_thread.joinable())
		s_thread.join();

	const String gameExe = GetGameExecutable();
	{
		std::lock_guard<std::mutex> lock(s_mutex);
		s_packageDir.clear();
		s_zipPath.clear();
		s_reportPath.clear();
	}
	s_progress = 0.0f;
	s_logged = false;

	if (!File::Exists(gameExe))
	{
		SetStatus("The game executable is missing: " + gameExe + ". Build the game target first.");
		s_state = PackageState::FAILED;
		return false;
	}
	if (options.outputDir.empty())
	{
		SetStatus("Choose an output folder.");
		s_state = PackageState::FAILED;
		return false;
	}

	const String title = File::FileNameFromTitle(Data::GetString("Title", "Game", DataTarget::GAME));
	const String excludes = Data::GetString("Package Exclude", "", DataTarget::GAME);

	// The package ships the project settings from the .project file on disk, so write any setting edits first.
	Data::Save(DataTarget::GAME);

	// Encryption and secrets, settled here so a missing value stops packaging before it starts.
	Pack::Key key;
	String secretsJson;
	const bool encrypt = options.pack && Data::GetBool("Package Encrypt", true, DataTarget::GAME);
	const List<String> names = Secrets::ParseNames(Data::GetString("Secrets", "", DataTarget::GAME));
	if (!names.empty() && !encrypt)
	{
		SetStatus("The project has secrets (" + std::to_string(names.size()) + "), and they ship only in an encrypted pack: turn on Package Encrypt, and Pack assets.");
		s_state = PackageState::FAILED;
		return false;
	}
	if (encrypt)
	{
		String error;
		if (!ProjectKey(key, error))
		{
			SetStatus(error);
			s_state = PackageState::FAILED;
			return false;
		}

		List<std::pair<String, String>> values;
		String missing;
		for (const auto& name : names)
		{
			String value;
			if (name == Secrets::PACK_KEY)
				continue;	// in the player's key slot, never shipped as a secret
			if (Secrets::Get(name, value))
				values.emplace_back(name, value);
			else
				missing += (missing.empty() ? "" : ", ") + name + " (or " + Secrets::EnvironmentName(name) + ")";
		}
		if (!missing.empty())
		{
			SetStatus("Secrets without a value: " + missing + ". Set them in Settings > Secrets.");
			s_state = PackageState::FAILED;
			return false;
		}
		if (!values.empty())
			secretsJson = Secrets::ToJson(values);
	}

	// The player: the standard one gets the key written into its slot; a hardened one was built
	// with the project's key code, so it must have been built for this key.
	String player = gameExe;
	const bool hardened = options.hardened || Data::GetString("Package Player", "standard", DataTarget::GAME) == "hardened";
	if (hardened)
	{
		player = GetHardenedExecutable();
		if (!encrypt)
		{
			SetStatus("A hardened player only matters for an encrypted pack: turn on Pack assets and Encrypt, or package the standard player.");
			s_state = PackageState::FAILED;
			return false;
		}
		if (!File::Exists(player))
		{
			SetStatus("The hardened player is missing: " + player + ". Make the key code with GauntletEditor <project> --harden <file.cpp> and build with -DGAUNTLET_HARDENED_KEY=<file.cpp>.");
			s_state = PackageState::FAILED;
			return false;
		}
		List<char> bytes;
		{
			std::ifstream in(fs::u8path(player), std::ios::binary | std::ios::ate);
			bytes.resize(in ? static_cast<size_t>(in.tellg()) : 0);
			in.seekg(0);
			in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
		}
		u32 check = 0;
		if (!HardenedKey::ReadPlayerCheck(bytes, check))
		{
			SetStatus(player + " isn't a hardened player.");
			s_state = PackageState::FAILED;
			return false;
		}
		if (check != key.Check())
		{
			SetStatus("The hardened player was built for another pack key. Make the key code again (--harden) and rebuild GauntletHardened.");
			s_state = PackageState::FAILED;
			return false;
		}
	}

	// The asset registry lives on this thread, so write the package's copy of it now.
	const String registryFile = (std::filesystem::temp_directory_path() / "gauntlet_package_registry.json").string();
	if (!AssetRegistry::WritePackageRegistry(registryFile))
	{
		SetStatus("Could not write the asset registry for the package.");
		s_state = PackageState::FAILED;
		return false;
	}

	// Slang shaders, made ready to cook here (their includes are found through the registry).
	std::map<String, String> slangShaders;
	const String assetsRoot = File::GetPath("[assets]");
	File::FindEach("[assets]", ".shader", [&](const String& path, const String&)
	{
		const String text = File::ReadTextFile(path);
		if (!Shader::IsSlang(text))
			return;
		String relative = path;
		if (relative.rfind("[assets]/", 0) == 0)
			relative = relative.substr(9);
		else
			relative = fs::relative(fs::u8path(path), fs::u8path(assetsRoot)).generic_u8string();
		slangShaders[relative] = Shader::PrepareSlang(text, path);
	});

	SetStatus("Starting");
	s_state = PackageState::RUNNING;
	s_thread = std::thread(Run, options, player, title, excludes,
		File::GetPath("[assets]"), File::GetProjectFile(), registryFile, File::GetProjectDir() + "/user/cook_cache",
		key, std::move(secretsJson), hardened, TextureCook::ProjectDefaults(),
		Data::GetBool("Cook Meshes", true, DataTarget::GAME), Data::GetBool("Cook Animations", true, DataTarget::GAME), names, std::move(slangShaders));
	return true;
}

void Packager::Update()
{
	const PackageState state = s_state;
	if (state == PackageState::RUNNING || s_logged)
		return;

	if (s_thread.joinable())
		s_thread.join();
	s_logged = true;

	if (state == PackageState::DONE)
		GAUNTLET_LOGI("Packaged the game to {} ({})", GetPackageDir(), GetStatus());
	else if (state == PackageState::FAILED)
		GAUNTLET_LOGE("Packaging failed: {}", GetStatus());
}

void Packager::Shutdown()
{
	if (s_thread.joinable())
		s_thread.join();
}

PackageState Packager::GetState() { return s_state; }
float Packager::GetProgress() { return s_progress; }

String Packager::GetStatus()
{
	std::lock_guard<std::mutex> lock(s_mutex);
	return s_status;
}

String Packager::GetPackageDir()
{
	std::lock_guard<std::mutex> lock(s_mutex);
	return s_packageDir;
}

String Packager::GetZipPath()
{
	std::lock_guard<std::mutex> lock(s_mutex);
	return s_zipPath;
}
