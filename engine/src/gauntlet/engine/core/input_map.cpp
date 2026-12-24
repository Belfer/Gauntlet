#include "gauntlet/engine/core/input_map.hpp"

#include "gauntlet/engine/core/asset_registry.hpp"
#include "gauntlet/engine/core/input.hpp"
#include "gauntlet/engine/core/data.hpp"
#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"

#include <cereal/external/rapidjson/document.h>
#include <cereal/external/rapidjson/prettywriter.h>
#include <cereal/external/rapidjson/stringbuffer.h>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>

static_assert(InputDevice::COUNT == 1 + Input::MAX_GAMEPADS, "InputDevice::COUNT counts the keyboard and every pad");

// --- Event names ---------------------------------------------------------------------

struct EventName { const char* name; i32 code; };

static const EventName s_keyNames[] = {
	{ "A", Key::A }, { "B", Key::B }, { "C", Key::C }, { "D", Key::D }, { "E", Key::E }, { "F", Key::F },
	{ "G", Key::G }, { "H", Key::H }, { "I", Key::I }, { "J", Key::J }, { "K", Key::K }, { "L", Key::L },
	{ "M", Key::M }, { "N", Key::N }, { "O", Key::O }, { "P", Key::P }, { "Q", Key::Q }, { "R", Key::R },
	{ "S", Key::S }, { "T", Key::T }, { "U", Key::U }, { "V", Key::V }, { "W", Key::W }, { "X", Key::X },
	{ "Y", Key::Y }, { "Z", Key::Z },
	{ "0", Key::DIGIT_0 }, { "1", Key::DIGIT_1 }, { "2", Key::DIGIT_2 }, { "3", Key::DIGIT_3 }, { "4", Key::DIGIT_4 },
	{ "5", Key::DIGIT_5 }, { "6", Key::DIGIT_6 }, { "7", Key::DIGIT_7 }, { "8", Key::DIGIT_8 }, { "9", Key::DIGIT_9 },
	{ "SPACE", Key::SPACE }, { "ENTER", Key::ENTER }, { "ESCAPE", Key::ESCAPE }, { "TAB", Key::TAB },
	{ "BACKSPACE", Key::BACKSPACE }, { "GRAVE_ACCENT", Key::GRAVE_ACCENT },
	{ "UP", Key::UP }, { "DOWN", Key::DOWN }, { "LEFT", Key::LEFT }, { "RIGHT", Key::RIGHT },
	{ "LEFT_SHIFT", Key::LEFT_SHIFT }, { "RIGHT_SHIFT", Key::RIGHT_SHIFT },
	{ "LEFT_CONTROL", Key::LEFT_CONTROL }, { "RIGHT_CONTROL", Key::RIGHT_CONTROL },
	{ "LEFT_ALT", Key::LEFT_ALT }, { "RIGHT_ALT", Key::RIGHT_ALT },
	{ "APOSTROPHE", Key::APOSTROPHE }, { "COMMA", Key::COMMA }, { "MINUS", Key::MINUS }, { "PERIOD", Key::PERIOD },
	{ "SLASH", Key::SLASH }, { "SEMICOLON", Key::SEMICOLON }, { "EQUAL", Key::EQUAL },
	{ "LEFT_BRACKET", Key::LEFT_BRACKET }, { "BACKSLASH", Key::BACKSLASH }, { "RIGHT_BRACKET", Key::RIGHT_BRACKET },
	{ "INSERT", Key::INSERT }, { "DELETE", Key::DEL }, { "PAGE_UP", Key::PAGE_UP }, { "PAGE_DOWN", Key::PAGE_DOWN },
	{ "HOME", Key::HOME }, { "END", Key::END }, { "CAPS_LOCK", Key::CAPS_LOCK },
	{ "F1", Key::F1 }, { "F2", Key::F2 }, { "F3", Key::F3 }, { "F4", Key::F4 }, { "F5", Key::F5 }, { "F6", Key::F6 },
	{ "F7", Key::F7 }, { "F8", Key::F8 }, { "F9", Key::F9 }, { "F10", Key::F10 }, { "F11", Key::F11 }, { "F12", Key::F12 },
	{ "KP_0", Key::KP_0 }, { "KP_1", Key::KP_1 }, { "KP_2", Key::KP_2 }, { "KP_3", Key::KP_3 }, { "KP_4", Key::KP_4 },
	{ "KP_5", Key::KP_5 }, { "KP_6", Key::KP_6 }, { "KP_7", Key::KP_7 }, { "KP_8", Key::KP_8 }, { "KP_9", Key::KP_9 },
	{ "KP_DECIMAL", Key::KP_DECIMAL }, { "KP_DIVIDE", Key::KP_DIVIDE }, { "KP_MULTIPLY", Key::KP_MULTIPLY },
	{ "KP_SUBTRACT", Key::KP_SUBTRACT }, { "KP_ADD", Key::KP_ADD }, { "KP_ENTER", Key::KP_ENTER },
};

