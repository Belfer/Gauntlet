#include "gauntlet/editor/views/inputmap_inspector.hpp"

#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/input.hpp>
#include <gauntlet/engine/core/input_map.hpp>
#include <gauntlet/engine/core/macros.hpp>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <IconsFontAwesome5.h>

#include <algorithm>

static String s_path;
static List<InputAction> s_actions;
static bool s_readable = true;

static String s_newAction;
static String s_newActionError;

// Binding: which action is waiting for a press, and whether the keys and buttons held when it
// started have been let go (so the key that opened it isn't bound).
static int s_binding = -1;
static bool s_bindReady = false;
static String s_typed;
static String s_typedError;

static int s_renaming = -1;
static String s_renameText;

static void Load(const String& path)
{
	s_path = path;
	s_actions.clear();
	s_readable = InputMap::ParseJson(File::ReadTextFile(path), s_actions);
	s_binding = -1;
	s_renaming = -1;
	s_newActionError.clear();
}

static void Save()
{
	if (!File::WriteTextFile(s_path, InputMap::ToJson(s_actions)))
	{
		GAUNTLET_LOGE("Could not save {}", s_path);
		return;
	}
	// A running game (or the editor) using this map sees the change straight away.
	if (InputMap::GetPath() == s_path)
		InputMap::Load(s_path);
}

static bool HasAction(const String& name)
{
	return std::any_of(s_actions.begin(), s_actions.end(), [&name](const InputAction& a) { return a.name == name; });
}

static const char* EventIcon(const InputEvent& e)
{
	switch (e.type)
	{
	case InputEvent::Type::KEY: return ICON_FA_KEYBOARD;
	case InputEvent::Type::MOUSE_BUTTON: return ICON_FA_MOUSE;
	default: return ICON_FA_GAMEPAD;
	}
}

// Whatever key, pad button or stick is pressed on any device, as event text ("" if none).
// Mouse buttons are left out: they are clicked in the popup instead.
static String PressedEvent()
{
	const String key = InputMap::GetPressedEvent(InputDevice::KEYBOARD_MOUSE);
	if (!key.empty() && key.rfind("mouse:", 0) != 0)
		return key;
	for (int pad = 0; pad < Input::MAX_GAMEPADS; ++pad)
	{
		const String e = InputMap::GetPressedEvent(pad);
		if (!e.empty())
			return e;
	}
	return "";
}

static bool AddEvent(InputAction& action, const String& text)
{
	InputEvent e;
	if (!InputEvent::Parse(text, e))
		return false;
	if (std::find(action.events.begin(), action.events.end(), e) == action.events.end())
		action.events.push_back(e);
	return true;
}

