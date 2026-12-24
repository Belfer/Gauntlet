#include "gauntlet/editor/views/package_view.hpp"

#include "gauntlet/editor/core/packager.hpp"
#include "gauntlet/editor/core/toolbar.hpp"

#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <IconsFontAwesome5.h>

#if defined(GAUNTLET_PLATFORM_PC)
#include <windows.h>
#include <shellapi.h>
#undef CreateDirectory
#endif

static void ShowInFolder(const String& path)
{
#if defined(GAUNTLET_PLATFORM_PC)
	String native = path;
	for (auto& c : native) if (c == '/') c = '\\';
	const String args = "/select,\"" + native + "\"";
	ShellExecuteA(NULL, "open", "explorer.exe", args.c_str(), NULL, SW_SHOWDEFAULT);
#elif defined(GAUNTLET_PLATFORM_LINUX)
	const auto slash = path.find_last_of('/');
	const String cmd = "xdg-open \"" + (slash == String::npos ? path : path.substr(0, slash)) + "\" &";
	(void)system(cmd.c_str());
#endif
}

static void Hint(const char* text)
{
	ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
	ImGui::TextWrapped("%s", text);
	ImGui::PopStyleColor();
}

void PackageView::Present(bool& show)
{
	Packager::Update();

	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + 120), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.0f));
	static int s_lastFrame = -10;
	if (ImGui::GetFrameCount() > s_lastFrame + 1)
		ImGui::SetNextWindowFocus();
	s_lastFrame = ImGui::GetFrameCount();
	if (!ImGui::Begin(ICON_FA_BOX "  Package Game###PackageGame", &show, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::End();
		return;
	}

	const PackageState state = Packager::GetState();
	const bool running = state == PackageState::RUNNING;

	String& title = Data::GetString("Title", "Game", DataTarget::GAME);
	String& excludes = Data::GetString("Package Exclude", "*.fbx;*.png", DataTarget::GAME);
	String& outputDir = Data::GetString("Package Output Folder", File::GetProjectDir() + "/package", DataTarget::EDITOR);
	bool& zip = Data::GetBool("Package Zip", true, DataTarget::EDITOR);
	bool& pack = Data::GetBool("Package Pack Assets", true, DataTarget::EDITOR);
	bool& encrypt = Data::GetBool("Package Encrypt", true, DataTarget::GAME);
	String& playerKind = Data::GetString("Package Player", "standard", DataTarget::GAME);

	ImGui::BeginDisabled(running);
	ImGui::PushItemWidth(360);
	ImGui::InputText("Output folder", &outputDir);
	ImGui::InputText("Leave out", &excludes);
	ImGui::PopItemWidth();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Source files the game doesn't load, separated by ';'.\nSaved in the project settings (the .project file).");
	ImGui::Checkbox("Pack assets", &pack);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Compress the assets into paks/base.gpak (each file on its own, so loading reads only what it needs).\nOff: copy them as loose files into assets/, for debugging a package.\nCompressed files are kept in the project's user/cook_cache, so packaging again only redoes what changed.");
	ImGui::BeginDisabled(!pack);
	ImGui::Indent();
	if (ImGui::Checkbox("Encrypt", &encrypt))
		Data::Save(DataTarget::GAME);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
		ImGui::SetTooltip("Encrypt the pack with the project's pack key, and write the key into the packaged player.\nKeeps the assets out of archive tools and makes changed files fail to load; it doesn't stop someone determined.\nThe key and the game's secrets are in Settings > Secrets. Saved in the project settings.");
	ImGui::BeginDisabled(!encrypt);
	ImGui::Indent();
	bool hardened = playerKind == "hardened";
	if (ImGui::Checkbox("Hardened player", &hardened))
	{
		playerKind = hardened ? "hardened" : "standard";
		Data::Save(DataTarget::GAME);
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
		ImGui::SetTooltip("Ship GauntletHardened instead of the standard player: it has no key slot, and gets the key back with code generated for this game alone,\nso a tool made for one Gauntlet game doesn't open the next. Build it with the project's key code:\n  GauntletEditor <project> --harden <file.cpp>, then CMake -DGAUNTLET_HARDENED_KEY=<file.cpp>.\nSaved in the project settings.");
	if (hardened && !File::Exists(Packager::GetHardenedExecutable()))
		ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), ICON_FA_EXCLAMATION_TRIANGLE "  Not built: %s", Packager::GetHardenedExecutable().c_str());
	ImGui::Unindent();
	ImGui::EndDisabled();
	ImGui::Unindent();
	ImGui::EndDisabled();
	ImGui::BeginDisabled(!pack);
	String& patchFrom = Data::GetString("Package Patch From", "", DataTarget::EDITOR);
	ImGui::SetNextItemWidth(360);
	ImGui::InputTextWithHint("Patch", "(a full package)", &patchFrom);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
		ImGui::SetTooltip("The folder of a package already released. Its packs are kept, and a new paks/patch_NNN.gpak holds only the files\nthat changed since: ship that one file as the patch. Needs the same pack key. Files deleted since stay in the old packs.\nEmpty: a full package.");
	ImGui::EndDisabled();
	ImGui::Checkbox("Also make a .zip", &zip);
	ImGui::EndDisabled();

	ImGui::Spacing();
	const String target = outputDir + "/" + File::FileNameFromTitle(title);
	ImGui::Text("Creates  %s/", target.c_str());
	if (zip)
		ImGui::Text("and  %s/%s.zip", outputDir.c_str(), title.c_str());

	if (Packager::IsDebugBuild())
		ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), ICON_FA_EXCLAMATION_TRIANGLE "  This is a Debug editor, so it packages a Debug game. Use a Release build to share.");
	Hint("Packages the scenes and scripts as saved on disk.");

	ImGui::Spacing();
	ImGui::BeginDisabled(running || Toolbar::IsPlaying());
	if (ImGui::Button(ICON_FA_BOX "  Package", ImVec2(120, 0)))
	{
		PackageOptions options;
		options.outputDir = outputDir;
		options.zip = zip;
		options.pack = pack;
		options.patchFrom = pack ? Data::GetString("Package Patch From", "", DataTarget::EDITOR) : String();
		Packager::Start(options);
	}
	ImGui::EndDisabled();
	if (Toolbar::IsPlaying() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGui::SetTooltip("Stop playing first.");

	if (state != PackageState::IDLE)
	{
		ImGui::Spacing();
		if (running)
		{
			ImGui::ProgressBar(Packager::GetProgress(), ImVec2(-FLT_MIN, 0));
			Hint(Packager::GetStatus().c_str());
		}
		else if (state == PackageState::DONE)
		{
			ImGui::TextColored(ImVec4(0.5f, 0.85f, 0.5f, 1.0f), ICON_FA_CHECK "  Packaged: %s", Packager::GetStatus().c_str());
			if (ImGui::Button(ICON_FA_FOLDER_OPEN "  Show in folder"))
			{
				const String zipPath = Packager::GetZipPath();
				ShowInFolder(zipPath.empty() ? Packager::GetPackageDir() : zipPath);
			}
			const String report = Packager::GetReportPath();
			if (!report.empty())
			{
				ImGui::SameLine();
				if (ImGui::Button(ICON_FA_FILE_ALT "  Report"))
					ShowInFolder(report);
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("%s: the pack's size by type and its biggest files, before and after cooking.", report.c_str());
			}
			ImGui::SameLine();
			if (ImGui::Button(ICON_FA_PLAY "  Run it"))
			{
#if defined(GAUNTLET_PLATFORM_PC)
				const String exe = Packager::GetPackageDir() + "/" + Packager::GetPackagedExecutableName();
				ShellExecuteA(NULL, "open", exe.c_str(), NULL, Packager::GetPackageDir().c_str(), SW_SHOWDEFAULT);
#endif
			}
		}
		else
		{
			ImGui::PushTextWrapPos(500);
			ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), ICON_FA_TIMES_CIRCLE "  %s", Packager::GetStatus().c_str());
			ImGui::PopTextWrapPos();
		}
	}

	ImGui::End();
}