static const EventName s_mouseNames[] = {
	{ "LEFT", MouseButton::MOUSE_BUTTON_LEFT }, { "RIGHT", MouseButton::MOUSE_BUTTON_RIGHT }, { "MIDDLE", MouseButton::MOUSE_BUTTON_MIDDLE },
};

static const EventName s_buttonNames[] = {
	{ "SOUTH", GamepadButton::BUTTON_SOUTH }, { "EAST", GamepadButton::BUTTON_EAST },
	{ "WEST", GamepadButton::BUTTON_WEST }, { "NORTH", GamepadButton::BUTTON_NORTH },
	{ "SHOULDER_LEFT", GamepadButton::SHOULDER_LEFT }, { "SHOULDER_RIGHT", GamepadButton::SHOULDER_RIGHT },
	{ "SELECT", GamepadButton::BUTTON_SELECT }, { "START", GamepadButton::BUTTON_START },
	{ "STICK_LEFT", GamepadButton::STICK_LEFT }, { "STICK_RIGHT", GamepadButton::STICK_RIGHT },
	{ "DPAD_UP", GamepadButton::DPAD_UP }, { "DPAD_RIGHT", GamepadButton::DPAD_RIGHT },
	{ "DPAD_DOWN", GamepadButton::DPAD_DOWN }, { "DPAD_LEFT", GamepadButton::DPAD_LEFT },
};

static const EventName s_axisNames[] = {
	{ "LEFT_X", GamepadAxis::STICK_LEFT_X }, { "LEFT_Y", GamepadAxis::STICK_LEFT_Y },
	{ "RIGHT_X", GamepadAxis::STICK_RIGHT_X }, { "RIGHT_Y", GamepadAxis::STICK_RIGHT_Y },
	{ "TRIGGER_LEFT", GamepadAxis::TRIGGER_LEFT }, { "TRIGGER_RIGHT", GamepadAxis::TRIGGER_RIGHT },
};

template <size_t N>
static bool FindCode(const EventName (&table)[N], const String& name, i32& code)
{
	for (const auto& e : table)
		if (name == e.name)
		{
			code = e.code;
			return true;
		}
	return false;
}

template <size_t N>
static const char* FindName(const EventName (&table)[N], i32 code)
{
	for (const auto& e : table)
		if (e.code == code)
			return e.name;
	return "?";
}

bool InputEvent::Parse(const String& text, InputEvent& out)
{
	const auto colon = text.find(':');
	if (colon == String::npos)
		return false;
	const String kind = text.substr(0, colon);
	String name = text.substr(colon + 1);

	InputEvent e;
	if (kind == "key")
	{
		e.type = Type::KEY;
		if (!FindCode(s_keyNames, name, e.code)) return false;
	}
	else if (kind == "mouse")
	{
		e.type = Type::MOUSE_BUTTON;
		if (!FindCode(s_mouseNames, name, e.code)) return false;
	}
	else if (kind == "button")
	{
		e.type = Type::GAMEPAD_BUTTON;
		if (!FindCode(s_buttonNames, name, e.code)) return false;
	}
	else if (kind == "axis")
	{
		e.type = Type::GAMEPAD_AXIS;
		if (name.empty() || (name.back() != '+' && name.back() != '-')) return false;
		e.direction = name.back() == '+' ? 1 : -1;
		name.pop_back();
		if (!FindCode(s_axisNames, name, e.code)) return false;
	}
	else
		return false;

	out = e;
	return true;
}

String InputEvent::ToString() const
{
	switch (type)
	{
	case Type::KEY: return String("key:") + FindName(s_keyNames, code);
	case Type::MOUSE_BUTTON: return String("mouse:") + FindName(s_mouseNames, code);
	case Type::GAMEPAD_BUTTON: return String("button:") + FindName(s_buttonNames, code);
	case Type::GAMEPAD_AXIS: return String("axis:") + FindName(s_axisNames, code) + (direction > 0 ? "+" : "-");
	}
	return "";
}

static String Words(const char* name)
{
	// "LEFT_SHIFT" -> "Left shift"
	String out;
	bool first = true;
	for (const char* c = name; *c; ++c)
	{
		if (*c == '_') { out += ' '; continue; }
		out += first ? *c : (char)std::tolower((unsigned char)*c);
		first = false;
	}
	return out;
}

