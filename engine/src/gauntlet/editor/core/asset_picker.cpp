#include "gauntlet/editor/core/asset_picker.hpp"
#include "gauntlet/editor/views/assets_view.hpp"

#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/containers/list.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <IconsFontAwesome5.h>

#include <algorithm>
#include <cctype>

struct PickerEntry
{
	String path;
	String name;   // file name without its extension
	String folder; // folders under [assets]
};

static String g_ext;
static List<PickerEntry> g_entries;
static char g_search[128] = {};
static int g_cursor = 0;
static bool g_focusSearch = false;
static bool g_scrollToCursor = false;

static String Lower(String s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	return s;
}

// Every word of the search has to appear in the name or the folder.
static bool Matches(const PickerEntry& entry, const String& search)
{
	const String haystack = Lower(entry.folder + "/" + entry.name);
	size_t start = 0;
	while (start < search.size())
	{
		size_t end = search.find(' ', start);
		if (end == String::npos)
			end = search.size();
		if (end > start && haystack.find(search.substr(start, end - start)) == String::npos)
			return false;
		start = end + 1;
	}
	return true;
}

void AssetPicker::Open(const char* id, const char* ext)
{
	g_ext = ext;
	g_entries.clear();
	File::FindEach("[assets]", String(".") + ext, [](const String& path, const String& name)
		{
			PickerEntry entry;
			entry.path = path;
			entry.name = name;
			String folder = path;
			const size_t slash = folder.find_last_of("/\\");
			folder = slash == String::npos ? String() : folder.substr(0, slash);
			const String root = "[assets]";
			if (folder.compare(0, root.size(), root) == 0)
				folder = folder.substr(std::min(folder.size(), root.size() + 1));
			entry.folder = folder;
			g_entries.push_back(entry);
		});
	std::sort(g_entries.begin(), g_entries.end(), [](const PickerEntry& a, const PickerEntry& b)
		{
			const String la = Lower(a.name), lb = Lower(b.name);
			return la != lb ? la < lb : a.folder < b.folder;
		});

	g_search[0] = '\0';
	g_cursor = 0;
	g_focusSearch = true;
	g_scrollToCursor = true;
	ImGui::OpenPopup(id);
}

const char* AssetPicker::Draw(const char* id, const String& current, bool allowNone)
{
	const float em = ImGui::GetFontSize();
	ImGui::SetNextWindowSizeConstraints(ImVec2(em * 22, 0), ImVec2(em * 40, em * 26));
	if (!ImGui::BeginPopup(id))
		return nullptr;

	static String s_picked;
	const char* picked = nullptr;

	// The search box
	if (g_focusSearch)
	{
		ImGui::SetKeyboardFocusHere();
		g_focusSearch = false;
	}
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::InputTextWithHint("##search", ICON_FA_SEARCH "  Search", g_search, sizeof(g_search)))
	{
		g_cursor = 0;
		g_scrollToCursor = true;
	}

	const String search = Lower(g_search);
	List<const PickerEntry*> shown;
	for (const auto& entry : g_entries)
		if (Matches(entry, search))
			shown.push_back(&entry);

	const int noneRows = allowNone ? 1 : 0;
	const int rows = (int)shown.size() + noneRows;
	if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) { g_cursor = std::min(g_cursor + 1, rows - 1); g_scrollToCursor = true; }
	if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) { g_cursor = std::max(g_cursor - 1, 0); g_scrollToCursor = true; }
	const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);

	ImGui::TextDisabled("%d of %d .%s", (int)shown.size(), (int)g_entries.size(), g_ext.c_str());
	ImGui::Separator();

	const float listH = std::min(em * 20, (rows + 0.5f) * ImGui::GetTextLineHeightWithSpacing());
	ImGui::BeginChild("##list", ImVec2(0, std::max(listH, ImGui::GetTextLineHeightWithSpacing() * 2)), ImGuiChildFlags_None);

	const auto row = [&](int index, const char* label, const char* folder, const String& path)
	{
		const bool isCursor = index == g_cursor;
		ImGui::PushID(index);
		if (ImGui::Selectable("##row", isCursor || path == current, ImGuiSelectableFlags_None) || (isCursor && enter))
		{
			s_picked = path;
			picked = s_picked.c_str();
		}
		if (ImGui::IsItemHovered() && (ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f))
			g_cursor = index;
		if (isCursor && g_scrollToCursor)
		{
			ImGui::SetScrollHereY(0.5f);
			g_scrollToCursor = false;
		}
		ImGui::SameLine(0, 0);
		ImGui::TextUnformatted(label);
		if (folder && folder[0])
		{
			ImGui::SameLine();
			ImGui::TextDisabled("%s", folder);
		}
		ImGui::PopID();
	};

	if (allowNone)
		row(0, "None", nullptr, String());
	for (int i = 0; i < (int)shown.size(); ++i)
		row(i + noneRows, shown[i]->name.c_str(), shown[i]->folder.c_str(), shown[i]->path);

	if (shown.empty() && !allowNone)
		ImGui::TextDisabled("No .%s assets match.", g_ext.c_str());
	ImGui::EndChild();

	if (picked || ImGui::IsKeyPressed(ImGuiKey_Escape))
		ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
	return picked;
}

