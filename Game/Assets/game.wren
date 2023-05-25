import "random" for Random
import "core" for Time, Data, DataTarget
import "device" for Screen, Input, GamepadButton, GamepadAxis, MouseButton, Key
import "math" for Vec2, Vec3, Vec4, Quat, Mat4
import "ecs" for Entity
import "graphics" for Primitive, Graphics

import "player" for Player
import "testcpp" for TestCpp

class Game {
    static config() {
        Data.getSetString("Title", "Guantlet", DataTarget.system)
        Data.getSetInt("Width", 800, DataTarget.system)
        Data.getSetInt("Height", 600, DataTarget.system)
        Data.getSetBool("Fullscreen", false, DataTarget.system)
    }

    static init() {
        __rng = Random.new()

        __player = Player.new()
        __player.start()

        TestCpp.test()
    }

    static update() {
        __player.update()
    }

    static render() {
        __player.render()
    }
}