String InputEvent::Describe() const
{
	switch (type)
	{
	case Type::KEY:
	{
		const String name = FindName(s_keyNames, code);
		return name.size() == 1 ? name : Words(name.c_str());
	}
	case Type::MOUSE_BUTTON:
		return Words(FindName(s_mouseNames, code)) + " mouse";
	case Type::GAMEPAD_BUTTON:
		switch (code)
		{
		case GamepadButton::BUTTON_SOUTH: return "South button (A / Cross)";
		case GamepadButton::BUTTON_EAST: return "East button (B / Circle)";
		case GamepadButton::BUTTON_WEST: return "West button (X / Square)";
		case GamepadButton::BUTTON_NORTH: return "North button (Y / Triangle)";
		case GamepadButton::SHOULDER_LEFT: return "Left shoulder";
		case GamepadButton::SHOULDER_RIGHT: return "Right shoulder";
		case GamepadButton::BUTTON_SELECT: return "Select (Back / Share)";
		case GamepadButton::BUTTON_START: return "Start (Menu / Options)";
		case GamepadButton::STICK_LEFT: return "Left stick press";
		case GamepadButton::STICK_RIGHT: return "Right stick press";
		case GamepadButton::DPAD_UP: return "D-pad up";
		case GamepadButton::DPAD_RIGHT: return "D-pad right";
		case GamepadButton::DPAD_DOWN: return "D-pad down";
		case GamepadButton::DPAD_LEFT: return "D-pad left";
		}
		return "Pad button";
	case Type::GAMEPAD_AXIS:
		switch (code)
		{
		case GamepadAxis::STICK_LEFT_X: return direction > 0 ? "Left stick right" : "Left stick left";
		case GamepadAxis::STICK_LEFT_Y: return direction > 0 ? "Left stick up" : "Left stick down";
		case GamepadAxis::STICK_RIGHT_X: return direction > 0 ? "Right stick right" : "Right stick left";
		case GamepadAxis::STICK_RIGHT_Y: return direction > 0 ? "Right stick up" : "Right stick down";
		case GamepadAxis::TRIGGER_LEFT: return "Left trigger";
		case GamepadAxis::TRIGGER_RIGHT: return "Right trigger";
		}
		return "Pad axis";
	}
	return "";
}

// --- The map -------------------------------------------------------------------------

// Per action and device: slot 0 is the keyboard and mouse, 1.. the pads, then any device (this
// machine's), then the remote players' (networking), one per player slot.
static constexpr int SLOT_ANY = InputDevice::COUNT;
static constexpr int SLOT_REMOTE = InputDevice::COUNT + 1;
static constexpr int REMOTE_SLOTS = 8;
static constexpr int SLOTS = SLOT_REMOTE + REMOTE_SLOTS;

struct RemoteTarget
{
	List<f32> strengths;
	List<u8> pressedSince;
};
static RemoteTarget s_remote[REMOTE_SLOTS];

struct ActionState
{
	f32 raw[SLOTS] = {};       // strongest event before the deadzone
	f32 strength[SLOTS] = {};
	bool pressed[SLOTS] = {};
	bool prev[SLOTS] = {};
};

static List<InputAction> s_actions;
static List<ActionState> s_states;            // index-aligned with s_actions
static HashMap<String, int> s_index;
static List<InputAction> s_assetActions;      // as loaded, to tell rebindings apart
static String s_path;

static const char* OVERRIDES_SETTING = "Input Overrides";

static void Reindex()
{
	s_index.clear();
	for (int i = 0; i < (int)s_actions.size(); ++i)
		s_index[s_actions[i].name] = i;
	s_states.resize(s_actions.size());
}

static InputAction* FindAction(const String& name)
{
	auto it = s_index.find(name);
	return it == s_index.end() ? nullptr : &s_actions[it->second];
}

static const ActionState* FindState(const String& name)
{
	auto it = s_index.find(name);
	return it == s_index.end() ? nullptr : &s_states[it->second];
}

static int Slot(int device)
{
	if (device == InputDevice::ANY) return SLOT_ANY;
	if (device == InputDevice::KEYBOARD_MOUSE) return 0;
	if (device >= 0 && device < Input::MAX_GAMEPADS) return 1 + device;
	if (InputDevice::IsRemote(device)) return SLOT_REMOTE + InputDevice::RemoteSlot(device);
	return -1;
}

static void ParseActions(const rapidjson::Value& actions, List<InputAction>& out)
{
	for (auto it = actions.MemberBegin(); it != actions.MemberEnd(); ++it)
	{
		if (!it->value.IsObject())
			continue;
		InputAction action;
		action.name = it->name.GetString();
		if (it->value.HasMember("deadzone") && it->value["deadzone"].IsNumber())
			action.deadzone = std::clamp((f32)it->value["deadzone"].GetDouble(), 0.0f, 0.99f);
		if (it->value.HasMember("events") && it->value["events"].IsArray())
			for (const auto& v : it->value["events"].GetArray())
			{
				InputEvent e;
				if (v.IsString() && InputEvent::Parse(v.GetString(), e))
					action.events.push_back(e);
				else if (v.IsString())
					GAUNTLET_LOGW("Input map: action \"{}\" has an unknown event \"{}\"", action.name, v.GetString());
			}
		out.push_back(action);
	}
}

