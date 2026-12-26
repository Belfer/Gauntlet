#include "gauntlet/editor/core/shader_cook.hpp"

#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/framework/resources/shader.hpp>

#include <cereal/external/rapidjson/document.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <map>
#include <sstream>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace
{
	constexpr const char* BEGIN_SOURCE = "#pragma begin-source\n";

	bool ReadFile(const fs::path& path, String& out)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in)
			return false;
		std::stringstream ss;
		ss << in.rdbuf();
		out = ss.str();
		return true;
	}

	bool WriteFile(const fs::path& path, const String& text)
	{
		std::error_code ec;
		const fs::path temp = path.string() + ".tmp";
		{
			std::ofstream out(temp, std::ios::binary | std::ios::trunc);
			if (!out || !out.write(text.data(), static_cast<std::streamsize>(text.size())))
				return false;
		}
		fs::rename(temp, path, ec);
		if (ec)
			fs::remove(temp, ec);
		return !ec;
	}

	String Quote(const String& arg)
	{
		if (!arg.empty() && arg.find_first_of(" \t\"") == String::npos)
			return arg;
		String out = "\"";
		for (char c : arg)
		{
			if (c == '"')
				out += '\\';
			out += c;
		}
		return out + "\"";
	}

	// Runs a tool, its output (both streams) into log; true when it exits with 0.
	bool RunTool(const List<String>& args, const fs::path& log)
	{
		String commandLine;
		for (const auto& arg : args)
			commandLine += (commandLine.empty() ? "" : " ") + Quote(arg);
#if defined(_WIN32)
		SECURITY_ATTRIBUTES sa{};
		sa.nLength = sizeof(sa);
		sa.bInheritHandle = TRUE;
		HANDLE file = CreateFileW(log.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file == INVALID_HANDLE_VALUE)
			return false;
		STARTUPINFOA si{};
		si.cb = sizeof(si);
		si.dwFlags = STARTF_USESTDHANDLES;
		si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
		si.hStdOutput = file;
		si.hStdError = file;
		PROCESS_INFORMATION pi{};
		const bool started = CreateProcessA(nullptr, commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi) != 0;
		CloseHandle(file);
		if (!started)
			return false;
		WaitForSingleObject(pi.hProcess, INFINITE);
		DWORD code = 1;
		GetExitCodeProcess(pi.hProcess, &code);
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		return code == 0;
#else
		return std::system((commandLine + " > " + Quote(log.string()) + " 2>&1").c_str()) == 0;
#endif
	}

	// A tool's messages, without the work folder's path in them.
	String ToolLog(const fs::path& log, const fs::path& work)
	{
		String text;
		ReadFile(log, text);
		for (const String& dir : { work.string() + "\\", work.generic_string() + "/", work.string() + "/" })
		{
			SizeType at;
			while ((at = text.find(dir)) != String::npos)
				text.erase(at, dir.size());
		}
		while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' '))
			text.pop_back();
		return text.empty() ? String("(no messages)") : text;
	}

	bool IsWordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

	// Replaces the identifier from (whole words only) with to.
	String ReplaceWord(const String& text, const String& from, const String& to)
	{
		String out;
		out.reserve(text.size());
		SizeType at = 0;
		while (true)
		{
			const SizeType found = text.find(from, at);
			if (found == String::npos)
				break;
			const bool startOk = found == 0 || !IsWordChar(text[found - 1]);
			const SizeType end = found + from.size();
			const bool endOk = end >= text.size() || !IsWordChar(text[end]);
			out.append(text, at, found - at);
			out += startOk && endOk ? to : from;
			at = end;
		}
		out.append(text, at, String::npos);
		return out;
	}

	String Trim(const String& s)
	{
		const auto a = s.find_first_not_of(" \t\r\n");
		if (a == String::npos) return "";
		const auto b = s.find_last_not_of(" \t\r\n");
		return s.substr(a, b - a + 1);
	}

	// The lines of text, except those that start (after spaces) with one of the prefixes.
	String DropLines(const String& text, std::initializer_list<const char*> prefixes)
	{
		std::istringstream lines(text);
		String line, out;
		while (std::getline(lines, line))
		{
			const String trimmed = Trim(line);
			bool drop = false;
			for (const char* prefix : prefixes)
				drop = drop || trimmed.rfind(prefix, 0) == 0;
			if (!drop)
				out += line + "\n";
		}
		return out;
	}

	// Slang names a cbuffer's type SLANG_ParameterGroup_<Name>_std140: the block gets its own
	// name back (the engine binds blocks by name) and the instance is <Name>_ubo.
	String NameBlocks(String text)
	{
		static const String PREFIX = "SLANG_ParameterGroup_";
		static const String SUFFIX = "_std140";
		List<String> names;
		SizeType at = 0;
		while ((at = text.find(PREFIX, at)) != String::npos)
		{
			SizeType end = at + PREFIX.size();
			while (end < text.size() && IsWordChar(text[end])) ++end;
			const String full = text.substr(at, end - at);
			if (full.size() > PREFIX.size() + SUFFIX.size() && full.compare(full.size() - SUFFIX.size(), SUFFIX.size(), SUFFIX) == 0)
			{
				const String name = full.substr(PREFIX.size(), full.size() - PREFIX.size() - SUFFIX.size());
				if (std::find(names.begin(), names.end(), name) == names.end())
					names.push_back(name);
			}
			at = end;
		}
		for (const auto& name : names)
		{
			text = ReplaceWord(text, name, name + "_ubo");
			text = ReplaceWord(text, PREFIX + name + SUFFIX, name);
		}
		return text;
	}

	// GLSL ES from SPIRV-Cross as the GL backend wants it: no #version or precision lines (the
	// backend puts its own first) and the blocks named.
	String CleanGlsl(const String& glsl)
	{
		return NameBlocks(DropLines(glsl, { "#version", "precision " }));
	}

	struct Varying { String name; int location = 0; };

	// "inputs" or "outputs" of spirv-cross --reflect's JSON.
	bool ReadVaryings(const String& json, const char* key, List<Varying>& out)
	{
		rapidjson::Document doc;
		doc.Parse(json.c_str());
		if (doc.HasParseError() || !doc.IsObject())
			return false;
		if (!doc.HasMember(key))
			return true;
		const auto& list = doc[key];
		if (!list.IsArray())
			return false;
		for (const auto& v : list.GetArray())
			if (v.IsObject() && v.HasMember("name") && v.HasMember("location") && v["name"].IsString() && v["location"].IsInt())
				out.push_back({ v["name"].GetString(), v["location"].GetInt() });
		return true;
	}

	String Env(const char* name)
	{
		const char* value = std::getenv(name);
		return value ? String(value) : String();
	}

	// path, path.exe, or the name on PATH; empty when none is there.
	String FindProgram(const List<String>& candidates, const char* name)
	{
		std::error_code ec;
		for (const auto& c : candidates)
		{
			if (c.empty()) continue;
			if (fs::is_regular_file(fs::u8path(c), ec)) return c;
			if (fs::is_regular_file(fs::u8path(c + ".exe"), ec)) return c + ".exe";
		}
		const String path = Env("PATH");
#if defined(_WIN32)
		const char sep = ';';
#else
		const char sep = ':';
#endif
		std::istringstream dirs(path);
		String dir;
		while (std::getline(dirs, dir, sep))
		{
			if (dir.empty()) continue;
			const fs::path p = fs::u8path(dir) / name;
			if (fs::is_regular_file(p, ec)) return p.u8string();
			if (fs::is_regular_file(p.string() + ".exe", ec)) return p.u8string() + ".exe";
		}
		return String();
	}

	std::atomic<u32> s_workCounter{ 0 };

	// Which version of a tool this is, for the cook cache: what it says its version is
	// (slangc -version, spirv-cross --revision without its build time), asked once per run.
	String ToolStamp(const String& path, const char* versionArg)
	{
		static std::mutex s_mutex;
		static std::map<String, String> s_stamps;
		std::lock_guard<std::mutex> lock(s_mutex);
		const auto known = s_stamps.find(path);
		if (known != s_stamps.end())
			return known->second;
		std::error_code ec;
		const fs::path log = fs::temp_directory_path(ec) / ("gauntlet_tool_version_" + std::to_string(s_workCounter++) + ".log");
		String text;
		if (!RunTool({ path, versionArg }, log) || !ReadFile(log, text))
			text = path + ";" + std::to_string(fs::file_size(fs::u8path(path), ec)); // at least the file
		fs::remove(log, ec);
		const SizeType built = text.find(" Timestamp:");
		if (built != String::npos)
			text.erase(built, text.find('\n', built) == String::npos ? String::npos : text.find('\n', built) - built);
		return s_stamps[path] = Trim(text) + "\n";
	}
}

