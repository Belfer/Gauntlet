#include "gauntlet/engine/core/input.hpp"
#include "gauntlet/engine/core/input_map.hpp"

#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/guard.hpp"
#include "gauntlet/engine/core/profiler.hpp"
#include "gauntlet/engine/containers/string.hpp"

#include <SDL.h>

#include "gamecontrollerdb.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

// Events update the *_held arrays as they arrive (before Poll); Poll then moves last frame's
// state into prev and takes the new one. A press is latched, so a key pressed and released
// between two frames still counts as down for one frame.
static constexpr int nr_keys = 350;
static bool keys_down[nr_keys];
static bool prev_keys_down[nr_keys];
static bool keys_held[nr_keys];
static bool keys_pressed[nr_keys];

static constexpr int nr_mousebuttons = 8;
static bool mousebuttons_down[nr_mousebuttons];
static bool prev_mousebuttons_down[nr_mousebuttons];
static bool mousebuttons_held[nr_mousebuttons];
static bool mousebuttons_pressed[nr_mousebuttons];

static float mousepos[2];

// Text typed (SDL_TEXTINPUT: the keyboard layout's characters, the numpad's too), gathered as it
// arrives and handed out a frame at a time by Poll.
static String text_typed;
static String text_frame;

// Gamepads: each slot keeps its pad while it is connected. A slot remembers the last pad it had
// (GUID and serial), so the same pad plugged back in returns to it if it is still free.
static constexpr int nr_buttons = 15;
static constexpr int nr_axes = 6;

struct PadSlot
{
	SDL_GameController* controller = nullptr;
	SDL_JoystickID instance = -1;
	SDL_JoystickGUID guid{};
	char serial[64] = "";
	bool used = false;                       // has ever held a pad (for choosing a free slot)
	bool buttons[nr_buttons] = {};
	bool prev_buttons[nr_buttons] = {};
	float axes[nr_axes] = {};
	bool connected_event = false;            // plugged in since the last poll
	bool disconnected_event = false;
	bool connected_this_frame = false;
	bool disconnected_this_frame = false;
};

static PadSlot pads[Input::MAX_GAMEPADS];

static float viewport_origin[2] = { 0.0f, 0.0f };
static bool input_active = true;
static bool read_unfocused = false;

// The editor's Game panel turns input off while unfocused; the editor's own tools can read anyway.
static bool Active()
{
	return input_active || read_unfocused;
}

// A physical key as a Key code (GLFW's numbering), or -1 for keys the engine doesn't name.
static int ToKey(SDL_Scancode sc)
{
	if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return 65 + (sc - SDL_SCANCODE_A);
	if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return 49 + (sc - SDL_SCANCODE_1);
	if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) return 290 + (sc - SDL_SCANCODE_F1);
	if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9) return 321 + (sc - SDL_SCANCODE_KP_1);

	switch (sc)
	{
	case SDL_SCANCODE_0: return 48;
	case SDL_SCANCODE_SPACE: return 32;
	case SDL_SCANCODE_APOSTROPHE: return 39;
	case SDL_SCANCODE_COMMA: return 44;
	case SDL_SCANCODE_MINUS: return 45;
	case SDL_SCANCODE_PERIOD: return 46;
	case SDL_SCANCODE_SLASH: return 47;
	case SDL_SCANCODE_SEMICOLON: return 59;
	case SDL_SCANCODE_EQUALS: return 61;
	case SDL_SCANCODE_LEFTBRACKET: return 91;
	case SDL_SCANCODE_BACKSLASH: return 92;
	case SDL_SCANCODE_RIGHTBRACKET: return 93;
	case SDL_SCANCODE_GRAVE: return 96;
	case SDL_SCANCODE_ESCAPE: return 256;
	case SDL_SCANCODE_RETURN: return 257;
	case SDL_SCANCODE_TAB: return 258;
	case SDL_SCANCODE_BACKSPACE: return 259;
	case SDL_SCANCODE_INSERT: return 260;
	case SDL_SCANCODE_DELETE: return 261;
	case SDL_SCANCODE_RIGHT: return 262;
	case SDL_SCANCODE_LEFT: return 263;
	case SDL_SCANCODE_DOWN: return 264;
	case SDL_SCANCODE_UP: return 265;
	case SDL_SCANCODE_PAGEUP: return 266;
	case SDL_SCANCODE_PAGEDOWN: return 267;
	case SDL_SCANCODE_HOME: return 268;
	case SDL_SCANCODE_END: return 269;
	case SDL_SCANCODE_CAPSLOCK: return 280;
	case SDL_SCANCODE_SCROLLLOCK: return 281;
	case SDL_SCANCODE_NUMLOCKCLEAR: return 282;
	case SDL_SCANCODE_PRINTSCREEN: return 283;
	case SDL_SCANCODE_PAUSE: return 284;
	case SDL_SCANCODE_KP_0: return 320;
	case SDL_SCANCODE_KP_PERIOD: return 330;
	case SDL_SCANCODE_KP_DIVIDE: return 331;
	case SDL_SCANCODE_KP_MULTIPLY: return 332;
	case SDL_SCANCODE_KP_MINUS: return 333;
	case SDL_SCANCODE_KP_PLUS: return 334;
	case SDL_SCANCODE_KP_ENTER: return 335;
	case SDL_SCANCODE_KP_EQUALS: return 336;
	case SDL_SCANCODE_LSHIFT: return 340;
	case SDL_SCANCODE_LCTRL: return 341;
	case SDL_SCANCODE_LALT: return 342;
	case SDL_SCANCODE_LGUI: return 343;
	case SDL_SCANCODE_RSHIFT: return 344;
	case SDL_SCANCODE_RCTRL: return 345;
	case SDL_SCANCODE_RALT: return 346;
	case SDL_SCANCODE_RGUI: return 347;
	case SDL_SCANCODE_APPLICATION: return 348;
	default: return -1;
	}
}

