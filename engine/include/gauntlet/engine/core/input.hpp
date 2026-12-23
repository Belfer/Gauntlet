#pragma once

#include "gauntlet/engine/core/type.hpp"
#include "gauntlet/engine/containers/string.hpp"


/// <summary>
/// An enum listing all possible gamepad buttons with digital input values.
/// The numbers are the engine's own; the SDL2 backend maps its controller buttons onto them.
/// </summary>
ENUM(GamepadButton,
	BUTTON_SOUTH = 0,
	BUTTON_EAST = 1,
	BUTTON_WEST = 2,
	BUTTON_NORTH = 3,

	SHOULDER_LEFT = 4,
	SHOULDER_RIGHT = 5,

	BUTTON_SELECT = 6,
	BUTTON_START = 7,

	// Button 8 is not used

	STICK_LEFT = 9,
	STICK_RIGHT = 10,

	DPAD_UP = 11,
	DPAD_RIGHT = 12,
	DPAD_DOWN = 13,
	DPAD_LEFT = 14
);

/// <summary>
/// An enum listing all possible gamepad axes with analog input values.
/// The numbers are the engine's own; the SDL2 backend maps its controller buttons onto them.
/// </summary>
ENUM(GamepadAxis,
	/// Represents the horizontal axis of the left gamepad stick, with an analog input value between -1 (left) and 1 (right).
	STICK_LEFT_X = 0,
	/// Represents the vertical axis of the left gamepad stick, with an analog input value between -1 (down) and 1 (up).
	STICK_LEFT_Y = 1,
	/// Represents the horizontal axis of the right gamepad stick, with an analog input value between -1 (left) and 1 (right).
	STICK_RIGHT_X = 2,
	/// Represents the vertical axis of the right gamepad stick, with an analog input value between -1 (down) and 1 (up).
	STICK_RIGHT_Y = 3,
	/// Represents the left trigger of a gamepad, with an analog input value between 0 (not pressed) and 1 (fully pressed).
	TRIGGER_LEFT = 4,
	/// Represents the right trigger of a gamepad, with an analog input value between 0 (not pressed) and 1 (fully pressed).
	TRIGGER_RIGHT = 5
);

ENUM(MouseButton,
	MOUSE_BUTTON_LEFT = 0,
	MOUSE_BUTTON_RIGHT = 1,
	MOUSE_BUTTON_MIDDLE = 2
);

// Key codes (numbered like GLFW's, which scripts already use). The SDL2 backend maps
// physical keys onto them, so they keep their US-layout position on any layout.
ENUM(Key,
	RIGHT = 262,
	LEFT = 263,
	DOWN = 264,
	UP = 265,
	SPACE = 32,
	ESCAPE = 256,
	ENTER = 257,
	TAB = 258,
	BACKSPACE = 259,
	GRAVE_ACCENT = 96,

	DIGIT_0 = 48,
	DIGIT_1 = 49,
	DIGIT_2 = 50,
	DIGIT_3 = 51,
	DIGIT_4 = 52,
	DIGIT_5 = 53,
	DIGIT_6 = 54,
	DIGIT_7 = 55,
	DIGIT_8 = 56,
	DIGIT_9 = 57,

	A = 65,
	B = 66,
	C = 67,
	D = 68,
	E = 69,
	F = 70,
	G = 71,
	H = 72,
	I = 73,
	J = 74,
	K = 75,
	L = 76,
	M = 77,
	N = 78,
	O = 79,
	P = 80,
	Q = 81,
	R = 82,
	S = 83,
	T = 84,
	U = 85,
	V = 86,
	W = 87,
	X = 88,
	Y = 89,
	Z = 90,

	APOSTROPHE = 39,
	COMMA = 44,
	MINUS = 45,
	PERIOD = 46,
	SLASH = 47,
	SEMICOLON = 59,
	EQUAL = 61,
	LEFT_BRACKET = 91,
	BACKSLASH = 92,
	RIGHT_BRACKET = 93,

	INSERT = 260,
	DEL = 261, // not DELETE: windows.h defines that
	PAGE_UP = 266,
	PAGE_DOWN = 267,
	HOME = 268,
	END = 269,
	CAPS_LOCK = 280,

	F1 = 290,
	F2 = 291,
	F3 = 292,
	F4 = 293,
	F5 = 294,
	F6 = 295,
	F7 = 296,
	F8 = 297,
	F9 = 298,
	F10 = 299,
	F11 = 300,
	F12 = 301,

	KP_0 = 320,
	KP_1 = 321,
	KP_2 = 322,
	KP_3 = 323,
	KP_4 = 324,
	KP_5 = 325,
	KP_6 = 326,
	KP_7 = 327,
	KP_8 = 328,
	KP_9 = 329,
	KP_DECIMAL = 330,
	KP_DIVIDE = 331,
	KP_MULTIPLY = 332,
	KP_SUBTRACT = 333,
	KP_ADD = 334,
	KP_ENTER = 335,

	LEFT_SHIFT = 340,
	LEFT_CONTROL = 341,
	LEFT_ALT = 342,
	RIGHT_SHIFT = 344,
	RIGHT_CONTROL = 345,
	RIGHT_ALT = 346
);

// The kind of pad, for button prompts and colours (SDL's guess from the device).
ENUM(GamepadType,
	UNKNOWN = 0,
	XBOX = 1,
	PLAYSTATION = 2,
	NINTENDO = 3,
	OTHER = 4
);

