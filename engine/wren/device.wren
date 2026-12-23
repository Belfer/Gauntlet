foreign class GamepadButton {
    construct new(i) {}

    foreign static south
    foreign static east
    foreign static west
    foreign static north
    foreign static shoulderLeft
    foreign static shoulderRight
    foreign static select
    foreign static start
    foreign static leftStickPress
    foreign static rightStickPress
    foreign static dPadUp
    foreign static dPadRight
    foreign static dPadDown
    foreign static dPadLeft
}

foreign class GamepadAxis {
    construct new(i) {}

    foreign static leftStickX
    foreign static leftStickY
    foreign static rightStickX
    foreign static rightStickY
    foreign static leftTrigger
    foreign static rightTrigger
}

foreign class MouseButton {
    construct new(i) {}

    foreign static left
    foreign static right
    foreign static middle
}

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
    foreign static backquote // ` (opens consoles)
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

    // TODO: add more keys
}

class Input {
    // --- Gamepads ---
    // Each pad has a number (0 .. maxGamepads-1) that it keeps while connected; a pad plugged back
    // in gets its old number if it is still free. Sticks go -1..1 with up and right positive,
    // triggers 0..1, with no deadzone applied.
    foreign static maxGamepads
    foreign static gamepadCount
    foreign static isGamepadConnected(pad)
    // The pad's name, "" if none.
    foreign static gamepadName(pad)
    // "xbox", "playstation", "nintendo", "other" or "unknown", for button prompts.
    foreign static gamepadType(pad)
    // True for the one frame in which the pad was plugged in or unplugged.
    foreign static gamepadConnected(pad)
    foreign static gamepadDisconnected(pad)

    // Any pad: the axis furthest from zero, a button held or just pressed on any of them.
    foreign static getAxis(axis)
    foreign static getButton(button)
    foreign static getButtonOnce(button)
    // One pad.
    foreign static getAxis(axis, pad)
    foreign static getButton(button, pad)
    foreign static getButtonOnce(button, pad)

    // Each motor 0..1 for the given seconds; a new call replaces the last.
    foreign static rumble(pad, low, high, seconds)
    // The light bar of pads that have one (DualShock 4, DualSense), r, g and b 0..1.
    foreign static setPadLight(pad, r, g, b)

    // --- Actions (the input map) ---
    // Like Godot's Input.is_action_*: named actions from the project's input map, each triggered by
    // keys, mouse buttons, pad buttons or stick directions. Without a device they read every device
    // at once (menus); with one, only that device (a player's own: see Players).
    // Devices: Input.keyboardMouse, a pad number (0..7), Input.anyDevice; Input.noDevice reads nothing.
    static keyboardMouse { -1 }
    static anyDevice { -2 }
    static noDevice { -3 }
    // A player on another machine in a network game reads as a device of their own (one per
    // player slot), fed with what their machine sends; only the host gets it.
    static isRemote(device) { device <= -16 && device > -24 }

    foreign static isActionPressed(action)
    foreign static isActionPressed(action, device)
    foreign static isActionJustPressed(action)
    foreign static isActionJustPressed(action, device)
    foreign static isActionJustReleased(action)
    foreign static isActionJustReleased(action, device)
    // 0..1: keys and buttons are 0 or 1; sticks and triggers rise from the action's deadzone to 1.
    foreign static getActionStrength(action)
    foreign static getActionStrength(action, device)
    // positive's strength minus negative's, -1..1.
    foreign static getActionAxis(negative, positive)
    foreign static getActionAxis(negative, positive, device)
    // Four actions as a Vec2 (x right, y up), at most length 1, with a round deadzone.
    foreign static getVector(left, right, down, up)
    foreign static getVector(left, right, down, up, device)
    // The first device that just pressed the action, or Input.noDevice.
    foreign static deviceThatJustPressed(action)
    // What the device is pressing right now, as an event ("key:W", "button:SOUTH", "axis:LEFT_X-"),
    // or "": for "press a key" rebinding screens.
    foreign static pressedEvent(device)

    // --- Keyboard and mouse ---
    foreign static getKey(key)
    foreign static getKeyOnce(key)
    
    foreign static getMouse()
    foreign static getMouseButton(button)
    foreign static getMouseButtonOnce(button)
    foreign static getMouseX()
    foreign static getMouseY()
    
    foreign static getNumTouches()
    foreign static getTouchId(index)
    foreign static getTouchX(index)
    foreign static getTouchY(index)
}