// Mouse buttons: SDL counts from 1 (left, middle, right), the engine from 0 (left, right, middle).
static int ToMouseButton(Uint8 button)
{
	switch (button)
	{
	case SDL_BUTTON_LEFT: return 0;
	case SDL_BUTTON_RIGHT: return 1;
	case SDL_BUTTON_MIDDLE: return 2;
	default: return button - 1;
	}
}

static bool ValidPad(int pad)
{
	return pad >= 0 && pad < Input::MAX_GAMEPADS;
}

static int FindPad(SDL_JoystickID instance)
{
	for (int i = 0; i < Input::MAX_GAMEPADS; ++i)
		if (pads[i].controller && pads[i].instance == instance)
			return i;
	return -1;
}

static const char* PadSerial(SDL_GameController* controller)
{
	const char* serial = SDL_GameControllerGetSerial(controller);
	return serial ? serial : "";
}

// The slot for a newly connected pad: the free slot it had before, else a free slot that never
// had a pad, else any free slot. -1 if all are taken.
static int ChooseSlot(const SDL_JoystickGUID& guid, const char* serial)
{
	int fresh = -1, any = -1;
	for (int i = 0; i < Input::MAX_GAMEPADS; ++i)
	{
		const PadSlot& slot = pads[i];
		if (slot.controller)
			continue;
		if (slot.used && std::memcmp(&slot.guid, &guid, sizeof(guid)) == 0 && std::strcmp(slot.serial, serial) == 0)
			return i;
		if (!slot.used && fresh < 0)
			fresh = i;
		if (any < 0)
			any = i;
	}
	return fresh >= 0 ? fresh : any;
}

// device_index is SDL's joystick index (SDL_CONTROLLERDEVICEADDED's "which").
static void OpenGamepad(int device_index)
{
	if (!SDL_IsGameController(device_index))
		return;
	if (FindPad(SDL_JoystickGetDeviceInstanceID(device_index)) >= 0)
		return; // already open (pads present at start-up also send an added event)

	SDL_GameController* controller = SDL_GameControllerOpen(device_index);
	if (!controller)
	{
		GAUNTLET_LOGW("Gamepad {} could not be opened: {}", device_index, SDL_GetError());
		return;
	}

	SDL_Joystick* joystick = SDL_GameControllerGetJoystick(controller);
	const SDL_JoystickGUID guid = SDL_JoystickGetGUID(joystick);
	const char* serial = PadSerial(controller);
	const int index = ChooseSlot(guid, serial);
	if (index < 0)
	{
		GAUNTLET_LOGW("Gamepad {} ignored: all {} slots are taken", SDL_GameControllerName(controller), Input::MAX_GAMEPADS);
		SDL_GameControllerClose(controller);
		return;
	}

	PadSlot& slot = pads[index];
	const bool disconnected_event = slot.disconnected_event; // unplugged and back within a frame: both happen
	slot = PadSlot{};
	slot.controller = controller;
	slot.instance = SDL_JoystickInstanceID(joystick);
	slot.guid = guid;
	std::strncpy(slot.serial, serial, sizeof(slot.serial) - 1);
	slot.used = true;
	slot.connected_event = true;
	slot.disconnected_event = disconnected_event;
	GAUNTLET_LOGI("Gamepad {}: {}", index, SDL_GameControllerName(controller));
}

