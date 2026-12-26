foreign class GamepadButton {
    /// @internal
    construct new(i) {}

    /// Bottom face button
    foreign static south
    /// Right face button
    foreign static east
    /// Left face button
    foreign static west
    /// Top face button
    foreign static north
    /// Left shoulder
    foreign static shoulderLeft
    /// Right shoulder
    foreign static shoulderRight
    /// Select
    foreign static select
    /// Start
    foreign static start
    /// Left stick click
    foreign static leftStickPress
    /// Right stick click
    foreign static rightStickPress
    /// D-pad up
    foreign static dPadUp
    /// D-pad right
    foreign static dPadRight
    /// D-pad down
    foreign static dPadDown
    /// D-pad left
    foreign static dPadLeft
}

/// @values
foreign class GamepadAxis {
    construct new(i) {}

    foreign static leftStickX
    foreign static leftStickY
    foreign static rightStickX
    foreign static rightStickY
    foreign static leftTrigger
    foreign static rightTrigger
}

/// @values
foreign class MouseButton {
    construct new(i) {}

    foreign static left
    foreign static right
    foreign static middle
}

/// @values
foreign class Key {
    construct new(i) {}

    foreign static right
    foreign static left
    foreign static down
    foreign static up
    foreign static space
    foreign static escape
    foreign static enter
    foreign static tab
    foreign static backspace
    foreign static backquote
    foreign static period
    foreign static digit0
    foreign static digit1
    foreign static digit2
    foreign static digit3
    foreign static digit4
    foreign static digit5
    foreign static digit6
    foreign static digit7
    foreign static digit8
    foreign static digit9

    foreign static a
    foreign static b
    foreign static c
    foreign static d
    foreign static e
    foreign static f
    foreign static g
    foreign static h
    foreign static i
    foreign static j
    foreign static k
    foreign static l
    foreign static m
    foreign static n
    foreign static o
    foreign static p
    foreign static q
    foreign static r
    foreign static s
    foreign static t
    foreign static u
    foreign static v
    foreign static w
    foreign static x
    foreign static y
    foreign static z

}

class Input {
    //! Gamepads
    // Each pad has a number (0 .. maxGamepads-1) that it keeps while connected; a pad plugged back
    // in gets its old number if it is still free. Sticks go -1..1 with up and right positive,
    // triggers 0..1, with no deadzone applied.
    /// How many pads can be connected at once, 8.
    foreign static maxGamepads
    /// How many pads are connected.
    foreign static gamepadCount
    /// Whether pad number `pad` is connected.
    foreign static isGamepadConnected(pad)
    /// The pad's name, or `""`.
    foreign static gamepadName(pad)
    /// `"xbox"`, `"playstation"`, `"nintendo"`, `"other"` or `"unknown"`, for button prompts.
    foreign static gamepadType(pad)
    /// True for the one frame in which the pad was plugged in (pads already plugged in count on the first frame).
    foreign static gamepadConnected(pad)
    /// True for the one frame in which the pad was unplugged.
    foreign static gamepadDisconnected(pad)

    /// Whether the button is held on that pad. `button` is a `GamepadButton` value.
    foreign static getButton(button, pad)
    /// Whether the button went down this frame on that pad.
    foreign static getButtonOnce(button, pad)
    /// A stick (-1 to 1, up and right positive) or trigger (0 to 1) on that pad. `axis` is a `GamepadAxis` value. No deadzone is applied.
    foreign static getAxis(axis, pad)
    /// The same on any pad: held or pressed on any of them; the axis furthest from zero.
    foreign static getButton(button)
    foreign static getButtonOnce(button)
    foreign static getAxis(axis)

    /// Runs the rumble motors (each 0 to 1) for `seconds`; a new call replaces the last.
    foreign static rumble(pad, low, high, seconds)
    /// Sets the light bar colour (0 to 1 each) on pads that have one (DualShock 4, DualSense).
    foreign static setPadLight(pad, r, g, b)

    //! Actions
    // Named actions from the project's input map, each triggered by keys, mouse buttons, pad
    // buttons or stick directions. Without a device they read every device at once (menus); with
    // one, only that device (a player's own: see Players).
    /// The devices: the keyboard and mouse, every device at once, and none (reads nothing). A pad is its number.
    static keyboardMouse { -1 }
    static anyDevice { -2 }
    static noDevice { -3 }
    /// Whether `device` is a player on another machine in a network game. On the host each remote player reads as a device of their own, fed with what their machine sends, so the per-device queries work the same for them.
    static isRemote(device) { device <= -16 && device > -24 }

