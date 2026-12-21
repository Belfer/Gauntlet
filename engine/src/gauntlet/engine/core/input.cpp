#include "gauntlet/engine/core/input.hpp"

#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/guard.hpp"
#include "gauntlet/engine/core/profiler.hpp"

#include <SDL.h>

#include <algorithm>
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

static constexpr int nr_buttons = 15;
static constexpr int nr_axes = 6;
static SDL_GameController* gamepad = nullptr;
static bool buttons[nr_buttons];
static bool prev_buttons[nr_buttons];
static float axes[nr_axes];

static float viewport_origin[2] = { 0.0f, 0.0f };
static bool input_active = true;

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

static void OpenFirstGamepad()
{
	if (gamepad)
		return;
	for (int i = 0; i < SDL_NumJoysticks(); ++i)
	{
		if (SDL_IsGameController(i) && (gamepad = SDL_GameControllerOpen(i)) != nullptr)
		{
			GAUNTLET_LOGI("Gamepad: {}", SDL_GameControllerName(gamepad));
			return;
		}
	}
}

void Input::Initialize(void* device)
{
	OpenFirstGamepad();
	Poll();
}

void Input::Shutdown(void* device)
{
	if (gamepad)
		SDL_GameControllerClose(gamepad);
	gamepad = nullptr;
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
		OpenFirstGamepad();
		break;
	case SDL_CONTROLLERDEVICEREMOVED:
		if (gamepad && event.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gamepad)))
		{
			SDL_GameControllerClose(gamepad);
			gamepad = nullptr;
			OpenFirstGamepad();
		}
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

void Input::Poll()
{
	PROFILE_FUNCTION_IN(ProfileCategory::INPUT);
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
	std::copy(std::begin(buttons), std::end(buttons), std::begin(prev_buttons));

	if (!gamepad)
	{
		std::fill(std::begin(buttons), std::end(buttons), false);
		std::fill(std::begin(axes), std::end(axes), 0.0f);
		return;
	}

	// GamepadButton order: south, east, west, north, shoulders, select, start, (guide), sticks, d-pad up/right/down/left.
	static const SDL_GameControllerButton s_buttons[nr_buttons] = {
		SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
		SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
		SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_GUIDE,
		SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK,
		SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT,
	};
	for (int i = 0; i < nr_buttons; ++i)
		buttons[i] = SDL_GameControllerGetButton(gamepad, s_buttons[i]) != 0;

	static const SDL_GameControllerAxis s_axes[nr_axes] = {
		SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY,
		SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT,
	};
	for (int i = 0; i < nr_axes; ++i)
		axes[i] = std::max(-1.0f, SDL_GameControllerGetAxis(gamepad, s_axes[i]) / 32767.0f); // triggers come out 0..1
}

void Input::SetViewport(float x, float y, bool active)
{
	viewport_origin[0] = x;
	viewport_origin[1] = y;
	input_active = active;
}

void Input::ClearViewport()
{
	SetViewport(0.0f, 0.0f, true);
}

float Input::GetAxis(GamepadAxis axis)
{
	if (!gamepad || !input_active) return 0.0f;

	const int axis_id = int(axis);
	GAUNTLET_ENSURE(axis_id >= 0 && axis_id < nr_axes);
	return axes[axis_id];
}

bool Input::GetButton(GamepadButton button)
{
	if (!gamepad || !input_active) return false;

	const int button_id = int(button);
	GAUNTLET_ENSURE(button_id >= 0 && button_id < nr_buttons);
	return buttons[button_id];
}

bool Input::GetButtonOnce(GamepadButton button)
{
	if (!gamepad || !input_active) return false;

	const int button_id = int(button);
	GAUNTLET_ENSURE(button_id >= 0 && button_id < nr_buttons);
	return buttons[button_id] && !prev_buttons[button_id];
}

bool Input::GetKey(Key key)
{
	GAUNTLET_ENSURE(int(key) >= 0 && int(key) < nr_keys);
	return input_active && keys_down[int(key)];
}

bool Input::GetKeyOnce(Key key)
{
	GAUNTLET_ENSURE(int(key) >= 0 && int(key) < nr_keys);
	return input_active && keys_down[int(key)] && !prev_keys_down[int(key)];
}

bool Input::GetMouse()
{
	return true;
}

bool Input::GetMouseButton(MouseButton button)
{
	return input_active && mousebuttons_down[int(button)];
}

bool Input::GetMouseButtonOnce(MouseButton button)
{
	return input_active && mousebuttons_down[int(button)] && !prev_mousebuttons_down[int(button)];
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

void Input::SetPadVibration(int leftRumble, int rightRumble)
{
	if (gamepad)
		SDL_GameControllerRumble(gamepad, (Uint16)(std::clamp(leftRumble, 0, 1) * 0xFFFF), (Uint16)(std::clamp(rightRumble, 0, 1) * 0xFFFF), 250);
}

void Input::SetPadLightbarColor(float r, float g, float b)
{
	if (gamepad)
		SDL_GameControllerSetLED(gamepad, (Uint8)(r * 255.0f), (Uint8)(g * 255.0f), (Uint8)(b * 255.0f));
}

void Input::ResetPadLightbarColor()
{
	SetPadLightbarColor(0.0f, 0.0f, 1.0f);
}
