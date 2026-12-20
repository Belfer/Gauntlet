#include "gauntlet/editor/core/projects.hpp"

#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/version.hpp>

#include <cereal/external/rapidjson/document.h>
#include <cereal/external/rapidjson/prettywriter.h>
#include <cereal/external/rapidjson/stringbuffer.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

#if defined(GAUNTLET_PLATFORM_PC)
#include <windows.h>
#include <shobjidl.h>
#undef CreateDirectory
#endif

namespace fs = std::filesystem;

static List<String> s_recent;
static bool s_lightTheme = false;
static constexpr size_t MAX_RECENT = 12;

static String Generic(String path)
{
	for (auto& c : path)
		if (c == '\\') c = '/';
	return path;
}

static String SettingsPath()
{
	return File::GetUserDataDir("Gauntlet Editor") + "/projects.json";
}

static bool WriteFile(const fs::path& path, const String& text)
{
	std::ofstream file(path, std::ios::binary);
	if (!file.is_open())
		return false;
	file << text;
	return file.good();
}

void Projects::Load()
{
	s_recent.clear();
	std::ifstream file(fs::u8path(SettingsPath()), std::ios::binary);
	if (!file.is_open())
		return;
	const String text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

	rapidjson::Document doc;
	if (doc.Parse(text.c_str()).HasParseError() || !doc.IsObject())
		return;
	if (doc.HasMember("recent") && doc["recent"].IsArray())
		for (const auto& v : doc["recent"].GetArray())
			if (v.IsString())
				s_recent.push_back(v.GetString());
	if (doc.HasMember("lightTheme") && doc["lightTheme"].IsBool())
		s_lightTheme = doc["lightTheme"].GetBool();
}

void Projects::Save()
{
	rapidjson::StringBuffer buffer;
	rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
	writer.SetIndent(' ', 4);
	writer.StartObject();
	writer.Key("recent");
	writer.StartArray();
	for (const auto& path : s_recent)
		writer.String(path.c_str());
	writer.EndArray();
	writer.Key("lightTheme");
	writer.Bool(s_lightTheme);
	writer.EndObject();

	std::error_code ec;
	const fs::path path = fs::u8path(SettingsPath());
	fs::create_directories(path.parent_path(), ec);
	if (!WriteFile(path, buffer.GetString()))
		GAUNTLET_LOGW("Could not save the recent projects to {}", SettingsPath());
}

const List<String>& Projects::GetRecent()
{
	return s_recent;
}

void Projects::AddRecent(const String& projectFile)
{
	const String path = Generic(projectFile);
	s_recent.erase(std::remove(s_recent.begin(), s_recent.end(), path), s_recent.end());
	s_recent.insert(s_recent.begin(), path);
	if (s_recent.size() > MAX_RECENT)
		s_recent.resize(MAX_RECENT);
}

void Projects::RemoveRecent(const String& projectFile)
{
	s_recent.erase(std::remove(s_recent.begin(), s_recent.end(), projectFile), s_recent.end());
}

bool Projects::GetLightTheme()
{
	return s_lightTheme;
}

void Projects::SetLightTheme(bool light)
{
	s_lightTheme = light;
}

String Projects::GetName(const String& projectFile)
{
	return fs::u8path(projectFile).stem().u8string();
}

String Projects::Create(const String& folder, const String& name, String& error)
{
	if (name.empty())
	{
		error = "Give the project a name.";
		return "";
	}
	for (char c : name)
	{
		if (!(isalnum((unsigned char)c) || c == ' ' || c == '_' || c == '-'))
		{
			error = "Use letters, digits, spaces, '-' and '_' in the name.";
			return "";
		}
	}
	if (folder.empty())
	{
		error = "Choose a location.";
		return "";
	}

	std::error_code ec;
	const fs::path dir = fs::u8path(folder) / fs::u8path(name);
	if (fs::exists(dir, ec) && !fs::is_empty(dir, ec))
	{
		error = "'" + Generic(dir.u8string()) + "' already exists.";
		return "";
	}

	fs::create_directories(dir / "assets", ec);
	if (!ec) fs::create_directories(dir / "settings", ec);
	if (ec)
	{
		error = "Could not create '" + Generic(dir.u8string()) + "': " + ec.message();
		return "";
	}

	const fs::path projectFile = dir / fs::u8path(name + ".project");
	const String project =
		"{\n"
		"    \"Name\": \"" + name + "\",\n"
		"    \"Engine\": \"" GAUNTLET_VERSION_STR "\"\n"
		"}\n";
	const String settings =
		"{\n"
		"    \"int\": {\n"
		"        \"Window Height\": 720,\n"
		"        \"Window Width\": 1280\n"
		"    },\n"
		"    \"string\": {\n"
		"        \"Main Scene\": \"[assets]/main.scene\",\n"
		"        \"Package Exclude\": \"*.fbx;*.png\",\n"
		"        \"Title\": \"" + name + "\"\n"
		"    }\n"
		"}\n";
	const String game =
		"// The game's entry point: the engine calls these on the Game class.\n"
		"// GameObject classes in any script under assets/ can be added to scenes.\n"
		"class Game {\n"
		"    // Before the window opens. The title and window size are in settings/game.json.\n"
		"    static config() {\n"
		"    }\n"
		"\n"
		"    // When the game starts.\n"
		"    static init() {\n"
		"    }\n"
		"\n"
		"    // Every frame.\n"
		"    static update() {\n"
		"    }\n"
		"\n"
		"    static render() {\n"
		"    }\n"
		"}\n";
	const String gitignore =
		"# Editor state and play-mode saves\n"
		"user/\n"
		"# Packaged builds\n"
		"package/\n";

	if (!WriteFile(projectFile, project) || !WriteFile(dir / "settings" / "game.json", settings)
		|| !WriteFile(dir / "assets" / "game.wren", game) || !WriteFile(dir / ".gitignore", gitignore))
	{
		error = "Could not write the project files in '" + Generic(dir.u8string()) + "'.";
		return "";
	}

	GAUNTLET_LOGI("Created project {}", Generic(projectFile.u8string()));
	return Generic(projectFile.u8string());
}

