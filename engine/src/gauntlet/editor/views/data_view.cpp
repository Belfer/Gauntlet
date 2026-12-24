#include "gauntlet/editor/core/asset_picker.hpp"
#include "gauntlet/editor/views/data_view.hpp"
#include "gauntlet/editor/core/command.hpp"
#include "gauntlet/editor/core/packager.hpp"

#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/pack.hpp>
#include <gauntlet/engine/core/secrets.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <IconsFontAwesome5.h>
#include <algorithm>
#include <cstdio>
#include <variant>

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

// The asset type of settings that name an asset, or nullptr.
static const char* AssetSettingType(const String& key)
{
	if (key == "Input Map") return "inputmap";
	return nullptr;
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
struct SettingEdit : public ICommand
{
	SettingEdit(DataTarget target, const String& key, DataValue before, DataValue after, const String& verb = "setting ")
		: target(target), key(key), before(std::move(before)), after(std::move(after)), label(verb + key)
	{}

	void Do() override { Apply(after); }
	void Undo() override { Apply(before); }
	const String& GetLabel() const override { return label; }
	bool ChangesScene() const override { return false; }

	void Apply(const DataValue& value)
	{
		Data::SetValue(target, key, value);
		g_edited[target] = true;
	}

	DataTarget target;
	String key;
	DataValue before;
	DataValue after;
	String label;
};

// Unused settings taken out of their file; undo puts them back.
struct SettingsRemove : public ICommand
{
	SettingsRemove(DataTarget target, List<std::pair<String, DataValue>> removed)
		: target(target), removed(std::move(removed))
	{
		label = this->removed.size() == 1 ? "remove setting " + this->removed.front().first : "remove unused settings";
	}

	void Do() override
	{
		for (const auto& [key, value] : removed)
			Data::Remove(target, GetDataType(value), key);
		g_edited[target] = true;
	}
	void Undo() override
	{
		for (const auto& [key, value] : removed)
			Data::SetValue(target, key, value);
		g_edited[target] = true;
	}
	const String& GetLabel() const override { return label; }
	bool ChangesScene() const override { return false; }

	DataTarget target;
	List<std::pair<String, DataValue>> removed;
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

static String Describe(const DataValue& value)
{
	return std::visit([](const auto& v) -> String
	{
		using T = std::decay_t<decltype(v)>;
		if constexpr (std::is_same_v<T, String>) return v.empty() ? String("(empty)") : "\"" + v + "\"";
		else if constexpr (std::is_same_v<T, bool>) return v ? "on" : "off";
		else if constexpr (std::is_same_v<T, float> || std::is_same_v<T, double>) { char buf[32]; snprintf(buf, sizeof(buf), "%g", (double)v); return buf; }
		else return std::to_string(v);
	}, value);
}

// What a row asks for, done after the table is drawn.
struct RowAction
{
	enum Kind { NONE, RESET, REMOVE, REMOVE_ALL } kind = NONE;
	String key;
	DataType type = DataType::NONE;
};

template <typename T>
static bool EditRow(DataTarget target, HashMap<String, T>& storage, const String& key, const SettingInfo* pInfo, bool unused, RowAction& action)
{
	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	ImGui::AlignTextToFramePadding();
	if (unused)
		ImGui::TextDisabled("%s", key.c_str());
	else
		ImGui::TextUnformatted(key.c_str());
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
	{
		ImGui::BeginTooltip();
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
		if (pInfo)
		{
			ImGui::TextUnformatted(pInfo->description.c_str());
			ImGui::TextDisabled("Default: %s", Describe(pInfo->defaultValue).c_str());
		}
		else
		{
			ImGui::TextUnformatted("Nothing in the engine, the editor or the game's scripts declares this setting, so this version doesn't use it. It stays in the file until you remove it.");
		}
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}

	ImGui::TableNextColumn();
	ImGui::SetNextItemWidth(-FLT_MIN);
	const String id = "##" + key;

	T& value = storage[key];
	const T old = value;
	bool changed = false;
	// Settings that name an asset get the asset picker.
	const char* assetType = nullptr;
	if constexpr (std::is_same_v<T, String>)
		assetType = AssetSettingType(key);
	if constexpr (std::is_same_v<T, String>)
	{
		if (assetType)
		{
			AssetPicker::FieldOptions options;
			options.allowNone = true;
			if (const char* path = AssetPicker::Field(id.c_str(), value, assetType, options))
			{
				value = path;
				changed = true;
			}
		}
	}
	if (!assetType)
		changed = Widget::Edit(id.c_str(), value);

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
			CommandHistory::Add(new SettingEdit(target, key, DataValue(pending.before), DataValue(value)));
	}

	ImGui::TableNextColumn();
	if (unused)
	{
		if (ImGui::SmallButton((ICON_FA_TRASH_ALT + id).c_str()))
			action = { RowAction::REMOVE, key, Data::GetType<T>() };
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Remove it from the file");
	}
	else if (pInfo && !(DataValue(value) == pInfo->defaultValue))
	{
		if (ImGui::SmallButton((ICON_FA_UNDO + id).c_str()))
			action = { RowAction::RESET, key, Data::GetType<T>() };
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Reset to the default: %s", Describe(pInfo->defaultValue).c_str());
	}
	return changed;
}

static bool DrawRow(DataTarget target, const String& key, DataType type, bool unused, RowAction& action)
{
	auto& db = Data::GetDatabase(target);
	const SettingInfo* pInfo = Data::FindSetting(target, type, key);
	switch (type)
	{
	case DataType::BOOL: return EditRow(target, db.GetStorage<bool>(), key, pInfo, unused, action);
	case DataType::INT: return EditRow(target, db.GetStorage<int>(), key, pInfo, unused, action);
	case DataType::UINT: return EditRow(target, db.GetStorage<unsigned>(), key, pInfo, unused, action);
	case DataType::FLOAT: return EditRow(target, db.GetStorage<float>(), key, pInfo, unused, action);
	case DataType::DOUBLE: return EditRow(target, db.GetStorage<double>(), key, pInfo, unused, action);
	default: return EditRow(target, db.GetStorage<String>(), key, pInfo, unused, action);
	}
}

// Every setting of a target in one A-Z list, whatever its type; the ones nothing declares last.
static bool InspectDatabase(DataTarget target, const ImGuiTextFilter& filter)
{
	auto& db = Data::GetDatabase(target);

	List<std::pair<String, DataType>> used;
	List<std::pair<String, DataType>> unused;
	const auto collect = [&](const auto& storage, DataType type)
	{
		for (const auto& entry : storage)
		{
			if (!filter.PassFilter(entry.first.c_str()))
				continue;
			const bool isUnused = Data::TracksUsage(target) && !Data::FindSetting(target, type, entry.first);
			(isUnused ? unused : used).emplace_back(entry.first, type);
		}
	};
	collect(db.GetStorage<bool>(), DataType::BOOL);
	collect(db.GetStorage<int>(), DataType::INT);
	collect(db.GetStorage<unsigned>(), DataType::UINT);
	collect(db.GetStorage<float>(), DataType::FLOAT);
	collect(db.GetStorage<double>(), DataType::DOUBLE);
	collect(db.GetStorage<String>(), DataType::STRING);
	std::sort(used.begin(), used.end());
	std::sort(unused.begin(), unused.end());

	bool changed = false;
	RowAction action;
	for (const auto& [key, type] : used)
		changed |= DrawRow(target, key, type, false, action);

	if (!unused.empty())
	{
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("Unused (%d)", (int)unused.size());
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Settings saved in this file that nothing declares anymore.");
		ImGui::TableNextColumn();
		ImGui::TableNextColumn();
		if (ImGui::SmallButton(ICON_FA_TRASH_ALT "##all"))
			action = { RowAction::REMOVE_ALL, "", DataType::NONE };
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Remove every unused setting%s", filter.IsActive() ? " the filter shows" : "");

		for (const auto& [key, type] : unused)
			changed |= DrawRow(target, key, type, true, action);
	}

	// Rows are drawn: now change the storage they were drawn from.
	if (action.kind == RowAction::RESET)
	{
		const SettingInfo* pInfo = Data::FindSetting(target, action.type, action.key);
		DataValue before;
		if (pInfo && Data::GetValue(target, action.type, action.key, before))
		{
			auto* pCmd = new SettingEdit(target, action.key, before, pInfo->defaultValue, "reset ");
			pCmd->Do();
			CommandHistory::Add(pCmd);
		}
	}
	else if (action.kind == RowAction::REMOVE || action.kind == RowAction::REMOVE_ALL)
	{
		List<std::pair<String, DataValue>> removed;
		for (const auto& [key, type] : unused)
		{
			if (action.kind == RowAction::REMOVE && (key != action.key || type != action.type))
				continue;
			DataValue value;
			if (Data::GetValue(target, type, key, value))
				removed.emplace_back(key, value);
		}
		if (!removed.empty())
		{
			auto* pCmd = new SettingsRemove(target, std::move(removed));
			pCmd->Do();
			CommandHistory::Add(pCmd);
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
		else if (ImGui::BeginTable("##settings", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable))
		{
			ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.45f);
			ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);
			ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());

			const bool changed = InspectDatabase(target, filter);
			edited |= changed;

			ImGui::EndTable();
		}
		ImGui::Spacing();
	}
	ImGui::PopID();
}