static void ApplyOverrides()
{
	const String& text = Data::GetString(OVERRIDES_SETTING, "", DataTarget::PLAYER);
	if (text.empty())
		return;
	rapidjson::Document doc;
	if (doc.Parse(text.c_str()).HasParseError() || !doc.IsObject())
		return;
	for (auto it = doc.MemberBegin(); it != doc.MemberEnd(); ++it)
	{
		InputAction* action = FindAction(it->name.GetString());
		if (!action || !it->value.IsArray())
			continue;
		action->events.clear();
		for (const auto& v : it->value.GetArray())
		{
			InputEvent e;
			if (v.IsString() && InputEvent::Parse(v.GetString(), e))
				action->events.push_back(e);
		}
	}
}

bool InputMap::ParseJson(const String& json, List<InputAction>& actions)
{
	rapidjson::Document doc;
	if (doc.Parse(json.c_str()).HasParseError() || !doc.IsObject())
		return false;
	actions.clear();
	if (doc.HasMember("actions") && doc["actions"].IsObject())
		ParseActions(doc["actions"], actions);
	return true;
}

String InputMap::ToJson(const List<InputAction>& actions)
{
	rapidjson::StringBuffer buffer;
	rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
	writer.SetIndent(' ', 4);
	writer.SetFormatOptions(rapidjson::kFormatSingleLineArray);
	writer.StartObject();
	writer.Key("actions");
	writer.StartObject();
	for (const auto& action : actions)
	{
		writer.Key(action.name.c_str());
		writer.StartObject();
		writer.Key("deadzone");
		writer.Double(std::round(action.deadzone * 1000.0) / 1000.0);
		writer.Key("events");
		writer.StartArray();
		for (const auto& e : action.events)
			writer.String(e.ToString().c_str());
		writer.EndArray();
		writer.EndObject();
	}
	writer.EndObject();
	writer.EndObject();
	return String(buffer.GetString()) + "\n";
}

bool InputMap::LoadFromString(const String& json)
{
	List<InputAction> actions;
	if (!ParseJson(json, actions))
		return false;
	s_actions = actions;
	s_assetActions = actions;
	s_states.clear();
	Reindex();
	return true;
}

String InputMap::SaveToString()
{
	return ToJson(s_actions);
}

bool InputMap::Load(const String& path)
{
	const String text = File::ReadTextFile(path);
	if (text.empty() || !LoadFromString(text))
	{
		GAUNTLET_LOGW("Input map {} could not be read", path);
		return false;
	}
	s_path = path;
	ApplyOverrides();
	GAUNTLET_LOGI("Input map {}: {} actions", path, s_actions.size());
	return true;
}

bool InputMap::Save(const String& path)
{
	// The asset's header goes first, keeping its id.
	String text = SaveToString();
	AssetFile::SpliceJsonHeader(text, AssetRegistry::HeaderForSave(path, "InputMap"));
	if (!File::WriteTextFile(path, text))
		return false;
	AssetRegistry::NotifySaved(path);
	s_path = path;
	s_assetActions = s_actions;
	return true;
}

const String& InputMap::GetPath() { return s_path; }

void InputMap::Clear()
{
	s_actions.clear();
	s_assetActions.clear();
	s_states.clear();
	s_index.clear();
	s_path.clear();
}

const List<InputAction>& InputMap::GetActions() { return s_actions; }

bool InputMap::HasAction(const String& action) { return FindAction(action) != nullptr; }

void InputMap::AddAction(const String& action, f32 deadzone)
{
	if (action.empty() || HasAction(action))
		return;
	InputAction a;
	a.name = action;
	a.deadzone = std::clamp(deadzone, 0.0f, 0.99f);
	s_actions.push_back(a);
	Reindex();
}

void InputMap::RemoveAction(const String& action)
{
	auto it = s_index.find(action);
	if (it == s_index.end())
		return;
	const int index = it->second;
	s_actions.erase(s_actions.begin() + index);
	s_states.erase(s_states.begin() + index);
	Reindex();
}

f32 InputMap::GetDeadzone(const String& action)
{
	const InputAction* a = FindAction(action);
	return a ? a->deadzone : 0.0f;
}

void InputMap::SetDeadzone(const String& action, f32 deadzone)
{
	if (InputAction* a = FindAction(action))
		a->deadzone = std::clamp(deadzone, 0.0f, 0.99f);
}

List<String> InputMap::GetEvents(const String& action)
{
	List<String> out;
	if (const InputAction* a = FindAction(action))
		for (const auto& e : a->events)
			out.push_back(e.ToString());
	return out;
}

