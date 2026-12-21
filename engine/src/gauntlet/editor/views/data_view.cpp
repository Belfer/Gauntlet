#include "gauntlet/editor/views/data_view.hpp"
#include "gauntlet/editor/core/command.hpp"

#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <IconsFontAwesome5.h>
#include <algorithm>

#if defined(GAUNTLET_PLATFORM_PC)
#include <windows.h>
#include <shellapi.h>
#undef CreateDirectory
#endif

HashMap<DataTarget, bool> g_edited;

static inline float saturate(float f) { return (f < 0.0f) ? 0.0f : (f > 1.0f) ? 1.0f : f; }
static inline uint32_t f32_to_uint8(float val) { return (uint32_t)(saturate(val) * 255.0f + 0.5f); }

static uint32_t EncodeColor(ImVec4 color)
{
	ImU32 out;
	out = (f32_to_uint8(color.x)) << 24;
	out |= (f32_to_uint8(color.y)) << 16;
	out |= (f32_to_uint8(color.z)) << 8;
	out |= (f32_to_uint8(color.w)) << 0;
	return out;
}

static ImVec4 DecodeColor(uint32_t color)
{
	float s = 1.0f / 255.0f;
	return ImVec4(
		((color >> 24) & 0xFF) * s,
		((color >> 16) & 0xFF) * s,
		((color >> 8) & 0xFF) * s,
		((color >> 0) & 0xFF) * s);
}

namespace Widget
{
	bool Edit(const char* label, bool& val)
	{
		bool edited = ImGui::Checkbox(label, &val);
		return edited;
	}

	bool Edit(const char* label, int& val)
	{
		bool edited = ImGui::DragInt(label, &val);
		return edited;
		return false;
	}

	bool Edit(const char* label, unsigned& val)
	{
		ImVec4 vec = DecodeColor(val);
		bool edited = ImGui::ColorEdit4(label, &vec.x);
		val = EncodeColor(vec);
		return edited;
	}

	bool Edit(const char* label, float& val)
	{
		bool edited = ImGui::DragFloat(label, &val, 0.01f);
		return edited;
	}

	bool Edit(const char* label, double& val)
	{
		float flt = (float)val;
		bool edited = ImGui::DragFloat(label, &flt, 0.01f);
		val = flt;
		return edited;
	}

	struct InputTextCallback_UserData
	{
		String* Str;
		ImGuiInputTextCallback  ChainCallback;
		void* ChainCallbackUserData;
	};

	bool Edit(const char* label, String& val)
	{
		ImGui::PushItemWidth(0);
		bool changed = ImGui::InputText(label, &val);
		ImGui::PopItemWidth();
		return changed;
	}
}

static void Tooltip(const char* tooltip)
{
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && GImGui->HoveredIdTimer > 0.4f)
		ImGui::SetTooltip("%s", tooltip);
}

static void OpenFolder(const String& folder)
{
#if defined(GAUNTLET_PLATFORM_PC)
	ShellExecuteA(NULL, "open", folder.c_str(), NULL, NULL, SW_SHOWDEFAULT);
#elif defined(GAUNTLET_PLATFORM_LINUX)
	const String cmd = "xdg-open \"" + folder + "\" &";
	(void)system(cmd.c_str());
#endif
}

// A setting changed in this panel, so it can be undone. Settings aren't part of the scene.
template <typename T>
struct SettingEdit : public ICommand
{
	SettingEdit(DataTarget target, const String& key, T before, T after)
		: target(target), key(key), before(std::move(before)), after(std::move(after)), label("setting " + key)
	{}

	void Do() override { Apply(after); }
	void Undo() override { Apply(before); }
	const String& GetLabel() const override { return label; }
	bool ChangesScene() const override { return false; }

	void Apply(const T& value)
	{
		Data::Set<T>(key, value, target);
		g_edited[target] = true;
	}

	DataTarget target;
	String key;
	T before;
	T after;
	String label;
};

// The setting being edited: its value from before the edit started. A drag or typing changes it
// over many frames; it becomes one undo step when the widget lets go.
template <typename T>
struct PendingEdit
{
	bool open = false;
	DataTarget target = DataTarget::NONE;
	String key;
	T before{};
};

template <typename T>
static PendingEdit<T>& Pending()
{
	static PendingEdit<T> pending;
	return pending;
}

template <typename T>
static bool EditRow(DataTarget target, HashMap<String, T>& storage, const String& key)
{
	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(key.c_str());
	ImGui::TableNextColumn();
	ImGui::SetNextItemWidth(-FLT_MIN);
	const String id = "##" + key;

	T& value = storage[key];
	const T old = value;
	const bool changed = Widget::Edit(id.c_str(), value);

	auto& pending = Pending<T>();
	const bool mine = pending.open && pending.target == target && pending.key == key;
	if (changed && !mine)
	{
		pending.open = true;
		pending.target = target;
		pending.key = key;
		pending.before = old;
	}
	if (pending.open && pending.target == target && pending.key == key && !ImGui::IsItemActive())
	{
		pending.open = false;
		if (!(value == pending.before))
			CommandHistory::Add(new SettingEdit<T>(target, key, pending.before, value));
	}
	return changed;
}