// The popup that waits for a press. Returns true when the action changed.
static bool BindPopup()
{
	bool changed = false;
	if (!ImGui::BeginPopupModal("Add event##InputMapBind", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		if (s_binding >= 0)
		{
			s_binding = -1;
			Input::SetReadUnfocused(false);
		}
		return false;
	}

	bool close = false;
	if (s_binding < 0 || s_binding >= (int)s_actions.size())
		close = true;
	else
	{
		InputAction& action = s_actions[s_binding];
		Input::SetReadUnfocused(true);

		ImGui::Text("Press a key or a gamepad button, or push a stick or trigger,");
		ImGui::Text("to trigger \"%s\".", action.name.c_str());
		ImGui::Spacing();

		const String pressed = PressedEvent();
		if (!s_bindReady)
		{
			s_bindReady = pressed.empty();
			ImGui::TextDisabled("Let go of everything first...");
		}
		else if (!pressed.empty())
		{
			changed = AddEvent(action, pressed);
			close = true;
		}
		else
			ImGui::TextDisabled(ICON_FA_KEYBOARD "  " ICON_FA_GAMEPAD "  Waiting...");

		ImGui::Spacing();
		ImGui::Separator();
		ImGui::TextUnformatted("Mouse:");
		ImGui::SameLine();
		const char* mouse[] = { "LEFT", "RIGHT", "MIDDLE" };
		const char* mouseLabel[] = { "Left", "Right", "Middle" };
		for (int i = 0; i < 3; ++i)
		{
			if (i > 0)
				ImGui::SameLine();
			if (ImGui::Button(mouseLabel[i]))
			{
				changed = AddEvent(action, String("mouse:") + mouse[i]);
				close = true;
			}
		}

		ImGui::TextUnformatted("Or type it:");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(180.0f);
		const bool enter = ImGui::InputTextWithHint("##typed", "key:F, axis:RIGHT_X+", &s_typed, ImGuiInputTextFlags_EnterReturnsTrue);
		ImGui::SameLine();
		if (ImGui::Button("Add") || enter)
		{
			if (AddEvent(action, s_typed))
			{
				changed = true;
				close = true;
			}
			else
				s_typedError = "\"" + s_typed + "\" isn't an event.";
		}
		if (!s_typedError.empty())
			ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", s_typedError.c_str());

		ImGui::Spacing();
		if (ImGui::Button("Cancel"))
			close = true;
	}

	if (close)
	{
		s_binding = -1;
		Input::SetReadUnfocused(false);
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
	return changed;
}

void InputMapInspector::Inspect(const String& path)
{
	if (path != s_path)
		Load(path);

	if (!s_readable)
	{
		ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "This file isn't a readable input map (JSON with an \"actions\" object).");
		if (ImGui::Button("Reload"))
			Load(path);
		return;
	}

	bool changed = false;

	ImGui::SeparatorText(ICON_FA_GAMEPAD "  Input map");
	const String& projectMap = Data::GetString("Input Map", "", DataTarget::GAME);
	if (projectMap == path)
		ImGui::TextDisabled("The project's input map (Settings > Input Map).");
	else
	{
		ImGui::TextDisabled("Not the project's input map.");
		ImGui::SameLine();
		if (ImGui::SmallButton("Use it"))
		{
			Data::SetString("Input Map", path, DataTarget::GAME);
			Data::Save(DataTarget::GAME);
			InputMap::Load(path);
		}
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Make this the map the game loads (the Input Map project setting)");
	}

	// New action
	ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Add action").x - ImGui::GetStyle().FramePadding.x * 2 - ImGui::GetStyle().ItemSpacing.x);
	const bool enter = ImGui::InputTextWithHint("##NewAction", "New action, e.g. jump", &s_newAction, ImGuiInputTextFlags_EnterReturnsTrue);
	ImGui::SameLine();
	if (ImGui::Button("Add action") || enter)
	{
		String name = s_newAction;
		name.erase(0, name.find_first_not_of(" \t"));
		name.erase(name.find_last_not_of(" \t") + 1);
		if (name.empty())
			s_newActionError = "Give the action a name.";
		else if (HasAction(name))
			s_newActionError = "There is already an action \"" + name + "\".";
		else
		{
			InputAction action;
			action.name = name;
			s_actions.push_back(action);
			s_newAction.clear();
			s_newActionError.clear();
			changed = true;
		}
	}
	if (!s_newActionError.empty())
		ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", s_newActionError.c_str());

	if (s_actions.empty())
		ImGui::TextDisabled("No actions yet.");

	int removeAction = -1, moveUp = -1, moveDown = -1;
	for (int i = 0; i < (int)s_actions.size(); ++i)
	{
		InputAction& action = s_actions[i];
		ImGui::PushID(i);

		bool open;
		if (s_renaming == i)
		{
			open = true;
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive())
				ImGui::SetKeyboardFocusHere();
			const bool done = ImGui::InputText("##Rename", &s_renameText, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
			if (done || ImGui::IsItemDeactivated())
			{
				if (!s_renameText.empty() && s_renameText != action.name && !HasAction(s_renameText))
				{
					action.name = s_renameText;
					changed = true;
				}
				s_renaming = -1;
			}
		}
		else
		{
			const String label = action.name + "##action";
			open = ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding);
			if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			{
				s_renaming = i;
				s_renameText = action.name;
			}
			if (ImGui::BeginPopupContextItem("##ActionMenu"))
			{
				if (ImGui::MenuItem("Rename"))
				{
					s_renaming = i;
					s_renameText = action.name;
				}
				if (ImGui::MenuItem("Move up", nullptr, false, i > 0)) moveUp = i;
				if (ImGui::MenuItem("Move down", nullptr, false, i + 1 < (int)s_actions.size())) moveDown = i;
				ImGui::Separator();
				if (ImGui::MenuItem("Delete")) removeAction = i;
				ImGui::EndPopup();
			}
			ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
			if (ImGui::SmallButton(ICON_FA_TRASH_ALT "##delete"))
				removeAction = i;
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Delete the action");
			if (!open)
			{
				ImGui::PopID();
				continue;
			}
		}

		if (s_renaming != i)
		{
			ImGui::SetNextItemWidth(160.0f);
			ImGui::SliderFloat("Deadzone", &action.deadzone, 0.0f, 0.95f, "%.2f");
			if (ImGui::IsItemDeactivatedAfterEdit())
				changed = true;
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Sticks and triggers count from here: below it they read 0");

			int removeEvent = -1;
			for (int e = 0; e < (int)action.events.size(); ++e)
			{
				const InputEvent& ev = action.events[e];
				ImGui::PushID(e);
				if (ImGui::SmallButton(ICON_FA_TIMES))
					removeEvent = e;
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("Remove");
				ImGui::SameLine();
				ImGui::Text("%s  %s", EventIcon(ev), ev.Describe().c_str());
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("%s", ev.ToString().c_str());
				ImGui::PopID();
			}
			if (removeEvent >= 0)
			{
				action.events.erase(action.events.begin() + removeEvent);
				changed = true;
			}
			if (action.events.empty())
				ImGui::TextDisabled("Nothing triggers it yet.");

			if (ImGui::SmallButton(ICON_FA_PLUS " Add event"))
			{
				s_binding = i;
				s_bindReady = false;
				s_typed.clear();
				s_typedError.clear();
				ImGui::OpenPopup("Add event##InputMapBind");
			}
			if (s_binding == i && BindPopup())
				changed = true;

			ImGui::TreePop();
		}
		ImGui::PopID();
	}

	if (removeAction >= 0)
	{
		s_actions.erase(s_actions.begin() + removeAction);
		s_renaming = -1;
		changed = true;
	}
	if (moveUp > 0)
	{
		std::swap(s_actions[moveUp], s_actions[moveUp - 1]);
		changed = true;
	}
	if (moveDown >= 0 && moveDown + 1 < (int)s_actions.size())
	{
		std::swap(s_actions[moveDown], s_actions[moveDown + 1]);
		changed = true;
	}

	if (changed)
		Save();
}

