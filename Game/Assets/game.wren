import "core" for Data, DataTarget
import "math" for Vec3, Vec4, Quat, Mat4
import "graphics" for Graphics, Primitive
import "ecs" for Entity
import "components" for Transform, MeshFilter, MeshRenderer

import "testcpp" for TestCpp

import "world" for World
import "model" for Model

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

        // For testing
        var cerberus = Model.new(
            "Cerberus",
            Vec3.new(0, 0, 0), Quat.euler(0, 0, 0), Vec3.one,
            Vec4.new(1, 1, 1, 1),
            Vec4.new(1, 1, 0.5, 0),
            "[assets]/Models/Misc/Cerberus.glb",
            "[assets]/Models/Misc/Textures/Cerberus_A.tga",
            "[assets]/Models/Misc/Textures/Cerberus_N.tga",
            "[assets]/Models/Misc/Textures/Cerberus_M.tga",
            "[assets]/Models/Misc/Textures/Cerberus_R.tga")

        var tower = Model.new(
            "Tower",
            Vec3.new(0, 0, 0), Quat.euler(0, 0, 0), Vec3.one,
            Vec4.new(1, 1, 1, 1),
            Vec4.new(1, 1, 0.5, 0),
            "[assets]/Models/Buildings/Tower00.glb",
            "[assets]/Models/Buildings/Textures/Tower00_A.png",
            "[assets]/Models/Buildings/Textures/Tower00_N.png",
            "[assets]/Models/Buildings/Textures/Tower00_M.png",
            "[assets]/Models/Buildings/Textures/Tower00_R.png")
    }

    static update() {
        World.update()
    }

    static render() {
        World.render()
        
        Graphics.drawBegin(World.modelShader)
        Graphics.drawSetMat4(0, World.camViewProj)
        Graphics.drawSetVec3(2, World.camPos)
        Graphics.drawBindCubemap(3, 1, World.skyboxIrrMap)
        Graphics.drawBindCubemap(4, 2, World.skyboxPfMap)
        Graphics.drawBindTexture(5, 3, World.brdfLut)
        Graphics.drawEnd(Primitive.triangles)
    }
}