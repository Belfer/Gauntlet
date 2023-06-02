import "core" for Data, DataTarget
import "math" for Vec3, Vec4, Quat, Mat4
import "graphics" for Graphics
import "ecs" for Entity
import "components" for Transform

import "testcpp" for TestCpp

import "world" for World
import "model" for Model
//import "player" for Player
//import "tower" for Tower

class Game {
    static config() {
        Data.getSetString("Title", "Guantlet", DataTarget.system)
        Data.getSetInt("Width", 800, DataTarget.system)
        Data.getSetInt("Height", 600, DataTarget.system)
        Data.getSetBool("Fullscreen", false, DataTarget.system)
    }

    static init() {
        TestCpp.test()

        for (i in 0...100) {
            var e = Entity.create()
            var trx = e.addComponent(Transform)
            trx.name = "Test %(i)"
        }

        World.init()

        // For testing
        var cerberus = Model.new(
            Vec4.new(1, 1, 1, 1),
            Vec4.new(1, 1, 0.5, 0),
            "[assets]/Models/Misc/Cerberus.glb",
            "[assets]/Models/Misc/Textures/Cerberus_A.tga",
            "[assets]/Models/Misc/Textures/Cerberus_M.tga",
            "[assets]/Models/Misc/Textures/Cerberus_N.tga",
            "[assets]/Models/Misc/Textures/Cerberus_R.tga")

        var tower = Model.new(
            Vec4.new(1, 1, 1, 1),
            Vec4.new(1, 1, 0.5, 0),
            "[assets]/Models/Buildings/Tower00.glb",
            "[assets]/Models/Buildings/Textures/Tower00_A.png",
            "[assets]/Models/Buildings/Textures/Tower00_M.png",
            "[assets]/Models/Buildings/Textures/Tower00_N.png",
            "[assets]/Models/Buildings/Textures/Tower00_R.png")

        Graphics.batchBegin()
        //Model.instance(tower, [Mat4.trs(Vec3.new(0, 0, 0), Quat.euler(0, 180, 0), Vec3.one * 10)])
        Model.instance(cerberus, [Mat4.trs(Vec3.new(0, 0, 0), Quat.euler(0, 0, 0), Vec3.one * 0.5)])
        Graphics.batchEnd()
    }

    static update() {
        World.update()
    }

    static render() {
        World.render()
        Model.render()

        //Graphics.drawScreen(World.screenShader, World.brdfLut)
    }
}