bool InputMap::AddEvent(const String& action, const String& event)
{
	InputAction* a = FindAction(action);
	InputEvent e;
	if (!a || !InputEvent::Parse(event, e))
		return false;
	if (std::find(a->events.begin(), a->events.end(), e) == a->events.end())
		a->events.push_back(e);
	return true;
}

void InputMap::RemoveEvent(const String& action, const String& event)
{
	InputAction* a = FindAction(action);
	InputEvent e;
	if (!a || !InputEvent::Parse(event, e))
		return;
	a->events.erase(std::remove(a->events.begin(), a->events.end(), e), a->events.end());
}

void InputMap::ClearEvents(const String& action)
{
	if (InputAction* a = FindAction(action))
		a->events.clear();
}

void InputMap::SaveOverrides()
{
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	int count = 0;
	for (const auto& action : s_actions)
	{
		auto asset = std::find_if(s_assetActions.begin(), s_assetActions.end(),
			[&action](const InputAction& a) { return a.name == action.name; });
		if (asset != s_assetActions.end() && asset->events == action.events)
			continue;
		writer.Key(action.name.c_str());
		writer.StartArray();
		for (const auto& e : action.events)
			writer.String(e.ToString().c_str());
		writer.EndArray();
		++count;
	}
	writer.EndObject();
	Data::Set<String>(OVERRIDES_SETTING, count > 0 ? String(buffer.GetString()) : String(), DataTarget::PLAYER);
	Data::Save(DataTarget::PLAYER);
}

void InputMap::ResetOverrides()
{
	for (auto& action : s_actions)
	{
		auto asset = std::find_if(s_assetActions.begin(), s_assetActions.end(),
			[&action](const InputAction& a) { return a.name == action.name; });
		if (asset != s_assetActions.end())
			action.events = asset->events;
	}
	Data::Set<String>(OVERRIDES_SETTING, String(), DataTarget::PLAYER);
	Data::Save(DataTarget::PLAYER);
}

String InputMap::GetPressedEvent(int device)
{
	if (device == InputDevice::KEYBOARD_MOUSE)
	{
		for (const auto& k : s_keyNames)
			if (Input::GetKey(Key(k.code)))
				return String("key:") + k.name;
		for (const auto& m : s_mouseNames)
			if (Input::GetMouseButton(MouseButton(m.code)))
				return String("mouse:") + m.name;
		return "";
	}
	if (device < 0 || device >= Input::MAX_GAMEPADS)
		return "";
	for (const auto& b : s_buttonNames)
		if (Input::GetPadButton(GamepadButton(b.code), device))
			return String("button:") + b.name;
	for (const auto& a : s_axisNames)
	{
		const f32 v = Input::GetPadAxis(GamepadAxis(a.code), device);
		if (std::fabs(v) > 0.5f)
			return String("axis:") + a.name + (v > 0 ? "+" : "-");
	}
	return "";
}

// --- Queries -------------------------------------------------------------------------

// How strongly one event is held on one device (0..1, no deadzone), or -1 if the event isn't
// from that device.
static f32 EventValue(const InputEvent& e, int device)
{
	switch (e.type)
	{
	case InputEvent::Type::KEY:
		return device == InputDevice::KEYBOARD_MOUSE ? (Input::GetKey(Key(e.code)) ? 1.0f : 0.0f) : -1.0f;
	case InputEvent::Type::MOUSE_BUTTON:
		return device == InputDevice::KEYBOARD_MOUSE ? (Input::GetMouseButton(MouseButton(e.code)) ? 1.0f : 0.0f) : -1.0f;
	case InputEvent::Type::GAMEPAD_BUTTON:
		return device >= 0 ? (Input::GetPadButton(GamepadButton(e.code), device) ? 1.0f : 0.0f) : -1.0f;
	case InputEvent::Type::GAMEPAD_AXIS:
		return device >= 0 ? std::max(0.0f, Input::GetPadAxis(GamepadAxis(e.code), device) * (f32)e.direction) : -1.0f;
	}
	return -1.0f;
}

void InputMap::Update()
{
	for (size_t i = 0; i < s_actions.size(); ++i)
	{
		const InputAction& action = s_actions[i];
		ActionState& state = s_states[i];
		std::copy(std::begin(state.pressed), std::end(state.pressed), std::begin(state.prev));

		f32 anyRaw = 0.0f, anyStrength = 0.0f;
		bool anyPressed = false;
		for (int slot = 0; slot < InputDevice::COUNT; ++slot)
		{
			const int device = slot == 0 ? InputDevice::KEYBOARD_MOUSE : slot - 1;
			f32 raw = 0.0f;
			if (device < 0 || Input::IsGamepadConnected(device))
				for (const auto& e : action.events)
					raw = std::max(raw, EventValue(e, device));
			// Keys and buttons are 1; sticks and triggers rise from the deadzone to 1.
			const f32 strength = raw > action.deadzone ? std::min(1.0f, (raw - action.deadzone) / (1.0f - action.deadzone)) : 0.0f;
			state.raw[slot] = raw;
			state.strength[slot] = strength;
			state.pressed[slot] = strength > 0.0f;
			anyRaw = std::max(anyRaw, raw);
			anyStrength = std::max(anyStrength, strength);
			anyPressed |= strength > 0.0f;
		}
		state.raw[SLOT_ANY] = anyRaw;
		state.strength[SLOT_ANY] = anyStrength;
		state.pressed[SLOT_ANY] = anyPressed;
	}
}