// Every setting of a target in one A-Z list, whatever its type.
static bool InspectDatabase(DataTarget target, const ImGuiTextFilter& filter)
{
	auto& db = Data::GetDatabase(target);

	List<std::pair<String, int>> rows;
	const auto collect = [&](const auto& storage, int type)
	{
		for (const auto& entry : storage)
			if (filter.PassFilter(entry.first.c_str()))
				rows.emplace_back(entry.first, type);
	};
	collect(db.GetStorage<bool>(), 0);
	collect(db.GetStorage<int>(), 1);
	collect(db.GetStorage<unsigned>(), 2);
	collect(db.GetStorage<float>(), 3);
	collect(db.GetStorage<double>(), 4);
	collect(db.GetStorage<String>(), 5);
	std::sort(rows.begin(), rows.end());

	bool changed = false;
	for (const auto& [key, type] : rows)
	{
		switch (type)
		{
		case 0: changed |= EditRow(target, db.GetStorage<bool>(), key); break;
		case 1: changed |= EditRow(target, db.GetStorage<int>(), key); break;
		case 2: changed |= EditRow(target, db.GetStorage<unsigned>(), key); break;
		case 3: changed |= EditRow(target, db.GetStorage<float>(), key); break;
		case 4: changed |= EditRow(target, db.GetStorage<double>(), key); break;
		default: changed |= EditRow(target, db.GetStorage<String>(), key); break;
		}
	}
	return changed;
}

static size_t CountEntries(DataTarget target)
{
	auto& db = Data::GetDatabase(target);
	return db.GetStorage<bool>().size() + db.GetStorage<int>().size() + db.GetStorage<unsigned>().size()
		+ db.GetStorage<float>().size() + db.GetStorage<double>().size() + db.GetStorage<String>().size();
}

static void InspectTarget(const char* title, const char* about, DataTarget target, const ImGuiTextFilter& filter)
{
	bool& edited = g_edited[target];
	const String header = String(title) + (edited ? "  *" : "") + "###" + title;

	ImGui::PushID(title);
	const bool open = ImGui::CollapsingHeader(header.c_str(), target == DataTarget::GAME ? ImGuiTreeNodeFlags_DefaultOpen : 0);
	if (open)
	{
		const String path = File::GetPath(Data::GetFilepath(target));

		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
		ImGui::TextWrapped("%s", about);
		ImGui::PopStyleColor();

		ImGui::BeginDisabled(!edited);
		if (ImGui::Button(ICON_FA_SAVE "  Save"))
		{
			Data::Save(target);
			edited = false;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_FOLDER_OPEN))
		{
			const auto slash = path.find_last_of("/\\");
			OpenFolder(slash == String::npos ? path : path.substr(0, slash));
		}
		Tooltip("Show the file in its folder");
		ImGui::SameLine();
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
		ImGui::TextUnformatted(path.c_str());
		ImGui::PopStyleColor();

		if (CountEntries(target) == 0)
		{
			ImGui::TextDisabled("No settings yet.");
		}
		else if (ImGui::BeginTable("##settings", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable))
		{
			ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.45f);
			ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);

			const bool changed = InspectDatabase(target, filter);
			edited |= changed;

			ImGui::EndTable();
		}
		ImGui::Spacing();
	}
	ImGui::PopID();
}

void DataView::Present(bool& show)
{
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + 90), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.0f));

	// Come to the front when opened, instead of under the panels drawn after it.
	static int s_lastFrame = -10;
	if (ImGui::GetFrameCount() > s_lastFrame + 1)
		ImGui::SetNextWindowFocus();
	s_lastFrame = ImGui::GetFrameCount();
	ImGui::SetNextWindowSize(ImVec2(590, 640), ImGuiCond_FirstUseEver);
	ImGui::Begin(ICON_FA_SLIDERS_H "  Settings###SettingsPanel", &show, ImGuiWindowFlags_NoCollapse);

	static ImGuiTextFilter filter;
	ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
	if (ImGui::InputTextWithHint("##filter", ICON_FA_SEARCH "  Filter settings", filter.InputBuf, IM_ARRAYSIZE(filter.InputBuf)))
		filter.Build();
	ImGui::SameLine();
	if (ImGui::Button(ICON_FA_TIMES))
	{
		filter.Clear();
	}
	Tooltip("Clear the filter");

	ImGui::BeginChild("##targets");
	InspectTarget(ICON_FA_GAMEPAD "  Project", "Shipped with the game: title, window size, main scene, package options. Only the editor writes this file.", DataTarget::GAME, filter);
	InspectTarget(ICON_FA_DESKTOP "  User", "This user's window and device settings. A packaged game keeps them in %APPDATA%/<Title>; the editor keeps its own in editor/user.", DataTarget::SYSTEM, filter);
	InspectTarget(ICON_FA_USER "  Player save", "Progress the game saves through scripts.", DataTarget::PLAYER, filter);
	InspectTarget(ICON_FA_BUG "  Debug", "Debug toggles.", DataTarget::DEBUG, filter);
	InspectTarget(ICON_FA_CODE "  Editor", "Panel visibility, scene camera and open scripts. Per user, not in git.", DataTarget::EDITOR, filter);
	ImGui::EndChild();

	ImGui::End();
}
