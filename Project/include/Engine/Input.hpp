#pragma once

namespace Engine
{
	/// <summary>
	/// An enum listing all possible gamepad buttons with digital input values.
	/// This is the same numbering as in GLFW input, so a GLFW-based implementation can use it directly without any further mapping.
	/// </summary>
	enum struct GamepadButton
	{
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
	};

	/// <summary>
	/// An enum listing all possible gamepad axes with analog input values.
	/// This is the same numbering as in GLFW input, so a GLFW-based implementation can use it directly without any further mapping.
	/// </summary>
	enum struct GamepadAxis
	{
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
	};

	enum struct MouseButton {

		MOUSE_BUTTON_LEFT = 0,
		MOUSE_BUTTON_RIGHT = 1,
		MOUSE_BUTTON_MIDDLE = 2
	};

	class Input
	{
	public:
		/// <summary>
		/// Returns the current floating-point value of a given gamepad axis.
		/// </summary>
		/// <param name="button">The ID of the axis to check.</param>
		/// <returns>The current value of the given axis. For the possible ranges per axis, see the documentation of xs::input::gamepad_axis.</returns>
		float GetAxis(gamepad_axis axis);

		/// <summary>
		/// Checks and returns whether a given gamepad button is currently being held down.
		/// </summary>
		/// <param name="button">The ID of the button to check.</param>
		/// <returns>true if the given button is being held down; false otherwise.</returns>
		bool GetButton(gamepad_button button);

		/// <summary>
		/// Checks and returns whether a given gamepad button is being pressed in the current frame without having been pressed in the previous frame.
		/// </summary>
		/// <param name="button">The ID of the button to check.</param>
		/// <returns>true if the given button is being pressed in this frame and not in the previous; false otherwise.</returns>
		bool GetButtonOnce(gamepad_button button);

		/// <summary>
		/// Checks and returns whether a given keyboard key is currently being held down.
		/// </summary>
		/// <param name="key">The keycode of the key to check.</param>
		/// <returns>true if the given key is being held down; false otherwise.</returns>
		bool GetKey(int key);

		/// <summary>
		/// Checks and returns whether a given keyboard key is being pressed in the current frame without having been pressed in the previous frame.
		/// </summary>
		/// <param name="key">The keycode of the key to check.</param>
		/// <returns>true if the given key is being pressed in this frame and not in the previous; false otherwise.</returns>
		bool GetKeyOnce(int key);

		/// <summary>
		/// Checks and returns whether mouse input is currently available.
		/// </summary>
		bool GetMouse();

		/// <summary>
		/// Checks and returns whether a given mouse button is currently being held down.
		/// </summary>
		/// <param name="button">The keycode of the mouse button to check.</param>
		/// <returns>true if the given button is being held down; false otherwise.</returns>
		bool GetMouseButton(mouse_button button);

		/// <summary>
		/// Checks and returns whether a given mouse button is being pressed in the current frame without having been pressed in the previous frame.
		/// </summary>
		/// <param name="button">The keycode of the mouse button to check.</param>
		/// <returns>true if the given button is being pressed in this frame and not in the previous; false otherwise.</returns>
		bool GetMouseButtonOnce(mouse_button button);

		/// <summary>
		/// Gets the current X coordinate of the mouse position in game coordinates.
		/// </summary>
		float GetMouseX();

		/// <summary>
		/// Gets the current Y coordinate of the mouse position in game coordinates.
		/// </summary>
		float GetMouseY();

		/// <summary>
		/// Gets the current numbers of point where the touchscreen is being touched.
		/// </summary>
		int GetNumTouches();

		/// <summary>
		/// Gets the unique ID corresponding to a touch array index, or -1 if that touch does not exist.
		/// This can be used to track touches of the same finger across multiple frames.
		/// The array index may change per frame, but the ID will not.
		/// </summary>
		/// <param name="index">The array index of the touch point to check.</param>
		int GetTouchId(int index);

		/// <summary>
		/// Gets the current X coordinate (in game coordinates) of the touch position at the given array index.
		/// Returns 0.0 if the given touch does not exist.
		/// </summary>
		/// <param name="index">The array index of the touch point to check.</param>
		float GetTouchX(int index);

		/// <summary>
		/// Gets the current Y coordinate (in game coordinates) of the touch position at the given array index.
		/// Returns 0.0 if the given touch does not exist.
		/// </summary>
		/// <param name="index">The array index of the touch point to check.</param>
		float GetTouchY(int index);

		/// <summary>
		/// Turns on vibration for the left and right motor if the used controller supports this
		/// </summary>
		/// <param name="lightRumble">Value between 0 (off) and 1 (max rotation) for the left motor</param>
		/// <param name="heavyRumble">Value between 0 (off) and 1 (max rotation) for the right motor</param>
		void SetGamepadVibration(int leftRumble, int rightRumble);

		/// <summary>
		/// Sets the color value for the lightbar on Dualshock controllers (4 and up)
		/// <para> Currently only implemented for the PS5 and dualshock 4+ controllers</para>
		/// </summary>
		/// <param name="red, green, blue"> The new coulour values in RGB format ranging between 0 and 255</param>
		void SetLightbarColor(float red, float green, float blue);

		/// <summary>
		/// Turns off the light bar
		/// <para> Currently only implemented for the PS5 and dualshock 4+ controllers</para> 
		/// </summary>
		void ResetLightbar();
	};
}
