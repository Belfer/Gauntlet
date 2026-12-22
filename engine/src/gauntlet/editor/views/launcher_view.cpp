#include "gauntlet/editor/views/launcher_view.hpp"
#include "gauntlet/editor/core/projects.hpp"
#include "gauntlet/editor/core/toolbar.hpp"

#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/version.hpp>

#include <imgui.h>
#include <IconsFontAwesome5.h>

#include <filesystem>

namespace fs = std::filesystem;

static const ImVec4 ACCENT = ImVec4(0.950f, 0.620f, 0.220f, 1.00f);
static const ImVec4 ERROR_COLOR = ImVec4(0.95f, 0.30f, 0.28f, 1.00f);

static bool g_creating = false;
static char g_name[64] = "";
static char g_location[512] = "";
static String g_error;
static bool g_focusName = false;

// ---- Logo -------------------------------------------------------------------------------------
// The same drawing as tools/make_icon.py (and engine/resources/icon.svg), in a 64x64 box.

static ImVec2 Map(const ImVec2& pos, float size, float x, float y)
{
	return ImVec2(pos.x + x * size / 64.0f, pos.y + y * size / 64.0f);
}

void LauncherView::DrawLogo(ImDrawList* dl, const ImVec2& pos, float size)
{
	const float k = size / 64.0f;
	const ImU32 bg = IM_COL32(0x23, 0x28, 0x33, 0xff);
	const ImU32 shield = IM_COL32(0xf2, 0x9e, 0x38, 0xff);

	dl->AddRectFilled(Map(pos, size, 2, 2), Map(pos, size, 62, 62), bg, 13.0f * k);

	// Shield: a straight top and sides, then two curves meeting in a point.
	ImVec2 pts[40];
	int n = 0;
	pts[n++] = Map(pos, size, 15, 11);
	pts[n++] = Map(pos, size, 49, 11);
	for (int i = 0; i <= 16; i++)
	{
		const float t = i / 16.0f, u = 1.0f - t;
		pts[n++] = Map(pos, size, u * u * 49 + 2 * u * t * 49 + t * t * 32, u * u * 30 + 2 * u * t * 47 + t * t * 55);
	}
	for (int i = 1; i <= 16; i++)
	{
		const float t = i / 16.0f, u = 1.0f - t;
		pts[n++] = Map(pos, size, u * u * 32 + 2 * u * t * 15 + t * t * 15, u * u * 55 + 2 * u * t * 47 + t * t * 30);
	}
	dl->AddConvexPolyFilled(pts, n, shield);

	// Sword, point down: pommel, grip, guard and blade.
	dl->AddCircleFilled(Map(pos, size, 32, 15.5f), 2.8f * k, bg);
	dl->AddLine(Map(pos, size, 32, 16), Map(pos, size, 32, 22), bg, 3.6f * k);
	dl->AddLine(Map(pos, size, 23.5f, 23), Map(pos, size, 40.5f, 23), bg, 4.0f * k);
	dl->AddRectFilled(Map(pos, size, 29.25f, 23), Map(pos, size, 34.75f, 42), bg);
	const ImVec2 tip[3] = { Map(pos, size, 29.25f, 42), Map(pos, size, 34.75f, 42), Map(pos, size, 32, 47.5f) };
	dl->AddConvexPolyFilled(tip, 3, bg);
}

// ---- New project ------------------------------------------------------------------------------

void LauncherView::ResetNewProjectForm()
{
	g_name[0] = '\0';
	snprintf(g_location, sizeof(g_location), "%s", Projects::GetDefaultFolder().c_str());
	g_error.clear();
	g_focusName = true;
}