// The project's input map: its actions and the events that trigger them. Loaded from the asset the
// "Input Map" project setting names; scripts can change it (rebinding) and keep the changes.
// Events are text: "key:W", "key:LEFT_SHIFT", "mouse:LEFT", "button:SOUTH", "axis:LEFT_X-",
// "axis:TRIGGER_RIGHT+".
class InputMap {
    foreign static load(path)
    foreign static save(path)
    foreign static path
    foreign static actions
    foreign static hasAction(action)
    foreign static addAction(action)
    foreign static addAction(action, deadzone)
    foreign static removeAction(action)
    foreign static deadzone(action)
    foreign static setDeadzone(action, deadzone)
    foreign static events(action)
    // False if the text isn't an event.
    foreign static addEvent(action, event)
    foreign static removeEvent(action, event)
    foreign static clearEvents(action)
    // Keeps the player's rebindings (the actions that differ from the asset) for the next run.
    foreign static saveOverrides()
    // Back to the asset's events, and forgets the kept ones.
    foreign static resetOverrides()
}

// Local players, one per input device: the keyboard and mouse is one player, each pad another.
// Players are numbered 0 .. max-1 and keep their number for the session.
class Players {
    foreign static count
    // The "Max Players" project setting (1 to 8).
    foreign static max
    foreign static max=(n)
    foreign static isActive(player)
    // The player's device, or Input.noDevice while their pad is unplugged.
    foreign static device(player)
    foreign static isDeviceLost(player)
    // The player using the device, or -1.
    foreign static playerForDevice(device)
    // Adds a player on the device (or returns the one already on it); -1 when full.
    foreign static join(device)
    foreign static leave(player)
    foreign static leaveAll()
    // While joining is on, pressing the join action ("ui_accept" unless changed) on a device no
    // player uses adds a player for it. Whatever the setting, a free device pressing it takes over
    // a player whose pad was unplugged.
    foreign static joining
    foreign static joining=(on)
    foreign static joinAction
    foreign static joinAction=(action)
    // True for one frame.
    foreign static joined(player)
    foreign static left(player)
    foreign static deviceLost(player)
    foreign static deviceRestored(player)
    // Network games: the machine a player plays on (1 is the host, and every player offline),
    // and whether that is this one. Every machine has the same player slots.
    foreign static peer(player)
    foreign static isLocal(player)
    foreign static localPeer
    // The device the player uses on their own machine (for a remote player, what their machine
    // reported): keyboard and mouse or a pad, for prompts and aiming.
    foreign static ownerDevice(player)
    // Where the player aims (a Vec2), set by the game on the player's own machine each frame
    // and sent to the host with their input.
    foreign static aim(player)
    foreign static setAim(player, aim)

    // The active players, as Player objects.
    static list {
        var out = []
        for (i in 0...max) if (isActive(i)) out.add(Player.new(i))
        return out
    }
}

// One local player: the action queries read only their device.
class Player {
    construct new(index) { _index = index }
    index { _index }
    isActive { Players.isActive(_index) }
    device { Players.device(_index) }
    isDeviceLost { Players.isDeviceLost(_index) }
    peer { Players.peer(_index) }
    isLocal { Players.isLocal(_index) }
    ownerDevice { Players.ownerDevice(_index) }
    aim { Players.aim(_index) }
    aim=(v) { Players.setAim(_index, v) }
    // Whether this player plays with the keyboard and mouse (aim with the mouse) or a pad (aim with a stick).
    usesKeyboardMouse { ownerDevice == Input.keyboardMouse }
    usesGamepad { ownerDevice >= 0 }

    isActionPressed(action) { Input.isActionPressed(action, device) }
    isActionJustPressed(action) { Input.isActionJustPressed(action, device) }
    isActionJustReleased(action) { Input.isActionJustReleased(action, device) }
    getActionStrength(action) { Input.getActionStrength(action, device) }
    getActionAxis(negative, positive) { Input.getActionAxis(negative, positive, device) }
    getVector(left, right, down, up) { Input.getVector(left, right, down, up, device) }

    rumble(low, high, seconds) {
        if (device >= 0) Input.rumble(device, low, high, seconds)
    }
    setPadLight(r, g, b) {
        if (device >= 0) Input.setPadLight(device, r, g, b)
    }

    ==(other) { other is Player && other.index == _index }
    !=(other) { !(this == other) }
    toString { "Player %(_index + 1)" }
}

class Screen {
    foreign static width
    foreign static height
    // Closes the game (in the editor, stops playing).
    foreign static quit()
    // Wait for the display's refresh before each frame (true by default).
    foreign static vsync=(on)
    // Fill the screen (borderless, at the desktop's resolution) or play in a window. Ignored in
    // the editor, which keeps the game in its Game panel; there fullscreen reads false.
    foreign static fullscreen=(on)
    foreign static fullscreen
}