#include "gauntlet/editor/core/packager.hpp"
#include "gauntlet/editor/core/pack_writer.hpp"

#include <gauntlet/engine/core/asset_header.hpp>
#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/containers/list.hpp>

#include <atomic>
#include <cstring>
#include <filesystem>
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

	void Run(PackageOptions options, String gameExe, String title, String excludeText,
		String assetsDir, String projectFile, String registryFile, String cacheDir)
	{
		std::error_code ec;
		const List<String> excludes = SplitPatterns(excludeText);

		const fs::path outDir = fs::path(options.outputDir);
		const fs::path packageDir = outDir / title;
		const fs::path exeDir = fs::path(gameExe).parent_path();

		const auto fail = [&](const String& message)
		{
			SetStatus(message);
			s_state = PackageState::FAILED;
		};

		// Only ever delete a folder this packager made before.
		if (fs::exists(packageDir))
		{
			// Packages carry <Title>.project (older ones settings/game.json).
			const bool isPackage = fs::exists(packageDir / fs::u8path(title + ".project"))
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

		// Collect the files first so progress is real.
		struct Copy { fs::path from, to; };
		List<Copy> copies;
		copies.push_back({ gameExe, packageDir / ExecutableName(title) });
		copies.push_back({ projectFile, packageDir / fs::u8path(title + ".project") });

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
			PackWriteOptions packOptions;
			packOptions.cacheDir = cacheDir;
			packOptions.progress = [&](float progress, const String& status)
			{
				SetStatus(status);
				s_progress = 0.05f + 0.8f * progress;
			};
			if (!PackWriter::Write((packageDir / "paks" / "base.gpak").u8string(), packed, packOptions, packResult))
				return fail("Could not write the pack: " + packResult.error);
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

		{
			std::lock_guard<std::mutex> lock(s_mutex);
			s_packageDir = Generic(packageDir);
			s_zipPath = zipPath;
			const auto mb = [](u64 b) { return std::to_string((b + (1 << 19)) >> 20); };
			if (options.pack)
				s_status = std::to_string(packResult.files) + " assets packed, " + mb(packResult.rawBytes) + " MB into " + mb(packResult.storedBytes)
					+ " MB (" + std::to_string(packResult.cached) + " from the cook cache), " + mb(bytes) + " MB of program files"
					+ (skipped ? ", " + std::to_string(skipped) + " source files left out" : "");
			else
				s_status = std::to_string(copies.size()) + " files, " + mb(bytes) + " MB"
					+ (skipped ? ", " + std::to_string(skipped) + " source files left out" : "");
		}
		s_progress = 1.0f;
		s_state = PackageState::DONE;
	}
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

	// The package ships the .project file as it is on disk, so write any setting edits first.
	Data::Save(DataTarget::GAME);

	// The asset registry lives on this thread, so write the package's copy of it now.
	const String registryFile = (std::filesystem::temp_directory_path() / "gauntlet_package_registry.json").string();
	if (!AssetRegistry::WritePackageRegistry(registryFile))
	{
		SetStatus("Could not write the asset registry for the package.");
		s_state = PackageState::FAILED;
		return false;
	}

	SetStatus("Starting");
	s_state = PackageState::RUNNING;
	s_thread = std::thread(Run, options, gameExe, title, excludes,
		File::GetPath("[assets]"), File::GetProjectFile(), registryFile, File::GetProjectDir() + "/user/cook_cache");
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