    /// Held now.
    foreign static isActionPressed(action)
    foreign static isActionPressed(action, device)
    /// Went down this frame.
    foreign static isActionJustPressed(action)
    foreign static isActionJustPressed(action, device)
    /// Went up this frame.
    foreign static isActionJustReleased(action)
    foreign static isActionJustReleased(action, device)
    /// 0 to 1: keys and buttons are 0 or 1; sticks and triggers rise from the action's deadzone.
    foreign static getActionStrength(action)
    foreign static getActionStrength(action, device)
    /// `positive`'s strength minus `negative`'s, -1 to 1.
    foreign static getActionAxis(negative, positive)
    foreign static getActionAxis(negative, positive, device)
    /// A `Vec2` (x right, y up), at most length 1, with a round deadzone.
    foreign static getVector(left, right, down, up)
    foreign static getVector(left, right, down, up, device)
    /// The first device that just pressed it, or `Input.noDevice`.
    foreign static deviceThatJustPressed(action)
    /// What the device is pressing now as an event (`"key:W"`, `"button:SOUTH"`, `"axis:LEFT_X-"`), or `""`: for "press a key" rebinding screens.
    foreign static pressedEvent(device)

    //! Keyboard
    /// Whether the key is held down. `key` is a `Key` value.
    foreign static getKey(key)
    /// Whether the key went down this frame (held this frame, not the last).
    foreign static getKeyOnce(key)
    /// The text typed this frame, as the keyboard layout makes it (letters, digits, the numpad, symbols): for a text field. Backspace and Enter aren't in it; read them with `getKeyOnce`.
    foreign static text

    //! Mouse
    /// Whether mouse input is available.
    foreign static getMouse()
    /// Whether the button is held down. `button` is a `MouseButton` value.
    foreign static getMouseButton(button)
    /// Whether the button went down this frame.
    foreign static getMouseButtonOnce(button)
    /// The mouse's x position.
    foreign static getMouseX()
    /// The mouse's y position.
    foreign static getMouseY()

    //! Touch
    /// How many points are touching the screen.
    foreign static getNumTouches()
    /// The ID of the touch at `index`, or -1 if there isn't one. The index can change from frame to frame; the ID stays with the finger.
    foreign static getTouchId(index)
    /// The touch's x position, or 0 if there isn't one.
    foreign static getTouchX(index)
    /// The touch's y position, or 0 if there isn't one.
    foreign static getTouchY(index)
}

// The project's input map: its actions and the events that trigger them. Loaded from the asset the
// "Input Map" project setting names; scripts can change it (rebinding) and keep the changes.
// Events are text: "key:W", "key:LEFT_SHIFT", "mouse:LEFT", "button:SOUTH", "axis:LEFT_X-",
// "axis:TRIGGER_RIGHT+".
class InputMap {
    /// The asset it was loaded from.
    foreign static path
    /// Reads or writes an `.inputmap` asset.
    foreign static load(path)
    foreign static save(path)
    /// The actions' names.
    foreign static actions
    /// Whether the action exists; adds one (with a deadzone for sticks and triggers, 0.5 by default); removes one.
    foreign static hasAction(action)
    foreign static addAction(action)
    foreign static addAction(action, deadzone)
    foreign static removeAction(action)
    /// The action's deadzone, and changes it.
    foreign static deadzone(action)
    foreign static setDeadzone(action, deadzone)
    /// The action's events, as text.
    foreign static events(action)
    /// Adds an event; false if the text isn't one.
    foreign static addEvent(action, event)
    /// Removes one event, or all of them.
    foreign static removeEvent(action, event)
    foreign static clearEvents(action)
    /// Keeps the player's rebindings (actions that differ from the asset) for the next run.
    foreign static saveOverrides()
    /// Back to the asset's events, forgetting the kept rebindings.
    foreign static resetOverrides()
}

// Local players, one per input device: the keyboard and mouse is one player, each pad another.
// Players are numbered 0 .. max-1 and keep their number for the session.
class Players {
    /// Players in the game, and how many may join (the **Max Players** setting, 1 to 8).
    foreign static count
    foreign static max
    foreign static max=(n)
    /// Whether the player is in the game, their device, and whether their pad is unplugged (`device` is then `Input.noDevice`).
    foreign static isActive(player)
    foreign static device(player)
    foreign static isDeviceLost(player)
    /// The player using the device, or -1.
    foreign static playerForDevice(device)
    /// Adds a player for the device (or returns the one on it); -1 when full.
    foreign static join(device)
    /// Removes a player, or all of them.
    foreign static leave(player)
    foreign static leaveAll()
    /// While on, the join action on a free device adds a player. Whatever the setting, a free device pressing it takes over a player whose pad was unplugged.
    foreign static joining
    foreign static joining=(on)
    /// The join action, `"ui_accept"` unless changed.
    foreign static joinAction
    foreign static joinAction=(action)
    /// True for one frame.
    foreign static joined(player)
    foreign static left(player)
    foreign static deviceLost(player)
    foreign static deviceRestored(player)
    /// The active players as `Player` objects.
    static list {
        var out = []
        for (i in 0...max) if (isActive(i)) out.add(Player.new(i))
        return out
    }

