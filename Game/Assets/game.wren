import "random" for Random
import "core" for Time, Data, DataTarget
import "device" for GamepadButton, GamepadAxis, MouseButton, Key, Input
import "math" for Vec2, Vec3, Vec4, Quat, Mat4
import "ecs" for Entity
import "graphics" for Primitive, Graphics

import "player" for Player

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
    }

    static update() {
        __player.update()
    }

    static render() {
        __player.render()
    }
}