static void CloseGamepad(int index, bool event)
{
	PadSlot& slot = pads[index];
	if (!slot.controller)
		return;
	SDL_GameControllerClose(slot.controller);
	slot.controller = nullptr;
	slot.instance = -1;
	std::fill(std::begin(slot.buttons), std::end(slot.buttons), false);
	std::fill(std::begin(slot.axes), std::end(slot.axes), 0.0f);
	if (event)
	{
		GAUNTLET_LOGI("Gamepad {} disconnected", index);
		slot.disconnected_event = true;
	}
}

// The built-in mappings, then any gamecontrollerdb.txt next to the executable on top.
static void AddGamepadMappings()
{
	SDL_RWops* rw = SDL_RWFromConstMem(gamecontrollerdb_data, (int)gamecontrollerdb_size);
	const int added = SDL_GameControllerAddMappingsFromRW(rw, 1);
	if (added < 0)
		GAUNTLET_LOGW("Gamepad mappings could not be loaded: {}", SDL_GetError());
	else
		GAUNTLET_LOGI("Gamepad mappings: {} built in", added);

	if (char* base = SDL_GetBasePath())
	{
		const String path = String(base) + "gamecontrollerdb.txt";
		SDL_free(base);
		if (SDL_RWops* file = SDL_RWFromFile(path.c_str(), "rb"))
		{
			const int extra = SDL_GameControllerAddMappingsFromRW(file, 1);
			if (extra >= 0)
				GAUNTLET_LOGI("Gamepad mappings: {} more from {}", extra, path);
		}
	}
}

void Input::Initialize(void* device)
{
	static bool mappings_added = false;
	if (!mappings_added)
	{
		AddGamepadMappings();
		mappings_added = true;
	}
	for (int i = 0; i < SDL_NumJoysticks(); ++i)
		OpenGamepad(i);
	Poll();
}

void Input::Shutdown(void* device)
{
	for (int i = 0; i < MAX_GAMEPADS; ++i)
	{
		CloseGamepad(i, false);
		pads[i] = PadSlot{};
	}
}

void Input::HandleEvent(const void* pEvent)
{
	const SDL_Event& event = *static_cast<const SDL_Event*>(pEvent);
	switch (event.type)
	{
	case SDL_KEYDOWN:
	case SDL_KEYUP:
	{
		const int key = ToKey(event.key.keysym.scancode);
		if (key >= 0 && key < nr_keys)
		{
			keys_held[key] = event.type == SDL_KEYDOWN;
			keys_pressed[key] |= event.type == SDL_KEYDOWN;
		}
		break;
	}
	case SDL_MOUSEBUTTONDOWN:
	case SDL_MOUSEBUTTONUP:
	{
		const int button = ToMouseButton(event.button.button);
		if (button >= 0 && button < nr_mousebuttons)
		{
			mousebuttons_held[button] = event.type == SDL_MOUSEBUTTONDOWN;
			mousebuttons_pressed[button] |= event.type == SDL_MOUSEBUTTONDOWN;
		}
		break;
	}
	case SDL_MOUSEMOTION:
		// In relative mode (a disabled cursor) the position keeps moving with the mouse.
		if (SDL_GetRelativeMouseMode())
		{
			mousepos[0] += (float)event.motion.xrel;
			mousepos[1] += (float)event.motion.yrel;
		}
		else
		{
			mousepos[0] = (float)event.motion.x;
			mousepos[1] = (float)event.motion.y;
		}
		break;
	case SDL_CONTROLLERDEVICEADDED:
		OpenGamepad(event.cdevice.which);
		break;
	case SDL_CONTROLLERDEVICEREMOVED:
	{
		const int index = FindPad(event.cdevice.which);
		if (index >= 0)
			CloseGamepad(index, true);
		break;
	}
	case SDL_TEXTINPUT:
		text_typed += event.text.text;
		break;
	case SDL_WINDOWEVENT:
		// Keys held while the window loses focus never see their release.
		if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
		{
			std::fill(std::begin(keys_held), std::end(keys_held), false);
			std::fill(std::begin(mousebuttons_held), std::end(mousebuttons_held), false);
		}
		break;
	default:
		break;
	}
}