    //! Network games
    // Every machine has the same player slots.
    /// The machine the player plays on (1 is the host, and every player offline), and whether that is this one.
    foreign static peer(player)
    foreign static isLocal(player)
    /// This machine's peer: 1 when hosting or offline.
    foreign static localPeer
    /// The device the player uses on their own machine (for a remote player, what their machine reported): keyboard and mouse or a pad, for prompts and aiming.
    foreign static ownerDevice(player)
    /// A named vector the game sets for a player on the player's own machine, each frame it changes, and that goes to the host with their input in a network game: what actions can't carry, such as where the mouse points in the world or a camera's yaw and pitch. `vector` is a `Vec3`, or `null` when the player has none by that name (not set, or not arrived yet). `setVector` takes a `Vec3` or a `Vec2` (kept as `Vec3.new(x, y, 0)`). Up to 16 names a player.
    static vector(player, name) { vector_(player, name) }
    static setVector(player, name, value) {
        // By class name: the math module can't be imported from here (it loads after this one).
        var kind = value == null ? null : value.type.name
        if (kind != "Vec2" && kind != "Vec3") Fiber.abort("Players.setVector takes a Vec3 or a Vec2.")
        if (!(name is String)) Fiber.abort("Players.setVector takes a name String.")
        setVector_(player, name, value.x, value.y, kind == "Vec2" ? 0 : value.z)
    }
    /// @internal
    foreign static vector_(player, name)
    /// @internal
    foreign static setVector_(player, name, x, y, z)
}

// One local player: the action queries read only their device.
class Player {
    /// The player with that number, as from `Players.list`.
    construct new(index) { _index = index }
    /// Its number, whether it is in the game, its device, and whether its pad is unplugged.
    index { _index }
    isActive { Players.isActive(_index) }
    device { Players.device(_index) }
    isDeviceLost { Players.isDeviceLost(_index) }
    /// The machine the player plays on in a network game (1 is the host, and every player offline).
    peer { Players.peer(_index) }
    /// Whether the player plays on this machine.
    isLocal { Players.isLocal(_index) }
    /// The device the player uses on their own machine (for a remote player, what their machine reported).
    ownerDevice { Players.ownerDevice(_index) }
    /// A named vector set on the player's own machine and sent to the host (see `Players.vector`).
    vector(name) { Players.vector(_index, name) }
    setVector(name, value) { Players.setVector(_index, name, value) }
    /// Which kind of device the player has on their own machine (aim with the mouse or a stick).
    usesKeyboardMouse { ownerDevice == Input.keyboardMouse }
    usesGamepad { ownerDevice >= 0 }

    /// The action queries, on this player's device only.
    isActionPressed(action) { Input.isActionPressed(action, device) }
    isActionJustPressed(action) { Input.isActionJustPressed(action, device) }
    isActionJustReleased(action) { Input.isActionJustReleased(action, device) }
    getActionStrength(action) { Input.getActionStrength(action, device) }
    getActionAxis(negative, positive) { Input.getActionAxis(negative, positive, device) }
    getVector(left, right, down, up) { Input.getVector(left, right, down, up, device) }

    /// On the player's pad; nothing for the keyboard player.
    rumble(low, high, seconds) {
        if (device >= 0) Input.rumble(device, low, high, seconds)
    }
    setPadLight(r, g, b) {
        if (device >= 0) Input.setPadLight(device, r, g, b)
    }

    /// The same player.
    ==(other) { other is Player && other.index == _index }
    !=(other) { !(this == other) }
    toString { "Player %(_index + 1)" }
}

class Screen {
    /// Width in pixels.
    foreign static width
    /// Height in pixels.
    foreign static height
    /// Closes the game (in the editor, stops playing).
    foreign static quit()
    /// Waits for the display's refresh before each frame (on by default).
    foreign static vsync=(on)
    /// Fills the screen (borderless, at the desktop's resolution) or plays in a window. Ignored in the editor, which keeps the game in its Game panel; there `fullscreen` reads false.
    foreign static fullscreen
    foreign static fullscreen=(on)
    /// The mouse cursor while the game runs: `"visible"` (the system's arrow, the default), `"hidden"` (the game draws its own), `"locked"` (hidden, and the mouse never runs out of room: mouse look) or `"confined"` (shown, kept inside the window). In the editor's Game panel it applies while the game has the mouse, and `"locked"` acts like `"hidden"`.
    foreign static cursor
    foreign static cursor=(mode)
}