class Input
{
public:
	// --- Gamepads ---
	// Up to MAX_GAMEPADS pads, each in a numbered slot (0..7) that it keeps while connected. A pad
	// that comes back after being unplugged gets its old slot again if that slot is still free.
	// SDL's controller database is built in (see engine/extern/SDL_GameControllerDB); a
	// gamecontrollerdb.txt next to the executable adds mappings on top.
	static constexpr int MAX_GAMEPADS = 8;

	static int GetGamepadCount();                 // connected pads
	static bool IsGamepadConnected(int pad);
	static const char* GetGamepadName(int pad);   // "" if none
	static GamepadType GetGamepadType(int pad);
	// True for the one frame in which a pad was plugged in or unplugged (pads connected at
	// start-up count as plugged in on the first frame).
	static bool GamepadConnectedThisFrame(int pad);
	static bool GamepadDisconnectedThisFrame(int pad);

	// One pad. Sticks go -1..1 with up and right positive, triggers 0..1. No deadzone is applied
	// here; the input map applies each action's own.
	static float GetPadAxis(GamepadAxis axis, int pad);
	static bool GetPadButton(GamepadButton button, int pad);
	static bool GetPadButtonOnce(GamepadButton button, int pad);

	// Any pad: the axis value furthest from zero, a button held or just pressed on any of them.
	static float GetAxis(GamepadAxis axis);
	static bool GetButton(GamepadButton button);
	static bool GetButtonOnce(GamepadButton button);

	// Rumble: each motor 0..1, for the given seconds (a new call replaces the old one).
	static void RumblePad(int pad, float low, float high, float seconds);
	// The light bar of pads that have one (DualShock 4, DualSense), r, g and b 0..1.
	static void SetPadLight(int pad, float r, float g, float b);

	// --- Keyboard and mouse ---

	/// <summary>
	/// Checks and returns whether a given keyboard key is currently being held down.
	/// </summary>
	/// <param name="key">The keycode of the key to check.</param>
	/// <returns>true if the given key is being held down; false otherwise.</returns>
	static bool GetKey(Key key);

	/// <summary>
	/// Checks and returns whether a given keyboard key is being pressed in the current frame without having been pressed in the previous frame.
	/// </summary>
	/// <param name="key">The keycode of the key to check.</param>
	/// <returns>true if the given key is being pressed in this frame and not in the previous; false otherwise.</returns>
	static bool GetKeyOnce(Key key);

	// The text typed this frame, in UTF-8: what the keyboard layout makes of the keys (letters,
	// digits, the numpad, symbols), for a text field. Backspace and Enter aren't in it.
	static const String& GetText();

	/// <summary>
	/// Checks and returns whether mouse input is currently available.
	/// </summary>
	static bool GetMouse();

	/// <summary>
	/// Checks and returns whether a given mouse button is currently being held down.
	/// </summary>
	/// <param name="button">The keycode of the mouse button to check.</param>
	/// <returns>true if the given button is being held down; false otherwise.</returns>
	static bool GetMouseButton(MouseButton button);

	/// <summary>
	/// Checks and returns whether a given mouse button is being pressed in the current frame without having been pressed in the previous frame.
	/// </summary>
	/// <param name="button">The keycode of the mouse button to check.</param>
	/// <returns>true if the given button is being pressed in this frame and not in the previous; false otherwise.</returns>
	static bool GetMouseButtonOnce(MouseButton button);

	/// <summary>
	/// Gets the current X coordinate of the mouse position in game coordinates.
	/// </summary>
	static float GetMouseX();

	/// <summary>
	/// Gets the current Y coordinate of the mouse position in game coordinates.
	/// </summary>
	static float GetMouseY();

	/// <summary>
	/// Gets the current numbers of point where the touchscreen is being touched.
	/// </summary>
	static int GetNumTouches();

	/// <summary>
	/// Gets the unique ID corresponding to a touch array index, or -1 if that touch does not exist.
	/// This can be used to track touches of the same finger across multiple frames.
	/// The array index may change per frame, but the ID will not.
	/// </summary>
	/// <param name="index">The array index of the touch point to check.</param>
	static int GetTouchId(int index);

	/// <summary>
	/// Gets the current X coordinate (in game coordinates) of the touch position at the given array index.
	/// Returns 0.0 if the given touch does not exist.
	/// </summary>
	/// <param name="index">The array index of the touch point to check.</param>
	static float GetTouchX(int index);

	/// <summary>
	/// Gets the current Y coordinate (in game coordinates) of the touch position at the given array index.
	/// Returns 0.0 if the given touch does not exist.
	/// </summary>
	/// <param name="index">The array index of the touch point to check.</param>
	static float GetTouchY(int index);

	/// The editor's Game panel: mouse positions are reported relative to (x, y), and while
	/// active is false (the panel is not focused) keys, buttons and the gamepad read as released.
	static void SetViewport(float x, float y, bool active);
	static void ClearViewport();
	// The editor's own tools (binding a key in the Input Map inspector) read input even while the
	// Game panel isn't focused.
	static void SetReadUnfocused(bool on);

private:
	friend class Runtime;
	friend class Window;

	static void Initialize(void* device);
	static void Shutdown(void* device);
	static void Poll();
	static void HandleEvent(const void* event); // an SDL_Event, from Window::PollEvents
};