// The project's secrets: the names it declares (the "Secrets" setting) and the pack key, each with
// where its value comes from. Values are written to this user's store and never shown.
static void InspectSecrets(const ImGuiTextFilter& filter)
{
	if (!filter.PassFilter("Secrets"))
		return;
	if (!ImGui::CollapsingHeader(ICON_FA_KEY "  Secrets"))
		return;

	ImGui::PushTextWrapPos(0.0f);
	ImGui::TextDisabled("Values the game needs that must not be in the repository, such as online service credentials, and the key its pack is encrypted with. "
		"They're kept for you alone, outside the project%s, or come from environment variables on build servers. Packaging puts the declared ones in the encrypted pack, where no script can read them.",
#if defined(GAUNTLET_PLATFORM_PC)
		" and encrypted with your Windows account"
#else
		""
#endif
	);
	ImGui::PopTextWrapPos();

	String& declared = Data::GetString("Secrets", "", DataTarget::GAME);
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::InputTextWithHint("##secretnames", "Names the game needs, separated by ';' (EOS.ClientId; EOS.ClientSecret)", &declared, ImGuiInputTextFlags_EnterReturnsTrue))
		Data::Save(DataTarget::GAME);
	if (ImGui::IsItemDeactivatedAfterEdit())
		Data::Save(DataTarget::GAME);
	Tooltip("The \"Secrets\" project setting: names only, saved in the .project file.");

	List<String> names = Secrets::ParseNames(declared);
	names.insert(names.begin(), Secrets::PACK_KEY);

	static HashMap<String, String> s_editing;	// typed values not yet saved
	if (ImGui::BeginTable("##secrets", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
	{
		ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.35f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.65f);
		ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthFixed);
		for (const auto& name : names)
		{
			ImGui::PushID(name.c_str());
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(name.c_str());
			if (name == Secrets::PACK_KEY)
				Tooltip("The key the game's pack is encrypted with: 64 hex digits. Made the first time you package with Encrypt on. It goes in the packaged player, not in the pack. Keep it: a patch for a released game needs the same key.");
			else
				Tooltip(("Environment variable: " + Secrets::EnvironmentName(name)).c_str());

			ImGui::TableNextColumn();
			const String source = Secrets::Source(name);
			String& typed = s_editing[name];
			ImGui::SetNextItemWidth(-FLT_MIN);
			const String hint = source.empty() ? String("not set") : "set (" + source + ")";
			const bool fromEnvironment = source == "environment";
			ImGui::BeginDisabled(fromEnvironment);
			const bool entered = ImGui::InputTextWithHint("##value", hint.c_str(), &typed, ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
			ImGui::EndDisabled();
			if (fromEnvironment)
				Tooltip(("Comes from " + Secrets::EnvironmentName(name) + ", which wins over a stored value.").c_str());
			else
				Tooltip("Type a new value and press Enter. Stored values are never shown.");
			if ((entered || ImGui::IsItemDeactivatedAfterEdit()) && !typed.empty())
			{
				if (name == Secrets::PACK_KEY && !Pack::Key::FromHex(typed).valid)
					GAUNTLET_LOGE("A pack key is 64 hex digits");
				else if (Packager::EnsureProjectId() && Secrets::Set(name, typed))
					GAUNTLET_LOGI("Secret {} saved for this user", name);
				else
					GAUNTLET_LOGE("Could not save secret {} in {}", name, Secrets::StorePath());
				std::fill(typed.begin(), typed.end(), '\0');
				typed.clear();
			}

			ImGui::TableNextColumn();
			if (name == Secrets::PACK_KEY && source.empty())
			{
				if (ImGui::SmallButton("Generate") && Packager::EnsureProjectId())
					Secrets::Set(name, Pack::Key::Generate().ToHex());
				Tooltip("Make a new random key.");
				ImGui::SameLine();
			}
			ImGui::BeginDisabled(source != "this user");
			if (ImGui::SmallButton(ICON_FA_TRASH))
				Secrets::Remove(name);
			ImGui::EndDisabled();
			Tooltip("Forget this user's value.");
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	const String store = Secrets::StorePath();
	ImGui::TextDisabled("%s", store.empty() ? "No store yet: it's made with the first value." : ("Stored in " + store).c_str());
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
	InspectSecrets(filter);
	InspectTarget(ICON_FA_GAMEPAD "  Project", "Shipped with the game: title, window size, main scene, package options. Only the editor writes this file.", DataTarget::GAME, filter);
	InspectTarget(ICON_FA_DESKTOP "  User", "This user's window and device settings. A packaged game keeps them in %APPDATA%/<Title>; the editor keeps its own in editor/user.", DataTarget::SYSTEM, filter);
	InspectTarget(ICON_FA_USER "  Player save", "Progress the game saves through scripts.", DataTarget::PLAYER, filter);
	InspectTarget(ICON_FA_BUG "  Debug", "Debug toggles.", DataTarget::DEBUG, filter);
	InspectTarget(ICON_FA_CODE "  Editor", "Panel visibility, scene camera and open scripts. Per user, not in git.", DataTarget::EDITOR, filter);
	ImGui::EndChild();

	ImGui::End();
}
