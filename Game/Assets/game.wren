import "core" for Data, DataTarget

import "testcpp" for TestCpp

import "world" for World
import "player" for Player
import "tower" for Tower

class Game {
    static config() {
        Data.getSetString("Title", "Guantlet", DataTarget.system)
        Data.getSetInt("Width", 800, DataTarget.system)
        Data.getSetInt("Height", 600, DataTarget.system)
        Data.getSetBool("Fullscreen", false, DataTarget.system)
    }

    static init() {
        TestCpp.test()

        World.init()

        //__player = Player.new()
        __tower = Tower.new()
    }

    static update() {
        World.update()

        //__player.update()
        __tower.update()
    }

    static render() {
        World.render()

        //__player.render()
        __tower.render()
    }
}