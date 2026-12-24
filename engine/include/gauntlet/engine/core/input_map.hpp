#pragma once

#include "gauntlet/engine/core/type.hpp"
#include "gauntlet/engine/core/math.hpp"
#include "gauntlet/engine/containers/string.hpp"
#include "gauntlet/engine/containers/list.hpp"

#include <functional>

// Input devices, as the input map and players see them: keyboard and mouse together are one
// device, each gamepad (0 .. Input::MAX_GAMEPADS-1) is another.
namespace InputDevice
{
	constexpr int KEYBOARD_MOUSE = -1;
	constexpr int ANY = -2;   // queries: any device
	constexpr int NONE = -3;  // e.g. a player whose pad was unplugged
	// A player on another machine (networking) in player slot s reads as device REMOTE - s
	// (-16 .. -23): what their machine sent, through the same queries as any device.
	constexpr int REMOTE = -16;
	constexpr int Remote(int slot) { return REMOTE - slot; }
	constexpr bool IsRemote(int device) { return device <= REMOTE && device > REMOTE - 8; }
	constexpr int RemoteSlot(int device) { return REMOTE - device; }
	constexpr int COUNT = 1 + 8; // keyboard+mouse and the pads (Input::MAX_GAMEPADS)
}

// One thing that triggers an action, written as text in .inputmap assets and in scripts:
//   "key:W"  "key:LEFT_SHIFT"         a keyboard key (Key's names)
//   "mouse:LEFT"                      a mouse button (LEFT, RIGHT, MIDDLE)
//   "button:SOUTH"                    a gamepad button (SOUTH, EAST, WEST, NORTH, SHOULDER_LEFT,
//                                     SHOULDER_RIGHT, SELECT, START, STICK_LEFT, STICK_RIGHT,
//                                     DPAD_UP, DPAD_RIGHT, DPAD_DOWN, DPAD_LEFT)
//   "axis:LEFT_X-"  "axis:TRIGGER_RIGHT+"  one direction of a stick or trigger (LEFT_X, LEFT_Y,
//                                     RIGHT_X, RIGHT_Y, TRIGGER_LEFT, TRIGGER_RIGHT; up and right
//                                     are +)
struct InputEvent
{
	enum class Type : u8 { KEY, MOUSE_BUTTON, GAMEPAD_BUTTON, GAMEPAD_AXIS };

	Type type = Type::KEY;
	i32 code = 0;         // Key, MouseButton, GamepadButton or GamepadAxis value
	i32 direction = 1;    // axes: +1 or -1

	bool operator ==(const InputEvent& o) const { return type == o.type && code == o.code && direction == o.direction; }

	static bool Parse(const String& text, InputEvent& out);
	String ToString() const;
	// For people: "W", "Left mouse", "South button (A / Cross)", "Left stick left".
	String Describe() const;
	bool IsGamepad() const { return type == Type::GAMEPAD_BUTTON || type == Type::GAMEPAD_AXIS; }
};

struct InputAction
{
	String name;
	f32 deadzone = 0.2f;
	List<InputEvent> events;
};

// Named actions and the events that trigger them, like Godot's InputMap and Input.is_action_*.
// The map is an asset (.inputmap, JSON) that the "Input Map" project setting points at:
//
//   {
//     "actions": {
//       "move_left": { "deadzone": 0.2, "events": [ "key:A", "key:LEFT", "axis:LEFT_X-" ] },
//       "attack":    { "events": [ "mouse:LEFT", "axis:TRIGGER_RIGHT+" ] }
//     }
//   }
//
// Every query takes a device: one pad, the keyboard and mouse, or ANY (every device at once, for
// menus). Each local player reads their own device, so the same map serves every player.
//
// Strengths go 0..1: a key or button is 0 or 1; a stick or trigger direction is 0 up to the
// action's deadzone and rises to 1 past it. An action is pressed when its strength is above 0.
class InputMap
{
public:
	// --- The map ---

	// Replaces the actions with an asset's, then applies the player's saved rebindings on top.
	static bool Load(const String& path);
	static bool Save(const String& path);   // the actions as they are now (the editor)
	static const String& GetPath();
	static bool LoadFromString(const String& json);
	static String SaveToString();
	// An .inputmap's text and its actions, either way, without touching the loaded map (the editor).
	static bool ParseJson(const String& json, List<InputAction>& actions);
	static String ToJson(const List<InputAction>& actions);
	static void Clear();

	static const List<InputAction>& GetActions();
	static bool HasAction(const String& action);
	static void AddAction(const String& action, f32 deadzone = 0.2f);
	static void RemoveAction(const String& action);
	static f32 GetDeadzone(const String& action);
	static void SetDeadzone(const String& action, f32 deadzone);
	static List<String> GetEvents(const String& action);
	static bool AddEvent(const String& action, const String& event);   // false if the text isn't an event
	static void RemoveEvent(const String& action, const String& event);
	static void ClearEvents(const String& action);

	// Rebinding: the actions whose events differ from the asset are stored with the player's
	// settings ("Input Overrides"), and come back on the next Load.
	static void SaveOverrides();
	static void ResetOverrides();          // back to the asset's events, and forgets the saved ones

