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