bool ShaderCook::FindTools(String& slangc, String& spirvCross, String& error)
{
#if defined(GAUNTLET_SLANG_DIR)
	const String builtSlang = String(GAUNTLET_SLANG_DIR) + "/bin/slangc";
#else
	const String builtSlang;
#endif
	// The editor's own copies (tools/ next to it, see engine/cmake/ShaderTools.cmake) come right
	// after an explicit override, so a release needs nothing installed.
	const String tools = File::GetExecutableDir() + "/tools";
	const String slangDir = Env("SLANG_DIR");
	slangc = FindProgram({ Env("GAUNTLET_SLANGC"), tools + "/slang/bin/slangc", slangDir.empty() ? String() : slangDir + "/bin/slangc", builtSlang }, "slangc");

	const String vulkan = Env("VULKAN_SDK");
	spirvCross = FindProgram({ Env("GAUNTLET_SPIRV_CROSS"), tools + "/spirv-cross", vulkan.empty() ? String() : vulkan + "/Bin/spirv-cross",
		vulkan.empty() ? String() : vulkan + "/bin/spirv-cross" }, "spirv-cross");

	if (slangc.empty())
		error = "Slang's compiler (slangc) isn't found: the editor's tools/slang folder is missing; set SLANG_DIR to where Slang is (or GAUNTLET_SLANGC to slangc), or put it on PATH";
	else if (spirvCross.empty())
		error = "spirv-cross isn't found: the editor's tools folder is missing it; install the Vulkan SDK (VULKAN_SDK), set GAUNTLET_SPIRV_CROSS, or put it on PATH";
	static std::atomic<bool> s_logged{ false };
	if (!slangc.empty() && !spirvCross.empty() && !s_logged.exchange(true))
		GAUNTLET_LOGI("Shader cook: {}, {}", slangc, spirvCross);
	return !slangc.empty() && !spirvCross.empty();
}