void InputMap::SetRemoteInput(int slot, const List<f32>& strengths, const List<u8>& pressedSince)
{
	if (slot < 0 || slot >= REMOTE_SLOTS)
		return;
	RemoteTarget& t = s_remote[slot];
	t.strengths = strengths;
	t.pressedSince.resize(strengths.size(), 0);
	for (size_t i = 0; i < pressedSince.size() && i < t.pressedSince.size(); ++i)
		t.pressedSince[i] |= pressedSince[i];
}

void InputMap::UpdateRemote()
{
	for (int r = 0; r < REMOTE_SLOTS; ++r)
	{
		RemoteTarget& t = s_remote[r];
		const int idx = SLOT_REMOTE + r;
		for (size_t i = 0; i < s_states.size(); ++i)
		{
			ActionState& state = s_states[i];
			state.prev[idx] = state.pressed[idx];
			const f32 target = i < t.strengths.size() ? t.strengths[i] : 0.0f;
			u8* since = i < t.pressedSince.size() ? &t.pressedSince[i] : nullptr;
			if (since && *since && !state.prev[idx])
			{
				// A press that may already be over: shown for this frame at least.
				state.pressed[idx] = true;
				state.strength[idx] = target > 0.0f ? target : 1.0f;
				*since = 0;
			}
			else if (since && *since)
			{
				// Released and pressed again between two frames: up for one frame, then down.
				state.pressed[idx] = false;
				state.strength[idx] = 0.0f;
			}
			else
			{
				state.pressed[idx] = target > 0.0f;
				state.strength[idx] = target;
			}
			state.raw[idx] = state.strength[idx];
		}
	}
}

void InputMap::ClearRemote(int slot)
{
	if (slot < 0 || slot >= REMOTE_SLOTS)
		return;
	s_remote[slot] = RemoteTarget{};
	const int idx = SLOT_REMOTE + slot;
	for (auto& state : s_states)
		state.raw[idx] = state.strength[idx] = 0.0f, state.pressed[idx] = state.prev[idx] = false;
}

bool InputMap::IsActionPressed(const String& action, int device)
{
	const ActionState* s = FindState(action);
	const int slot = Slot(device);
	return s && slot >= 0 && s->pressed[slot];
}

bool InputMap::IsActionJustPressed(const String& action, int device)
{
	const ActionState* s = FindState(action);
	const int slot = Slot(device);
	return s && slot >= 0 && s->pressed[slot] && !s->prev[slot];
}

bool InputMap::IsActionJustReleased(const String& action, int device)
{
	const ActionState* s = FindState(action);
	const int slot = Slot(device);
	return s && slot >= 0 && !s->pressed[slot] && s->prev[slot];
}

f32 InputMap::GetActionStrength(const String& action, int device)
{
	const ActionState* s = FindState(action);
	const int slot = Slot(device);
	return s && slot >= 0 ? s->strength[slot] : 0.0f;
}

f32 InputMap::GetAxis(const String& negative, const String& positive, int device)
{
	return GetActionStrength(positive, device) - GetActionStrength(negative, device);
}

Vec2 InputMap::GetVector(const String& left, const String& right, const String& down, const String& up, int device)
{
	const int slot = Slot(device);
	const ActionState* l = FindState(left);
	const ActionState* r = FindState(right);
	const ActionState* d = FindState(down);
	const ActionState* u = FindState(up);
	if (slot < 0 || !l || !r || !d || !u)
		return Vec2(0.0f, 0.0f);

	// Like Godot: the raw vector, then one round deadzone on its length.
	const f32 deadzone = 0.25f * (GetDeadzone(left) + GetDeadzone(right) + GetDeadzone(down) + GetDeadzone(up));
	f32 x = r->raw[slot] - l->raw[slot];
	f32 y = u->raw[slot] - d->raw[slot];
	const f32 length = std::sqrt(x * x + y * y);
	if (length <= deadzone || length <= 0.0f)
		return Vec2(0.0f, 0.0f);
	const f32 scaled = std::min(1.0f, (length - deadzone) / (1.0f - deadzone));
	return Vec2(x / length * scaled, y / length * scaled);
}

