import "random" for Random
import "core" for Data, DataTarget
import "math" for Vec3, Vec4, Quat, Mat4
import "graphics" for Graphics, Primitive
import "ecs" for Entity
import "components" for Transform, MeshFilter, MeshRenderer

import "testcpp" for TestCpp

//import "world" for World
//import "model" for Model

class Game {
    static config() {
        Data.getSetString("Title", "Guantlet", DataTarget.system)
        Data.getSetInt("Width", 800, DataTarget.system)
        Data.getSetInt("Height", 600, DataTarget.system)
        Data.getSetBool("Fullscreen", false, DataTarget.system)
    }

    static init() {
        TestCpp.test()
        //World.init()

        __rnd = Random.new()
        
        for (i in 0..10) {
            var entity = Entity.create()

            var trx = entity.addComponent(Transform)
            var mf = entity.addComponent(MeshFilter)
            var mr = entity.addComponent(MeshRenderer)

            // For testing
            //var cerberus = Model.new(
            //    "Cerberus",
            //    Vec3.new(__rnd.float() * 100, __rnd.float() * 100, __rnd.float() * 100),
            //    Quat.euler(__rnd.float() * 180, __rnd.float() * 180, __rnd.float() * 180),
            //    Vec3.one * __rnd.float() * 0.1,
            //    Vec4.new(1, 1, 1, 1),
            //    Vec4.new(1, 1, 0.5, 0),
            //    "[assets]/Models/Misc/Cerberus.glb",
            //    "[assets]/Models/Misc/Textures/Cerberus_A.tga",
            //    "[assets]/Models/Misc/Textures/Cerberus_N.tga",
            //    "[assets]/Models/Misc/Textures/Cerberus_M.tga",
            //    "[assets]/Models/Misc/Textures/Cerberus_R.tga")

            //var tower = Model.new(
            //    "Tower",
            //    Vec3.new(__rnd.float() * 100, __rnd.float() * 100, __rnd.float() * 100),
            //    Quat.euler(__rnd.float() * 180, __rnd.float() * 180, __rnd.float() * 180),
            //    Vec3.one * __rnd.float() * 10,
            //    Vec4.new(1, 1, 1, 1),
            //    Vec4.new(1, 1, 0.5, 0),
            //    "[assets]/Models/Buildings/Tower00.glb",
            //    "[assets]/Models/Buildings/Textures/Tower00_A.png",
            //    "[assets]/Models/Buildings/Textures/Tower00_N.png",
            //    "[assets]/Models/Buildings/Textures/Tower00_M.png",
            //    "[assets]/Models/Buildings/Textures/Tower00_R.png")
        }
    }

    static update() {
    }

    static render() {
    }
}