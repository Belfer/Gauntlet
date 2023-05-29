import "math" for Vec3, Vec4, Vec4i, Quat, Mat4
import "graphics" for Primitive, Graphics

import "world" for World

class Tower {
    construct new() {
        _model = Graphics.loadModel("[assets]/Models/Buildings/Tower00.glb")

        Graphics.batchBegin()
        var trx = Mat4.trs(Vec3.new(0, 0, 0), Quat.euler(0, 0, 0), Vec3.one)
        var diffuse = Vec4.new(1, 1, 1, 1)
        var pbr = Vec4.new(0, 1, 0, 0)
        var maps = Vec4i.new(0, 0, 0, 0)
        var pbrMaps = Vec4i.new(0, 0, 0, 0)
        Graphics.batchInstance(trx, diffuse, pbr, maps, pbrMaps)
        Graphics.batchDraw(_model, 1)
        Graphics.batchEnd()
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