int InputMap::GetDeviceThatJustPressed(const String& action)
{
	if (IsActionJustPressed(action, InputDevice::KEYBOARD_MOUSE))
		return InputDevice::KEYBOARD_MOUSE;
	for (int pad = 0; pad < Input::MAX_GAMEPADS; ++pad)
		if (IsActionJustPressed(action, pad))
			return pad;
	return InputDevice::NONE;
}

// --- Players -------------------------------------------------------------------------

struct PlayerSlot
{
	bool active = false;
	int device = InputDevice::NONE;
	int lostPad = -1;          // the pad a player lost, to give it back when it returns
	u32 peer = 1;              // the machine the player plays on
	int ownerDevice = InputDevice::NONE; // a remote player's device on their machine
	List<std::pair<String, Vec3>> vectors; // Players::SetVector
	bool joined = false, left = false, lost = false, restored = false;              // this frame
	bool joinedNext = false, leftNext = false, lostNext = false, restoredNext = false; // next frame
};

static PlayerSlot s_players[Players::MAX_PLAYERS];
static int s_maxPlayers = 4;
static bool s_joining = false;
static String s_joinAction = "ui_accept";
static u32 s_localPeer = 1;
static Players::JoinHook s_joinHook;
static Players::LeaveHook s_leaveHook;

static bool ValidPlayer(int player) { return player >= 0 && player < Players::MAX_PLAYERS; }

int Players::GetMax() { return s_maxPlayers; }
void Players::SetMax(int max) { s_maxPlayers = std::clamp(max, 1, MAX_PLAYERS); }

int Players::GetCount()
{
	int count = 0;
	for (const auto& p : s_players)
		count += p.active;
	return count;
}

bool Players::IsActive(int player) { return ValidPlayer(player) && s_players[player].active; }
int Players::GetDevice(int player) { return IsActive(player) ? s_players[player].device : InputDevice::NONE; }
bool Players::IsDeviceLost(int player) { return IsActive(player) && s_players[player].device == InputDevice::NONE; }

int Players::FindByDevice(int device)
{
	if (device == InputDevice::NONE || device == InputDevice::ANY)
		return -1;
	for (int i = 0; i < MAX_PLAYERS; ++i)
		if (s_players[i].active && s_players[i].device == device)
			return i;
	return -1;
}

int Players::Join(int device)
{
	if (device != InputDevice::KEYBOARD_MOUSE && (device < 0 || device >= Input::MAX_GAMEPADS))
		return -1;
	const int existing = FindByDevice(device);
	if (existing >= 0)
		return existing;
	if (s_joinHook && s_joinHook(device))
		return -1;
	for (int i = 0; i < s_maxPlayers; ++i)
	{
		PlayerSlot& p = s_players[i];
		if (p.active)
			continue;
		p.active = true;
		p.device = device;
		p.lostPad = -1;
		p.peer = s_localPeer;
		p.vectors.clear();
		p.joinedNext = true;
		return i;
	}
	return -1;
}

void Players::Leave(int player)
{
	if (!IsActive(player))
		return;
	if (s_leaveHook && s_leaveHook(player))
		return;
	Remove(player);
}

void Players::Remove(int player)
{
	if (!IsActive(player))
		return;
	PlayerSlot& p = s_players[player];
	if (InputDevice::IsRemote(p.device))
		InputMap::ClearRemote(InputDevice::RemoteSlot(p.device));
	p.active = false;
	p.device = InputDevice::NONE;
	p.lostPad = -1;
	p.leftNext = true;
}

void Players::LeaveAll()
{
	for (int i = 0; i < MAX_PLAYERS; ++i)
		Leave(i);
}

u32 Players::GetPeer(int player) { return IsActive(player) ? s_players[player].peer : 0; }
bool Players::IsLocal(int player) { return IsActive(player) && !InputDevice::IsRemote(s_players[player].device); }

int Players::GetOwnerDevice(int player)
{
	if (!IsActive(player))
		return InputDevice::NONE;
	const PlayerSlot& p = s_players[player];
	return InputDevice::IsRemote(p.device) ? p.ownerDevice : p.device;
}

bool Players::FindVector(int player, const String& name, Vec3& out)
{
	if (!IsActive(player))
		return false;
	for (const auto& [key, value] : s_players[player].vectors)
	{
		if (key == name)
		{
			out = value;
			return true;
		}
	}
	return false;
}

void Players::SetVector(int player, const String& name, const Vec3& value)
{
	if (!IsActive(player))
		return;
	auto& vectors = s_players[player].vectors;
	for (auto& [key, have] : vectors)
	{
		if (key == name)
		{
			have = value;
			return;
		}
	}
	if (static_cast<int>(vectors.size()) < MAX_VECTORS)
		vectors.emplace_back(name, value);
	else
		GAUNTLET_LOGW("Players: player {} already has {} vectors; '{}' is not kept", player, MAX_VECTORS, name);
}

