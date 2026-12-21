#include "gauntlet/engine/core/input.hpp"

#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/guard.hpp"
#include "gauntlet/engine/core/profiler.hpp"

#include <GLFW/glfw3.h>

static GLFWgamepadstate gamepad_state;
static GLFWgamepadstate prev_gamepad_state;

static constexpr int nr_keys = 350;
static bool keys_down[nr_keys];
static bool prev_keys_down[nr_keys];
// State as the callbacks last reported it, and whether a press arrived since the last Poll.
// Poll reads both, so a press and release within one frame still shows as down for one frame.
static bool keys_latest[nr_keys];
static bool keys_pressed_latch[nr_keys];

static constexpr int nr_mousebuttons = 8;
static bool mousebuttons_down[nr_mousebuttons];
static bool prev_mousebuttons_down[nr_mousebuttons];
static bool mousebuttons_latest[nr_mousebuttons];
static bool mousebuttons_pressed_latch[nr_mousebuttons];

static float mousepos[2];
static bool gamepad_connected;

static float viewport_origin[2] = { 0.0f, 0.0f };
static bool input_active = true;

void joystick_callback(int joy, int event) {}
void cursor_position_callback(GLFWwindow* window, double xpos, double ypos)
{
	// get the screen-to-game scaling parameters
	//const auto& screen_to_game = xs::configuration::get_scale_to_game(xs::device::get_width(), xs::device::get_height());

	// translate the mouse position to game coordinates
	//xs::configuration::scale_to_game(static_cast<int>(xpos), static_cast<int>(ypos), screen_to_game, mousepos[0], mousepos[1]);

	mousepos[0] = (float)xpos;
	mousepos[1] = (float)ypos;
}

void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
	// GLFW reports some keys (media keys etc.) as GLFW_KEY_UNKNOWN (-1).
	if (key < 0 || key >= nr_keys)
		return;

	if (action == GLFW_PRESS)
	{
		keys_latest[key] = true;
		keys_pressed_latch[key] = true;
	}
	else if (action == GLFW_RELEASE)
		keys_latest[key] = false;
}

void mousebutton_callback(GLFWwindow* window, int button, int action, int mods)
{
	if (button < 0 || button >= nr_mousebuttons)
		return;

	if (action == GLFW_PRESS)
	{
		mousebuttons_latest[button] = true;
		mousebuttons_pressed_latch[button] = true;
	}
	else if (action == GLFW_RELEASE)
		mousebuttons_latest[button] = false;
}

void window_focus_callback(GLFWwindow* window, int focused)
{
	// Releases that happen while another window has focus never reach us, so drop everything
	// held when focus leaves; otherwise a key let go after alt-tabbing away stays down.
	if (focused)
		return;
	for (int i = 0; i < nr_keys; ++i)
		keys_latest[i] = false;
	for (int i = 0; i < nr_mousebuttons; ++i)
		mousebuttons_latest[i] = false;
}

void Input::Initialize(void* device)
{
	GLFWwindow* glfwWindow = (GLFWwindow*)device;
	glfwSetJoystickCallback(joystick_callback);
	glfwSetCursorPosCallback(glfwWindow, cursor_position_callback);
	glfwSetKeyCallback(glfwWindow, key_callback);
	glfwSetMouseButtonCallback(glfwWindow, mousebutton_callback);
	glfwSetWindowFocusCallback(glfwWindow, window_focus_callback);

	Poll();
}

void Input::Shutdown(void* device)
{
	GLFWwindow* glfwWindow = (GLFWwindow*)device;
	glfwSetJoystickCallback(NULL);
	glfwSetCursorPosCallback(glfwWindow, NULL);
}

void Input::Poll()
{
	PROFILE_FUNCTION_IN(ProfileCategory::INPUT);
	for (int i = 0; i < nr_keys; ++i)
	{
		prev_keys_down[i] = keys_down[i];
		keys_down[i] = keys_latest[i] || keys_pressed_latch[i];
		keys_pressed_latch[i] = false;
	}

	for (int i = 0; i < nr_mousebuttons; ++i)
	{
		prev_mousebuttons_down[i] = mousebuttons_down[i];
		mousebuttons_down[i] = mousebuttons_latest[i] || mousebuttons_pressed_latch[i];
		mousebuttons_pressed_latch[i] = false;
	}

	prev_gamepad_state = gamepad_state;

	if (glfwJoystickPresent(0) && glfwJoystickIsGamepad(0))
		gamepad_connected = glfwGetGamepadState(0, &gamepad_state);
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
	if (!gamepad_connected || !input_active) return 0.0;

	int axis_id = int(axis);
	GAUNTLET_ENSURE(axis_id >= 0 && axis_id <= GLFW_GAMEPAD_AXIS_LAST);
	return static_cast<float>(gamepad_state.axes[axis_id]);
}

bool Input::GetButton(GamepadButton button)
{
	if (!gamepad_connected || !input_active) return false;

	int button_id = int(button);
	GAUNTLET_ENSURE(button_id >= 0 && button_id <= GLFW_GAMEPAD_BUTTON_LAST);
	return static_cast<bool>(gamepad_state.buttons[button_id]);
}

bool Input::GetButtonOnce(GamepadButton button)
{
	if (!gamepad_connected || !input_active) return false;

	int button_id = int(button);
	GAUNTLET_ENSURE(button_id >= 0 && button_id <= GLFW_GAMEPAD_BUTTON_LAST);
	return
		!static_cast<bool>(prev_gamepad_state.buttons[button_id]) &&
		static_cast<bool>(gamepad_state.buttons[button_id]);
}

bool Input::GetKey(Key key)
{
	GAUNTLET_ENSURE(key >= GLFW_KEY_SPACE && key <= GLFW_KEY_LAST);
	return input_active && keys_down[key];
}

bool Input::GetKeyOnce(Key key)
{
	GAUNTLET_ENSURE(key >= GLFW_KEY_SPACE && key <= GLFW_KEY_LAST);
	return input_active && keys_down[key] && !prev_keys_down[key];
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
	return static_cast<float>(mousepos[0] - viewport_origin[0]);
}

float Input::GetMouseY()
{
	return static_cast<float>(mousepos[1] - viewport_origin[1]);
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
	// Unimplemented on the PC
}

void Input::SetPadLightbarColor(float r, float g, float b)
{
	// Unimplemented on the PC (specific dualshock 5 controller mechanic)
}

void Input::ResetPadLightbarColor()
{
	// Unimplemented on the PC (specific dualshock 5 controller mechanic)
}