	// The event a device is producing right now (a key, button, or a stick pushed past halfway),
	// as text, or "": for "press a key to bind it" screens.
	static String GetPressedEvent(int device);

	// --- Queries (Godot's Input.is_action_pressed and friends) ---

	static bool IsActionPressed(const String& action, int device = InputDevice::ANY);
	static bool IsActionJustPressed(const String& action, int device = InputDevice::ANY);
	static bool IsActionJustReleased(const String& action, int device = InputDevice::ANY);
	static f32 GetActionStrength(const String& action, int device = InputDevice::ANY);
	// positive's strength minus negative's: -1..1.
	static f32 GetAxis(const String& negative, const String& positive, int device = InputDevice::ANY);
	// Four actions as a 2D vector (x right, y up), at most length 1, with a round deadzone (the
	// four actions' average), like Godot's Input.get_vector.
	static Vec2 GetVector(const String& left, const String& right, const String& down, const String& up, int device = InputDevice::ANY);
	// The first device that just pressed the action this frame (keyboard and mouse first, then
	// the pads in order), or InputDevice::NONE.
	static int GetDeviceThatJustPressed(const String& action);

	// Reads the "Input Map" and "Max Players" project settings, loads that map, and starts with no
	// players and joining off. At start-up, and in the editor each time play starts.
	static void LoadProject();

	// Called by Input::Poll once the devices are read.
	static void Update();

	// --- Remote players (networking) ---
	// What a remote player's machine sent, by action index (GetActions' order): each action's
	// strength, and which went down since the last UpdateRemote (so a tap shorter than a frame
	// still shows). UpdateRemote turns it into the player's pressed / just pressed states.
	static void SetRemoteInput(int slot, const List<f32>& strengths, const List<u8>& pressedSince);
	static void UpdateRemote();
	static void ClearRemote(int slot);
};

// Local players, one per input device: keyboard and mouse is one player, each pad another. A
// player keeps their slot (0 .. max-1) for the whole session; slots of players who left are
// reused by the next one to join.
class Players
{
public:
	static constexpr int MAX_PLAYERS = 8;

	static int GetMax();                 // the "Max Players" project setting, 1..8
	static void SetMax(int max);
	static int GetCount();
	static bool IsActive(int player);
	static int GetDevice(int player);    // InputDevice::NONE while the player's pad is unplugged
	static bool IsDeviceLost(int player);
	static int FindByDevice(int device); // the player using the device, or -1

	// Adds a player on the device (or returns the one already on it); -1 when full.
	static int Join(int device);
	static void Leave(int player);
	static void LeaveAll();

	// While joining is on, pressing the join action ("ui_accept" by default) on a device no
	// player uses adds a player for it. Whatever the setting, a free device pressing it takes
	// over the first player whose pad was unplugged.
	static bool IsJoining();
	static void SetJoining(bool joining);
	static const String& GetJoinAction();
	static void SetJoinAction(const String& action);

	// True for one frame.
	static bool JoinedThisFrame(int player);
	static bool LeftThisFrame(int player);
	static bool DeviceLostThisFrame(int player);
	static bool DeviceRestoredThisFrame(int player);   // the pad came back, or another device took over

	// --- Networking (see modules/network.hpp) ---
	// Offline every player is local and belongs to peer 1. In a network game the host decides
	// which slot is whose, and every machine has the same slots: a player of another machine has
	// a remote device here (InputDevice::Remote(slot)), which reads what their machine sends.

	static u32 GetPeer(int player);      // the machine the player plays on (1: the host), 0 if inactive
	static bool IsLocal(int player);     // active, and plays on this machine
	static u32 GetLocalPeer();
	static void SetLocalPeer(u32 peer);  // also moves this machine's players to it

	// The device the player uses on their own machine: for a remote player, the one their
	// machine reported (keyboard and mouse or a pad: for prompts and aiming); for a local one, GetDevice.
	static int GetOwnerDevice(int player);
	// Named vectors the game sets on the player's machine each frame, sent to the host with their
	// input: what actions can't carry, such as where the mouse points in the world, or a camera's
	// yaw and pitch. Offline they are simply kept. Find is false for a name the player has no
	// value for (never set, or not arrived yet). Up to MAX_VECTORS names per player.
	static constexpr int MAX_VECTORS = 16;
	static bool FindVector(int player, const String& name, Vec3& out);
	static void SetVector(int player, const String& name, const Vec3& value);
	// Every vector the player has, in the order they were first set.
	static const List<std::pair<String, Vec3>>& GetVectors(int player);

	// Puts a player in a slot as the roster says (the joined/left flags follow), or takes them out.
	static void Assign(int player, int device, u32 peer, int ownerDevice);
	static void Remove(int player);

	// While a network game runs, joins and leaves go through these first. A hook that returns
	// true took care of it (a client asks the host and waits for the roster), and Join returns -1.
	using JoinHook = std::function<bool(int device)>;
	using LeaveHook = std::function<bool(int player)>;
	static void SetNetworkHooks(JoinHook join, LeaveHook leave);

	// Called by Input::Poll after the input map.
	static void Update();
};