const String& Input::GetText()
{
	return text_frame;
}

void Input::Poll()
{
	PROFILE_FUNCTION_IN(ProfileCategory::INPUT);
	text_frame.swap(text_typed);
	text_typed.clear();
	for (int i = 0; i < nr_keys; ++i)
	{
		prev_keys_down[i] = keys_down[i];
		keys_down[i] = keys_held[i] || keys_pressed[i];
		keys_pressed[i] = false;
	}
	for (int i = 0; i < nr_mousebuttons; ++i)
	{
		prev_mousebuttons_down[i] = mousebuttons_down[i];
		mousebuttons_down[i] = mousebuttons_held[i] || mousebuttons_pressed[i];
		mousebuttons_pressed[i] = false;
	}

	// GamepadButton order: south, east, west, north, shoulders, select, start, (guide), sticks, d-pad up/right/down/left.
	static const SDL_GameControllerButton s_buttons[nr_buttons] = {
		SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
		SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
		SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_GUIDE,
		SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK,
		SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT,
	};
	static const SDL_GameControllerAxis s_axes[nr_axes] = {
		SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY,
		SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT,
	};
	// SDL's sticks have down positive; the engine's have up positive.
	static const float s_axis_sign[nr_axes] = { 1.0f, -1.0f, 1.0f, -1.0f, 1.0f, 1.0f };

	for (PadSlot& slot : pads)
	{
		slot.connected_this_frame = slot.connected_event;
		slot.disconnected_this_frame = slot.disconnected_event;
		slot.connected_event = false;
		slot.disconnected_event = false;

		std::copy(std::begin(slot.buttons), std::end(slot.buttons), std::begin(slot.prev_buttons));
		if (!slot.controller)
			continue;
		for (int i = 0; i < nr_buttons; ++i)
			slot.buttons[i] = SDL_GameControllerGetButton(slot.controller, s_buttons[i]) != 0;
		for (int i = 0; i < nr_axes; ++i)
			slot.axes[i] = std::clamp(s_axis_sign[i] * SDL_GameControllerGetAxis(slot.controller, s_axes[i]) / 32767.0f, -1.0f, 1.0f);
	}

	// Actions and players read the devices as they are now.
	InputMap::Update();
	Players::Update();
}

void Input::SetViewport(float x, float y, bool active)
{
	viewport_origin[0] = x;
	viewport_origin[1] = y;
	input_active = active;
}

void Input::SetReadUnfocused(bool on)
{
	read_unfocused = on;
}

void Input::ClearViewport()
{
	SetViewport(0.0f, 0.0f, true);
}

int Input::GetGamepadCount()
{
	int count = 0;
	for (const PadSlot& slot : pads)
		count += slot.controller != nullptr;
	return count;
}

bool Input::IsGamepadConnected(int pad)
{
	return ValidPad(pad) && pads[pad].controller != nullptr;
}

const char* Input::GetGamepadName(int pad)
{
	if (!IsGamepadConnected(pad))
		return "";
	const char* name = SDL_GameControllerName(pads[pad].controller);
	return name ? name : "";
}

GamepadType Input::GetGamepadType(int pad)
{
	if (!IsGamepadConnected(pad))
		return GamepadType::UNKNOWN;
	switch (SDL_GameControllerGetType(pads[pad].controller))
	{
	case SDL_CONTROLLER_TYPE_XBOX360:
	case SDL_CONTROLLER_TYPE_XBOXONE:
		return GamepadType::XBOX;
	case SDL_CONTROLLER_TYPE_PS3:
	case SDL_CONTROLLER_TYPE_PS4:
	case SDL_CONTROLLER_TYPE_PS5:
		return GamepadType::PLAYSTATION;
	case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO:
		return GamepadType::NINTENDO;
	case SDL_CONTROLLER_TYPE_UNKNOWN:
		return GamepadType::UNKNOWN;
	default:
		return GamepadType::OTHER;
	}
}