String LauncherView::NewProjectForm(bool& cancelled)
{
	cancelled = false;
	String created;

	const float labelWidth = ImGui::CalcTextSize("Location").x + ImGui::GetStyle().ItemSpacing.x * 2;
	const float browseWidth = ImGui::GetFrameHeight() + ImGui::CalcTextSize(ICON_FA_FOLDER_OPEN).x;

	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Name");
	ImGui::SameLine(labelWidth);
	ImGui::SetNextItemWidth(-1);
	if (g_focusName)
	{
		ImGui::SetKeyboardFocusHere();
		g_focusName = false;
	}
	const bool enter = ImGui::InputTextWithHint("##name", "My Game", g_name, sizeof(g_name), ImGuiInputTextFlags_EnterReturnsTrue);

	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Location");
	ImGui::SameLine(labelWidth);
	ImGui::SetNextItemWidth(-browseWidth - ImGui::GetStyle().ItemSpacing.x);
	ImGui::InputText("##location", g_location, sizeof(g_location));
	ImGui::SameLine();
	if (ImGui::Button(ICON_FA_FOLDER_OPEN "##browse", ImVec2(browseWidth, 0)))
	{
		const String folder = Projects::BrowseForFolder(g_location);
		if (!folder.empty())
			snprintf(g_location, sizeof(g_location), "%s", folder.c_str());
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Browse");

	const String name = g_name;
	ImGui::Dummy(ImVec2(0, 2));
	if (!name.empty())
		ImGui::TextDisabled("%s/%s/%s.project", g_location, name.c_str(), name.c_str());
	else
		ImGui::TextDisabled("A folder with the project file, assets/ and settings/.");
	if (!g_error.empty())
		ImGui::TextColored(ERROR_COLOR, "%s", g_error.c_str());

	ImGui::Dummy(ImVec2(0, 4));
	const float buttonWidth = 96.0f;
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - buttonWidth * 2 - ImGui::GetStyle().ItemSpacing.x);
	if (ImGui::Button("Cancel", ImVec2(buttonWidth, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
		cancelled = true;
	ImGui::SameLine();
	ImGui::BeginDisabled(name.empty());
	if (ImGui::Button("Create", ImVec2(buttonWidth, 0)) || (enter && !name.empty()))
	{
		g_error.clear();
		created = Projects::Create(g_location, name, g_error);
	}
	ImGui::EndDisabled();
	return created;
}

// ---- Start screen -----------------------------------------------------------------------------

static bool BigButton(const char* icon, const char* label, const char* hint, float width)
{
	ImGui::PushID(label);
	const ImVec2 pos = ImGui::GetCursorScreenPos();
	const float height = ImGui::GetTextLineHeight() * 2 + ImGui::GetStyle().FramePadding.y * 4;
	const bool pressed = ImGui::Button("##button", ImVec2(width, height));
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float pad = ImGui::GetStyle().FramePadding.y * 2;
	dl->AddText(ImVec2(pos.x + pad + 2, pos.y + pad + ImGui::GetTextLineHeight() * 0.5f), ImGui::GetColorU32(ACCENT), icon);
	ImFont* bold = Toolbar::GetBoldFont();
	dl->AddText(bold, bold->LegacySize, ImVec2(pos.x + pad + 28, pos.y + pad), ImGui::GetColorU32(ImGuiCol_Text), label);
	dl->AddText(ImVec2(pos.x + pad + 28, pos.y + pad + ImGui::GetTextLineHeight()), ImGui::GetColorU32(ImGuiCol_TextDisabled), hint);
	ImGui::PopID();
	return pressed;
}

String LauncherView::Present()
{
	String open;

	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->WorkPos);
	ImGui::SetNextWindowSize(viewport->WorkSize);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(32, 28));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::Begin("##Start", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
		| ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
	ImGui::PopStyleVar(2);

	// Header: logo, name and version
	const float logo = 56.0f;
	const ImVec2 top = ImGui::GetCursorScreenPos();
	DrawLogo(ImGui::GetWindowDrawList(), top, logo);
	ImFont* bold = Toolbar::GetBoldFont();
	ImGui::GetWindowDrawList()->AddText(bold, bold->LegacySize * 1.8f, ImVec2(top.x + logo + 14, top.y + 6),
		ImGui::GetColorU32(ImGuiCol_Text), "Gauntlet");
	ImGui::GetWindowDrawList()->AddText(ImVec2(top.x + logo + 16, top.y + 6 + bold->LegacySize * 1.8f + 2),
		ImGui::GetColorU32(ImGuiCol_TextDisabled), "Editor v" GAUNTLET_VERSION_STR);
	ImGui::Dummy(ImVec2(logo, logo));
	ImGui::Dummy(ImVec2(0, 18));

	const float leftWidth = 260.0f;
	const float spacing = 28.0f;

	// Left column: actions
	ImGui::BeginGroup();
	if (BigButton(ICON_FA_PLUS, "New project", "Start from an empty project", leftWidth))
	{
		g_creating = true;
		ResetNewProjectForm();
	}
	ImGui::Dummy(ImVec2(0, 4));
	if (BigButton(ICON_FA_FOLDER_OPEN, "Open project...", "Find a .project file", leftWidth))
	{
		const String path = Projects::BrowseForProject();
		if (!path.empty())
			open = path;
	}
	ImGui::EndGroup();

	ImGui::SameLine(0, spacing);

	// Right column: recent projects, or the New project form
	ImGui::BeginChild("##right", ImVec2(0, 0), ImGuiChildFlags_None);
	if (g_creating)
	{
		ImGui::PushFont(bold, 0.0f);
		ImGui::TextUnformatted("New project");
		ImGui::PopFont();
		ImGui::Separator();
		ImGui::Dummy(ImVec2(0, 4));
		bool cancelled = false;
		const String created = NewProjectForm(cancelled);
		if (cancelled)
			g_creating = false;
		if (!created.empty())
		{
			g_creating = false;
			open = created;
		}
	}
	else
	{
		ImGui::PushFont(bold, 0.0f);
		ImGui::TextUnformatted("Recent projects");
		ImGui::PopFont();
		ImGui::Separator();
		ImGui::Dummy(ImVec2(0, 2));

		const auto& recent = Projects::GetRecent();
		if (recent.empty())
			ImGui::TextDisabled("Projects you open show up here.");

		String remove;
		const float rowHeight = ImGui::GetTextLineHeight() * 2 + 10;
		for (const auto& path : recent)
		{
			std::error_code ec;
			const bool exists = fs::exists(fs::u8path(path), ec);
			const String name = Projects::GetName(path);

			ImGui::PushID(path.c_str());
			const ImVec2 pos = ImGui::GetCursorScreenPos();
			const float width = ImGui::GetContentRegionAvail().x;
			if (ImGui::Selectable("##row", false, ImGuiSelectableFlags_AllowOverlap, ImVec2(width, rowHeight)) && exists)
				open = path;
			const bool hovered = ImGui::IsItemHovered();
			const bool rowHovered = ImGui::IsWindowHovered()
				&& ImGui::IsMouseHoveringRect(pos, ImVec2(pos.x + width, pos.y + rowHeight));
			if (hovered && !exists)
				ImGui::SetTooltip("Not found. It was moved or deleted.");
			else if (hovered)
				ImGui::SetTooltip("%s", path.c_str());

			ImDrawList* dl = ImGui::GetWindowDrawList();
			DrawLogo(dl, ImVec2(pos.x + 4, pos.y + 5), rowHeight - 10);
			const float textX = pos.x + rowHeight + 6;
			dl->AddText(bold, bold->LegacySize, ImVec2(textX, pos.y + 5),
				ImGui::GetColorU32(exists ? ImGuiCol_Text : ImGuiCol_TextDisabled), name.c_str());
			const String folder = fs::u8path(path).parent_path().generic_u8string();
			dl->AddText(ImVec2(textX, pos.y + 5 + ImGui::GetTextLineHeight()), ImGui::GetColorU32(ImGuiCol_TextDisabled),
				exists ? folder.c_str() : "Missing");

			// Remove from the list
			if (rowHovered || !exists)
			{
				ImGui::SetCursorScreenPos(ImVec2(pos.x + width - ImGui::GetFrameHeight() - 6, pos.y + (rowHeight - ImGui::GetFrameHeight()) / 2));
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
				if (ImGui::Button(ICON_FA_TIMES, ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight())))
					remove = path;
				ImGui::PopStyleColor();
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
					ImGui::SetTooltip("Remove from the list");
				// Back to the row's bottom edge; the empty Dummy adds the item spacing, as the
				// Selectable would, and keeps ImGui from flagging a cursor move past the content.
				ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + rowHeight));
				ImGui::Dummy(ImVec2(0, 0));
			}
			ImGui::PopID();
		}
		if (!remove.empty())
		{
			Projects::RemoveRecent(remove);
			Projects::Save();
		}
	}
	ImGui::EndChild();

	ImGui::End();
	return open;
}
