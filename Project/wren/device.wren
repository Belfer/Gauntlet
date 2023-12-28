import "core" for Enum
/*
var GamepadButton = Enum.decl("GamepadButton", [
    "south"            , 0,
    "east"             , 1,
    "west"             , 2,
    "north"            , 3,
    "shoulderLeft"     , 4,
    "shoulderRight"    , 5,
    "select"           , 6,
    "start"            , 7,
    "leftStickPress"   , 8,
    "rightStickPress"  , 9,
    "dPadUp"           , 10,
    "dPadRight"        , 11,
    "dPadDown"         , 12,
    "dPadLeft"         , 13
])

var GamepadAxis = Enum.decl("GamepadAxis", [
    "leftStickX"   , 0,
    "leftStickY"   , 1,
    "rightStickX"  , 2,
    "rightStickY"  , 3,
    "leftTrigger"  , 4,
    "rightTrigger" , 5
])

var MouseButton = Enum.decl("MouseButton", [
    "left"     , 0,
    "right"    , 1,
    "middle"   , 2
])

var Key = Enum.decl("Key", [
    "right"  , 262,
    "left"   , 263,
    "down"   , 264,
    "up"     , 265,
    "space"  , 32 ,
    "escape" , 256,
    "enter"  , 257,

    "a", 65,
    "b", 66,
    "c", 67,
    "d", 68,
    "e", 69,
    "f", 70,
    "g", 71,
    "h", 72,
    "i", 73,
    "j", 74,
    "k", 75,
    "l", 76,
    "m", 77,
    "n", 78,
    "o", 79,
    "p", 80,
    "q", 81,
    "r", 82,
    "s", 83,
    "t", 84,
    "u", 85,
    "v", 86,
    "w", 87,
    "x", 88,
    "y", 89,
    "z", 90

    // TODO: add more keys
])
*/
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

class Screen {
    foreign static width
    foreign static height
}