String InputMapInspector::CreateAsset(const String& folder)
{
	String path = folder + "/NewInputMap.inputmap";
	for (int i = 1; File::Exists(path); ++i)
		path = folder + "/NewInputMap" + std::to_string(i) + ".inputmap";

	// The usual menu actions, which Players joins with (ui_accept) and most games need.
	const char* json = R"({
    "actions": {
        "ui_left": { "deadzone": 0.5, "events": ["key:LEFT", "button:DPAD_LEFT", "axis:LEFT_X-"] },
        "ui_right": { "deadzone": 0.5, "events": ["key:RIGHT", "button:DPAD_RIGHT", "axis:LEFT_X+"] },
        "ui_up": { "deadzone": 0.5, "events": ["key:UP", "button:DPAD_UP", "axis:LEFT_Y+"] },
        "ui_down": { "deadzone": 0.5, "events": ["key:DOWN", "button:DPAD_DOWN", "axis:LEFT_Y-"] },
        "ui_accept": { "deadzone": 0.2, "events": ["key:ENTER", "key:SPACE", "button:SOUTH"] },
        "ui_cancel": { "deadzone": 0.2, "events": ["key:ESCAPE", "button:EAST"] }
    }
}
)";
	List<InputAction> actions;
	InputMap::ParseJson(json, actions);
	File::WriteTextFile(path, InputMap::ToJson(actions));
	return path;
}