const List<std::pair<String, Vec3>>& Players::GetVectors(int player)
{
	static const List<std::pair<String, Vec3>> none;
	return IsActive(player) ? s_players[player].vectors : none;
}
u32 Players::GetLocalPeer() { return s_localPeer; }

void Players::SetLocalPeer(u32 peer)
{
	for (auto& p : s_players)
		if (p.active && !InputDevice::IsRemote(p.device))
			p.peer = peer;
	s_localPeer = peer;
}

void Players::Assign(int player, int device, u32 peer, int ownerDevice)
{
	if (!ValidPlayer(player))
		return;
	PlayerSlot& p = s_players[player];
	const bool same = p.active && p.peer == peer && InputDevice::IsRemote(device) == InputDevice::IsRemote(p.device);
	p.ownerDevice = ownerDevice;
	if (same)
		return; // already theirs: keep the device (a pad that was swapped here stays swapped)
	if (p.active)
		p.leftNext = true;
	p.active = true;
	p.device = device;
	p.lostPad = -1;
	p.peer = peer;
	p.vectors.clear();
	p.joinedNext = true;
}

void Players::SetNetworkHooks(JoinHook join, LeaveHook leave)
{
	s_joinHook = std::move(join);
	s_leaveHook = std::move(leave);
}

bool Players::IsJoining() { return s_joining; }
void Players::SetJoining(bool joining) { s_joining = joining; }
const String& Players::GetJoinAction() { return s_joinAction; }
void Players::SetJoinAction(const String& action) { s_joinAction = action; }

bool Players::JoinedThisFrame(int player) { return ValidPlayer(player) && s_players[player].joined; }
bool Players::LeftThisFrame(int player) { return ValidPlayer(player) && s_players[player].left; }
bool Players::DeviceLostThisFrame(int player) { return ValidPlayer(player) && s_players[player].lost; }
bool Players::DeviceRestoredThisFrame(int player) { return ValidPlayer(player) && s_players[player].restored; }

void Players::Update()
{
	// What happened since the last update shows for this frame.
	for (auto& p : s_players)
	{
		p.joined = p.joinedNext; p.left = p.leftNext; p.lost = p.lostNext; p.restored = p.restoredNext;
		p.joinedNext = p.leftNext = p.lostNext = p.restoredNext = false;
	}

	for (auto& p : s_players)
	{
		if (!p.active)
			continue;
		// A pad unplugged: the player keeps their slot without a device.
		if (p.device >= 0 && !Input::IsGamepadConnected(p.device))
		{
			p.lostPad = p.device;
			p.device = InputDevice::NONE;
			p.lost = true;
		}
		// The same pad back in its slot.
		else if (p.device == InputDevice::NONE && p.lostPad >= 0 && Input::IsGamepadConnected(p.lostPad)
			&& Input::GamepadConnectedThisFrame(p.lostPad) && FindByDevice(p.lostPad) < 0)
		{
			p.device = p.lostPad;
			p.lostPad = -1;
			p.restored = true;
		}
	}

	// A free device pressing the join action: takes over a player without a device, else joins.
	for (int slot = 0; slot < InputDevice::COUNT; ++slot)
	{
		const int device = slot == 0 ? InputDevice::KEYBOARD_MOUSE : slot - 1;
		if (FindByDevice(device) >= 0 || !InputMap::IsActionJustPressed(s_joinAction, device))
			continue;

		bool tookOver = false;
		for (auto& p : s_players)
			if (p.active && p.device == InputDevice::NONE)
			{
				p.device = device;
				p.lostPad = -1;
				p.restored = true;
				tookOver = true;
				break;
			}
		if (!tookOver && s_joining)
		{
			const int player = Join(device);
			if (player >= 0)
			{
				// Joining shows this frame: the press that joined is this frame's too.
				s_players[player].joined = true;
				s_players[player].joinedNext = false;
			}
		}
	}
}

// --- Project -------------------------------------------------------------------------

void InputMap::LoadProject()
{
	Data::Declare<String>("Input Map", "", DataTarget::GAME, "The input map asset (.inputmap): the game's actions and the keys, buttons and sticks that trigger them.");
	Data::Declare<int>("Max Players", 4, DataTarget::GAME, "How many local players can join, one per input device (1 to 8).");

	Clear();
	const String& path = Data::GetString("Input Map", "", DataTarget::GAME);
	if (!path.empty())
		Load(path);

	Players::SetMax(Data::GetInt("Max Players", 4, DataTarget::GAME));
	for (auto& p : s_players)
		p = PlayerSlot{};
	s_localPeer = 1;
	for (int i = 0; i < REMOTE_SLOTS; ++i)
		ClearRemote(i);
	s_joining = false;
	s_joinAction = "ui_accept";
}