bool ShaderCook::Cook(const String& prepared, const String& target, const String& cacheDir, String& cooked, String& error)
{
	if (target != "gles")
		return error = "unknown shader target '" + target + "'", false;
	const SizeType split = prepared.find(BEGIN_SOURCE);
	if (split == String::npos)
		return error = "not a prepared Slang shader", false;

	std::error_code ec;
	String slangc, spirvCross;
	if (!FindTools(slangc, spirvCross, error))
		return false;

	// Cached by the source, the target and the tools that cook it: other tools (an upgrade, or
	// GAUNTLET_SLANGC pointing elsewhere) cook it again.
	const String name = Shader::CookCacheName(prepared + "\n" + ToolStamp(slangc, "-version") + ToolStamp(spirvCross, "--revision"), target);
	// A game run from the project has no tools to ask, so it looks the shader up by its source
	// alone (Shader::Build): keep a copy under that name too, what these tools cooked.
	const auto publish = [&]()
	{
		if (cacheDir.empty())
			return;
		const fs::path plain = fs::u8path(cacheDir) / Shader::CookCacheName(prepared, target);
		String current;
		if (!ReadFile(plain, current) || current != cooked)
			WriteFile(plain, cooked);
	};
	if (!cacheDir.empty() && ReadFile(fs::u8path(cacheDir) / name, cooked) && !cooked.empty())
	{
		publish();
		return true;
	}

	const fs::path work = (cacheDir.empty() ? fs::temp_directory_path(ec) / "gauntlet_shader_cook" : fs::u8path(cacheDir) / "work")
		/ (name.substr(0, 16) + "-" + std::to_string(s_workCounter++));
	fs::create_directories(work, ec);
	struct Cleanup { fs::path dir; ~Cleanup() { std::error_code e; fs::remove_all(dir, e); } } cleanup{ work };

	if (!WriteFile(work / "shader.slang", prepared.substr(split + std::strlen(BEGIN_SOURCE))))
		return error = "can't write to " + work.u8string(), false;

	struct Stage { const char* name; const char* entry; const char* slangStage; String spv, text; };
	Stage stages[2] = { { "vertex", "vertexMain", "vertex" }, { "pixel", "pixelMain", "fragment" } };
	for (Stage& st : stages)
	{
		st.spv = (work / (String(st.name) + ".spv")).u8string();
		List<String> args = { slangc, (work / "shader.slang").u8string(), "-entry", st.entry, "-stage", st.slangStage,
			"-target", "spirv", "-matrix-layout-column-major", "-fvk-use-entrypoint-name", "-o", st.spv };
		if (!RunTool(args, work / "slangc.log"))
			return error = String(st.name) + " stage: " + ToolLog(work / "slangc.log", work), false;
	}

	// GLSL ES 3.00 links varyings by name: both stages call each one gauntlet_v<location>.
	List<Varying> outs, ins;
	String json;
	if (!RunTool({ spirvCross, stages[0].spv, "--reflect", "--output", (work / "vertex.json").u8string() }, work / "reflect.log")
		|| !ReadFile(work / "vertex.json", json) || !ReadVaryings(json, "outputs", outs)
		|| !RunTool({ spirvCross, stages[1].spv, "--reflect", "--output", (work / "pixel.json").u8string() }, work / "reflect.log")
		|| !ReadFile(work / "pixel.json", json) || !ReadVaryings(json, "inputs", ins))
		return error = "spirv-cross --reflect: " + ToolLog(work / "reflect.log", work), false;

	for (int i = 0; i < 2; ++i)
	{
		List<String> args = { spirvCross, stages[i].spv, "--es", "--version", "300", "--output", (work / (String(stages[i].name) + ".glsl")).u8string() };
		for (const Varying& v : i == 0 ? outs : ins)
			for (const String& a : { String("--rename-interface-variable"), String(i == 0 ? "out" : "in"), std::to_string(v.location), "gauntlet_v" + std::to_string(v.location) })
				args.push_back(a);
		String glsl;
		if (!RunTool(args, work / "cross.log") || !ReadFile(work / (String(stages[i].name) + ".glsl"), glsl))
			return error = String(stages[i].name) + " stage, spirv-cross: " + ToolLog(work / "cross.log", work), false;
		stages[i].text = CleanGlsl(glsl);
	}

	// The #pragma lines (but language: this is no longer Slang), then the stages.
	cooked.clear();
	std::istringstream header(prepared.substr(0, split));
	String line;
	while (std::getline(header, line))
		if (line.rfind("#pragma language", 0) != 0 && !line.empty())
			cooked += line + "\n";
	cooked += "#pragma cooked " + target + "\n";
	for (const Stage& st : stages)
		cooked += String("#pragma stage ") + st.name + "\n" + st.text + (st.text.empty() || st.text.back() == '\n' ? "" : "\n");

	if (!cacheDir.empty())
	{
		fs::create_directories(fs::u8path(cacheDir), ec);
		WriteFile(fs::u8path(cacheDir) / name, cooked);
		publish();
	}
	return true;
}