bool Input::GamepadConnectedThisFrame(int pad)
{
	return ValidPad(pad) && pads[pad].connected_this_frame;
}

bool Input::GamepadDisconnectedThisFrame(int pad)
{
	return ValidPad(pad) && pads[pad].disconnected_this_frame;
}

float Input::GetPadAxis(GamepadAxis axis, int pad)
{
	const int axis_id = int(axis);
	GAUNTLET_ENSURE(axis_id >= 0 && axis_id < nr_axes);
	if (!Active() || !IsGamepadConnected(pad))
		return 0.0f;
	return pads[pad].axes[axis_id];
}

bool Input::GetPadButton(GamepadButton button, int pad)
{
	const int button_id = int(button);
	GAUNTLET_ENSURE(button_id >= 0 && button_id < nr_buttons);
	if (!Active() || !IsGamepadConnected(pad))
		return false;
	return pads[pad].buttons[button_id];
}

bool Input::GetPadButtonOnce(GamepadButton button, int pad)
{
	const int button_id = int(button);
	GAUNTLET_ENSURE(button_id >= 0 && button_id < nr_buttons);
	if (!Active() || !IsGamepadConnected(pad))
		return false;
	return pads[pad].buttons[button_id] && !pads[pad].prev_buttons[button_id];
}

float Input::GetAxis(GamepadAxis axis)
{
	float value = 0.0f;
	for (int i = 0; i < MAX_GAMEPADS; ++i)
	{
		const float v = GetPadAxis(axis, i);
		if (std::fabs(v) > std::fabs(value))
			value = v;
	}
	return value;
}

bool Input::GetButton(GamepadButton button)
{
	for (int i = 0; i < MAX_GAMEPADS; ++i)
		if (GetPadButton(button, i))
			return true;
	return false;
}

bool Input::GetButtonOnce(GamepadButton button)
{
	for (int i = 0; i < MAX_GAMEPADS; ++i)
		if (GetPadButtonOnce(button, i))
			return true;
	return false;
}

void Input::RumblePad(int pad, float low, float high, float seconds)
{
	if (!IsGamepadConnected(pad))
		return;
	const Uint16 lo = (Uint16)(std::clamp(low, 0.0f, 1.0f) * 0xFFFF);
	const Uint16 hi = (Uint16)(std::clamp(high, 0.0f, 1.0f) * 0xFFFF);
	const Uint32 ms = (Uint32)(std::max(seconds, 0.0f) * 1000.0f);
	SDL_GameControllerRumble(pads[pad].controller, lo, hi, ms);
}

void Input::SetPadLight(int pad, float r, float g, float b)
{
	if (!IsGamepadConnected(pad))
		return;
	auto byte = [](float v) { return (Uint8)(std::clamp(v, 0.0f, 1.0f) * 255.0f); };
	SDL_GameControllerSetLED(pads[pad].controller, byte(r), byte(g), byte(b));
}

bool Input::GetKey(Key key)
{
	GAUNTLET_ENSURE(int(key) >= 0 && int(key) < nr_keys);
	return Active() && keys_down[int(key)];
}

bool Input::GetKeyOnce(Key key)
{
	GAUNTLET_ENSURE(int(key) >= 0 && int(key) < nr_keys);
	return Active() && keys_down[int(key)] && !prev_keys_down[int(key)];
}

bool Input::GetMouse()
{
	return true;
}

bool Input::GetMouseButton(MouseButton button)
{
	return Active() && mousebuttons_down[int(button)];
}

bool Input::GetMouseButtonOnce(MouseButton button)
{
	return Active() && mousebuttons_down[int(button)] && !prev_mousebuttons_down[int(button)];
}

float Input::GetMouseX()
{
	return mousepos[0] - viewport_origin[0];
}

float Input::GetMouseY()
{
	return mousepos[1] - viewport_origin[1];
}

int Input::GetNumTouches()
{
	return 0;
}

int Input::GetTouchId(int index)
{
	return 0;
}

float Input::GetTouchX(int index)
{
	return 0;
}

float Input::GetTouchY(int index)
{
	return 0;
}