const char* AssetPicker::Icon(const char* type)
{
	const String t = type;
	if (t == "mesh") return ICON_FA_CUBE;
	if (t == "material") return ICON_FA_PALETTE;
	if (t == "shader") return ICON_FA_CODE;
	if (t == "texture") return ICON_FA_IMAGE;
	if (t == "skeleton") return ICON_FA_BONE;
	if (t == "animation") return ICON_FA_RUNNING;
	if (t == "gameobject") return ICON_FA_CUBES;
	if (t == "data") return ICON_FA_DATABASE;
	if (t == "scene") return ICON_FA_MAP;
	if (t == "inputmap") return ICON_FA_GAMEPAD;
	if (t == "ogg" || t == "audio") return ICON_FA_MUSIC;
	return ICON_FA_FILE;
}

static void SplitName(const String& path, String& name, String& ext)
{
	const size_t slash = path.find_last_of("/\\");
	name = slash == String::npos ? path : path.substr(slash + 1);
	ext.clear();
	const size_t dot = name.find_last_of('.');
	if (dot != String::npos && dot > 0)
	{
		ext = name.substr(dot);
		name = name.substr(0, dot);
	}
}

void AssetPicker::OpenField(const char* id, const char* type)
{
	ImGui::PushID(id);
	Open("##picker", type);
	ImGui::PopID();
}

float AssetPicker::FieldWidth(const String& path, const char* suffix)
{
	String name, ext;
	SplitName(path, name, ext);
	const ImGuiStyle& style = ImGui::GetStyle();
	return style.FramePadding.x * 2 + ImGui::GetFontSize() * 1.6f + ImGui::CalcTextSize((name + ext).c_str()).x +
		(suffix ? ImGui::CalcTextSize(suffix).x : 0.0f);
}

