class Data {
    
    static system   { 2 }
    static debug    { 3 }
    static game     { 4 }
    static player   { 5 }

    static getNumber(name) { getNumber(name, game) }
    static getColor(name)  { getColor(name, game) }
    static getBool(name)  { getBool(name, game) }
    
    //foreign static getNumber(name, type)
    //foreign static getColor(name, type)
    //foreign static getBool(name, type)
    //foreign static getString(name, type)
    //
    //foreign static setNumber(name, value, type)
    //foreign static setColor(name, value, type)    
    //foreign static setBool(name, value, type)
    //foreign static setString(name, value, type)
}

class Device {
    
    static PlatformPC      { 0 }
    static PlatformPS5     { 1 }
    static PlatformSwitch  { 2 }

    //foreign static getPlatform()
    //foreign static canClose()
    //foreign static requestClose()
}

foreign class Timer {
    construct new() {}
    
    foreign start()
    foreign elapsed()
}

class Time {
    
    foreign static deltaTime
    foreign static time
}

class File {
    
    foreign static readTextFile(filename)
    foreign static writeTextFile(filename, text)
    foreign static exists(filename)
}

foreign class GamepadButton {
    construct new(i) { }
    static south { GamepadButton.new(0) }
    static east { GamepadButton.new(1) }
    static west { GamepadButton.new(2) }
    static north { GamepadButton.new(3) }
    static shoulderLeft { GamepadButton.new(4) }
    static shoulderRight { GamepadButton.new(5) }
    static select { GamepadButton.new(6) }
    static start { GamepadButton.new(7) }
    static leftStickPress { GamepadButton.new(9) }
    static rightStickPress { GamepadButton.new(10) }
    static dPadUp { GamepadButton.new(11) }
    static dPadRight { GamepadButton.new(12) }
    static dPadDown { GamepadButton.new(13) }
    static dPadLeft { GamepadButton.new(14) }
}

foreign class GamepadAxis {
    construct new(i) { }
    static leftStickX { GamepadAxis.new(0) }
    static leftStickY { GamepadAxis.new(1) }
    static rightStickX { GamepadAxis.new(2) }
    static rightStickY { GamepadAxis.new(3) }
    static leftTrigger { GamepadAxis.new(4) }
    static rightTrigger { GamepadAxis.new(5) }
}

foreign class MouseButton {
    construct new(i) { }
    static left { MouseButton.new(0) }
    static right { MouseButton.new(1) }
    static middle { MouseButton.new(2) }
}

class Key {
    static right  { 262 }
    static left   { 263 }
    static down   { 264 }
    static up     { 265 }
    static space  { 32  }
    static escape { 256 }
    static enter  { 257 }

    static a { 65 }
    static b { 66 }
    static c { 67 }
    static d { 68 }
    static e { 69 }
    static f { 70 }
    static g { 71 }
    static h { 72 }
    static i { 73 }
    static j { 74 }
    static k { 75 }
    static l { 76 }
    static m { 77 }
    static n { 78 }
    static o { 79 }
    static p { 80 }
    static q { 81 }
    static r { 82 }
    static s { 83 }
    static t { 84 }
    static u { 85 }
    static v { 86 }
    static w { 87 }
    static x { 88 }
    static y { 89 }
    static z { 90 }

    // TODO: add more keys
}

class Input {
    foreign static getAxis(axis)
    foreign static getButton(button)
    foreign static getButtonOnce(button)
    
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
    
    foreign static setPadVibration(leftRumble, rightRumble)
    foreign static setPadLightbarColor(r, g, b)
    foreign static resetPadLightbarColor()
}