String Projects::GetDefaultFolder()
{
#if defined(GAUNTLET_PLATFORM_PC)
	char* pValue = nullptr;
	size_t len = 0;
	_dupenv_s(&pValue, &len, "USERPROFILE");
	if (pValue != nullptr)
	{
		const String path = Generic(String(pValue)) + "/Documents/Gauntlet Projects";
		free(pValue);
		return path;
	}
#else
	if (const char* home = std::getenv("HOME"))
		return String(home) + "/Gauntlet Projects";
#endif
	return File::GetExecutableDir();
}

#if defined(GAUNTLET_PLATFORM_PC)
static std::wstring Widen(const String& text)
{
	if (text.empty())
		return {};
	const int len = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0);
	std::wstring out(len, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int)text.size(), out.data(), len);
	return out;
}

static String Narrow(const wchar_t* text)
{
	const int len = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
	if (len <= 1)
		return {};
	String out(len - 1, '\0');
	WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), len, nullptr, nullptr);
	return out;
}

static String Browse(bool pickFolder, const String& start)
{
	String result;
	const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

	IFileOpenDialog* dialog = nullptr;
	if (SUCCEEDED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dialog))))
	{
		DWORD options = 0;
		dialog->GetOptions(&options);
		dialog->SetOptions(options | FOS_FORCEFILESYSTEM | (pickFolder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
		if (pickFolder)
		{
			dialog->SetTitle(L"Choose where to create the project");
		}
		else
		{
			const COMDLG_FILTERSPEC filter[] = { { L"Gauntlet project (*.project)", L"*.project" } };
			dialog->SetFileTypes(1, filter);
			dialog->SetTitle(L"Open project");
		}

		if (!start.empty())
		{
			IShellItem* folder = nullptr;
			if (SUCCEEDED(SHCreateItemFromParsingName(Widen(start).c_str(), nullptr, IID_PPV_ARGS(&folder))))
			{
				dialog->SetFolder(folder);
				folder->Release();
			}
		}

		if (SUCCEEDED(dialog->Show(GetActiveWindow())))
		{
			IShellItem* item = nullptr;
			if (SUCCEEDED(dialog->GetResult(&item)))
			{
				PWSTR path = nullptr;
				if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
				{
					result = Generic(Narrow(path));
					CoTaskMemFree(path);
				}
				item->Release();
			}
		}
		dialog->Release();
	}

	if (SUCCEEDED(init))
		CoUninitialize();
	return result;
}
#endif

String Projects::BrowseForProject()
{
#if defined(GAUNTLET_PLATFORM_PC)
	return Browse(false, "");
#else
	return "";
#endif
}

String Projects::BrowseForFolder(const String& start)
{
#if defined(GAUNTLET_PLATFORM_PC)
	return Browse(true, start);
#else
	return "";
#endif
}

bool Projects::Launch(const String& projectFile)
{
#if defined(GAUNTLET_PLATFORM_PC)
	wchar_t exe[MAX_PATH];
	GetModuleFileNameW(nullptr, exe, MAX_PATH);
	std::wstring commandLine = L"\"" + std::wstring(exe) + L"\" \"" + Widen(projectFile) + L"\"";

	STARTUPINFOW si{};
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi{};
	if (!CreateProcessW(exe, commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
	{
		GAUNTLET_LOGE("Could not start the editor for {}", projectFile);
		return false;
	}
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return true;
#else
	const String cmd = "\"" + File::GetExecutableDir() + "/GauntletEditor\" \"" + projectFile + "\" &";
	return std::system(cmd.c_str()) == 0;
#endif
}
