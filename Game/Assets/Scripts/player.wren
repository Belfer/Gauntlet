import "random" for Random
import "core" for Time, Data, DataTarget
import "device" for Screen, Input, GamepadButton, GamepadAxis, MouseButton, Key
import "math" for Vec2, Vec3, Vec4, Vec4i, Quat, Mat4
import "ecs" for Entity
import "graphics" for Primitive, Graphics

import "world" for World

class Player {
    construct new() {
        __rng = Random.new()

        _models = []
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Arrow00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Axe00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Bow00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Knife00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Mace00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Shield00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Staff00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Sword00.glb"))

        _transforms = []
        var size = Data.getSetInt("Size", 10)
        for (z in 0...size) {
            for (y in 0...size) {
                for (x in 0...size) {
                    var p = Vec3.new(__rng.float(), __rng.float(), __rng.float()) * size * 2
                    var r = Vec3.new(__rng.float(), __rng.float(), __rng.float()) * 360
                    var s = Vec3.one * __rng.float() * 10
                    _transforms.add(Mat4.trs(p, Quat.euler(r.x, r.y, r.z), s))
                }
            }
        }

        Graphics.batchBegin()
        var count = _transforms.count / _models.count
        var i = 0
        var texId = 0
        for (trx in _transforms) {
            Graphics.batchInstance(trx, Vec4.new(1, 1, 1, 1), Vec4.new(__rng.float(), __rng.float(), __rng.float(), 0), Vec4i.new(texId, 0, 0, 0), Vec4i.new(0, 0, 0, 0))
            i = i + 1
            if (i >= count) {
                i = 0
                texId = texId + 1
            }
        }

        for (model in _models) {
            Graphics.batchDraw(model, count)
        }
        Graphics.batchEnd()

        System.print("object count = %(_transforms.count), model count = %(_models.count), count = %(count)")
    }

    update() {
    }

    render() {
        Graphics.drawBegin(World.modelShader)
        Graphics.drawSetMat4(0, World.camViewProj)
        Graphics.drawSetVec3(2, World.camPos)
        Graphics.drawBindCubemap(3, 1, World.skyboxIrrMap)
        Graphics.drawEnd(Primitive.triangles)
    }
}