const char* AssetPicker::Field(const char* id, const String& path, const char* type, const FieldOptions& options)
{
	const ImGuiStyle& style = ImGui::GetStyle();
	const float h = ImGui::GetFrameHeight();
	const float w = options.width > 0.0f ? options.width
		: std::max(h * 3.0f, ImGui::GetContentRegionAvail().x - options.trailingButtons * (h + style.ItemSpacing.x));
	const ImVec2 min = ImGui::GetCursorScreenPos();
	const ImVec2 max = ImVec2(min.x + w, min.y + h);

	ImGui::InvisibleButton(id, ImVec2(w, h));
	const bool hovered = ImGui::IsItemHovered();
	const ImGuiPayload* dragged = ImGui::GetDragDropPayload();
	const bool fits = dragged && dragged->IsDataType(type);

	ImDrawList* draw = ImGui::GetWindowDrawList();
	draw->AddRectFilled(min, max, ImGui::GetColorU32(hovered || fits ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), style.FrameRounding);
	if (fits)
		draw->AddRect(min, max, ImGui::GetColorU32(ImGuiCol_DragDropTarget), style.FrameRounding, 0, 1.5f);

	// Icon, then the name without folders or extension; the extension follows, dimmed.
	const float pad = style.FramePadding.x;
	const float textY = min.y + style.FramePadding.y;
	const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
	draw->AddText(ImVec2(min.x + pad, textY), path.empty() ? dim : ImGui::GetColorU32(ImGuiCol_Text), Icon(type));
	const float nameX = min.x + pad + ImGui::GetFontSize() * 1.6f;

	if (path.empty() && !options.label)
	{
		draw->AddText(ImVec2(nameX, textY), dim, options.empty);
	}
	else
	{
		String name, ext;
		if (options.label)
			name = options.label;
		else
			SplitName(path, name, ext);
		const float suffixW = options.suffix ? ImGui::CalcTextSize(options.suffix).x : 0.0f;
		const float right = max.x - pad - suffixW;
		const float extW = ImGui::CalcTextSize(ext.c_str()).x;
		const float nameW = ImGui::CalcTextSize(name.c_str()).x;
		float end = nameX + nameW + extW;
		if (end <= right)
		{
			draw->AddText(ImVec2(nameX, textY), ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
			draw->AddText(ImVec2(nameX + nameW, textY), dim, ext.c_str());
		}
		else
		{
			ImGui::RenderTextEllipsis(draw, ImVec2(nameX, textY), ImVec2(right, max.y), right, name.c_str(), nullptr, nullptr);
			end = right;
		}
		if (options.suffix)
			draw->AddText(ImVec2(end, textY), ImGui::GetColorU32(ImVec4(0.950f, 0.620f, 0.220f, 1.00f)), options.suffix);
	}

	if (hovered && !dragged)
	{
		if (options.tooltip)
			ImGui::SetTooltip("%s\n%s", path.empty() ? options.empty : path.c_str(), options.tooltip);
		else
			ImGui::SetTooltip("%s\nClick to pick a .%s asset, double-click to show it in Assets, or drop one here", path.empty() ? options.empty : path.c_str(), type);
	}

	static String s_dropped;
	const char* result = nullptr;
	// A click opens the picker once it's clear it isn't the start of a double-click, which
	// shows the asset in the Assets panel instead.
	static ImGuiID s_pendingPick = 0;
	static f64 s_pendingTime = 0.0;
	const ImGuiID itemId = ImGui::GetItemID();
	ImGui::PushID(id);
	if (options.clicked)
	{
		if (ImGui::IsItemClicked())
			*options.clicked = true;
	}
	else if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !path.empty())
	{
		s_pendingPick = 0;
		AssetsView::Reveal(path);
	}
	else if (ImGui::IsItemClicked())
	{
		if (path.empty())
			Open("##picker", type);
		else
		{
			s_pendingPick = itemId;
			s_pendingTime = ImGui::GetTime();
		}
	}
	if (s_pendingPick == itemId && ImGui::GetTime() - s_pendingTime > ImGui::GetIO().MouseDoubleClickTime)
	{
		s_pendingPick = 0;
		Open("##picker", type);
	}
	if (ImGui::BeginDragDropTarget())
	{
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(type))
		{
			s_dropped = (const char*)payload->Data;
			result = s_dropped.c_str();
		}
		ImGui::EndDragDropTarget();
	}

	if (ImGui::IsPopupOpen("##picker"))
		ImGui::SetNextWindowPos(ImVec2(min.x, max.y + 2));
	if (const char* picked = Draw("##picker", path, options.allowNone))
	{
		s_dropped = picked;
		result = s_dropped.c_str();
	}
	ImGui::PopID();
	return result;
}
