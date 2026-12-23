#include "gauntlet/editor/core/play_windows.hpp"
#include "gauntlet/editor/core/packager.hpp"

#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/modules/network.hpp>

#include <imgui.h>
#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#if defined(GAUNTLET_PLATFORM_PC)
#include <windows.h>
#undef CreateDirectory
#else
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace
{
	constexpr int MAX_WINDOWS = 4;

#if defined(GAUNTLET_PLATFORM_PC)
	List<PROCESS_INFORMATION> s_processes;
#else
	List<pid_t> s_processes;
#endif

	int Count() { return std::clamp(Data::GetInt("Play Windows", 1, DataTarget::EDITOR), 1, MAX_WINDOWS); }
	bool Online() { return Data::GetBool("Play Online", false, DataTarget::EDITOR); }

	// Splits a command line at spaces, keeping "quoted parts" whole.
	List<String> SplitArguments(const String& line)
	{
		List<String> out;
		String current;
		bool quoted = false, any = false;
		for (char c : line)
		{
			if (c == '"')
			{
				quoted = !quoted;
				any = true;
			}
			else if (c == ' ' && !quoted)
			{
				if (any)
					out.push_back(current);
				current.clear();
				any = false;
			}
			else
			{
				current += c;
				any = true;
			}
		}
		if (any)
			out.push_back(current);
		return out;
	}

	// Where window n (1..3) goes: down the right of the screen, then along the bottom, so the
	// editor stays in view on the left.
	String Placement(int n)
	{
		SDL_Rect area{ 0, 0, 1920, 1080 };
		SDL_GetDisplayUsableBounds(0, &area);
		const int w = area.w * 2 / 5;
		const int h = w * 10 / 16;
		const int x = n == 3 ? area.x + area.w - 2 * w - 24 : area.x + area.w - w - 12;
		const int y = n == 1 ? area.y + 40 : area.y + area.h - h - 12;
		char buf[64];
		snprintf(buf, sizeof(buf), "%d,%d,%d,%d", x, y, w, h);
		return buf;
	}

	bool Launch(const String& exe, const List<String>& args, const String& window)
	{
#if defined(GAUNTLET_PLATFORM_PC)
		String commandLine = "\"" + exe + "\"";
		for (const auto& a : args)
			commandLine += a.find(' ') != String::npos ? " \"" + a + "\"" : " " + a;
		// The game places its window from GAUNTLET_WINDOW (window_sdl.cpp); the child inherits it.
		SetEnvironmentVariableA("GAUNTLET_WINDOW", window.c_str());
		STARTUPINFOA si{};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi{};
		const String dir = File::GetExecutableDir();
		const bool ok = CreateProcessA(exe.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi);
		SetEnvironmentVariableA("GAUNTLET_WINDOW", nullptr);
		if (!ok)
			return false;
		CloseHandle(pi.hThread);
		s_processes.push_back(pi);
		return true;
#else
		const pid_t pid = fork();
		if (pid < 0)
			return false;
		if (pid == 0)
		{
			setenv("GAUNTLET_WINDOW", window.c_str(), 1);
			if (chdir(File::GetExecutableDir().c_str()) != 0) {}
			List<char*> argv;
			argv.push_back(const_cast<char*>(exe.c_str()));
			for (const auto& a : args)
				argv.push_back(const_cast<char*>(a.c_str()));
			argv.push_back(nullptr);
			execv(exe.c_str(), argv.data());
			_exit(127);
		}
		s_processes.push_back(pid);
		return true;
#endif
	}
}

void PlayWindows::Initialize()
{
	Data::Declare<int>("Play Windows", 1, DataTarget::EDITOR, "How many copies of the game Play runs: the editor's Game view and the rest in their own windows (1 to 4), for trying a network game.");
	Data::Declare<bool>("Play Online", false, DataTarget::EDITOR, "With more than one Play window: the editor's game hosts (--host) and the other windows join it (--join), for a game that hosts or joins from the command line. Off, every copy starts as the game does and you host and join from its own menus.");
	Data::Declare<String>("Play Window Arguments", "--net-overlay", DataTarget::EDITOR, "Added to the command line of each extra Play window, such as --net-sim loss=5,latency=50 or --net-overlay.");
}

int PlayWindows::GetCount()
{
	return Count();
}

void PlayWindows::Start()
{
	Stop();
	const int count = Count();
	if (count < 2)
		return;

	const bool online = Online();
	const int port = Data::GetInt("Network Port", 7777, DataTarget::GAME);
	if (online)
		Network::StartWith(true, "");

	const String exe = Packager::GetGameExecutable();
	List<String> args;
	args.push_back(File::GetProjectFile());
	if (online)
	{
		args.push_back("--join");
		args.push_back("127.0.0.1:" + std::to_string(port));
	}
	for (const auto& a : SplitArguments(Data::GetString("Play Window Arguments", "", DataTarget::EDITOR)))
		args.push_back(a);

	for (int n = 1; n < count; ++n)
	{
		if (!Launch(exe, args, Placement(n)))
		{
			GAUNTLET_LOGE("Play: couldn't start {}", exe);
			break;
		}
	}
	GAUNTLET_LOGI("Play: {} more window{}{}", s_processes.size(), s_processes.size() == 1 ? "" : "s", online ? ", joining the editor's game" : "");
}

void PlayWindows::Stop()
{
#if defined(GAUNTLET_PLATFORM_PC)
	for (auto& pi : s_processes)
	{
		if (WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT)
			TerminateProcess(pi.hProcess, 0);
		CloseHandle(pi.hProcess);
	}
#else
	for (pid_t pid : s_processes)
	{
		kill(pid, SIGTERM);
		waitpid(pid, nullptr, 0);
	}
#endif
	s_processes.clear();
}

void PlayWindows::DrawSettings()
{
	int& count = Data::GetInt("Play Windows", 1, DataTarget::EDITOR);
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
	if (ImGui::SliderInt("Windows", &count, 1, MAX_WINDOWS))
		count = std::clamp(count, 1, MAX_WINDOWS);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("How many copies of the game Play runs: the editor's Game view and the rest in their own windows");

	ImGui::BeginDisabled(count < 2);
	bool& online = Data::GetBool("Play Online", false, DataTarget::EDITOR);
	ImGui::Checkbox("Start online: the editor hosts, the windows join", &online);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Starts the editor's game with --host and the windows with --join 127.0.0.1. Off, each copy starts as the game does, and you host and join from its own menus");
	String& extra = Data::GetString("Play Window Arguments", "--net-overlay", DataTarget::EDITOR);
	char buf[256];
	snprintf(buf, sizeof(buf), "%s", extra.c_str());
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18);
	if (ImGui::InputText("Arguments", buf, sizeof(buf)))
		extra = buf;
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Added to each extra window's command line: --net-sim loss=5,latency=50 --net-overlay");
	ImGui::EndDisabled();
}
