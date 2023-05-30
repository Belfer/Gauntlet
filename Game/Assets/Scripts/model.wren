import "math" for Vec3, Vec4, Vec4i, Quat, Mat4
import "graphics" for Primitive, Graphics

import "world" for World

class Model {
    construct new(diffuse, pbr, modelPath, albedoPath, metallicPath, normalPath, roughnessPath) {
        _diffuse = diffuse
        _pbr = pbr
        _model = Graphics.loadModel(modelPath)
        _albedoMap = Graphics.loadTexture(albedoPath)
        _metallicMap = Graphics.loadTexture(metallicPath)
        _normalMap = Graphics.loadTexture(normalPath)
        _roughnessMap = Graphics.loadTexture(roughnessPath)
    }

    diffuse { _diffuse }
    pbr { _pbr }
    model { _model }
    albedoMap { _albedoMap }
    metallicMap { _metallicMap }
    normalMap { _normalMap }
    roughnessMap { _roughnessMap }

    static instance(model, transforms) {
        for (trx in transforms) {
            var maps = Vec4i.new(model.albedoMap, model.normalMap, 0, 0)
            var pbrMaps = Vec4i.new(model.metallicMap, model.roughnessMap, 0, 0)
            Graphics.batchInstance(trx, model.diffuse, model.pbr, maps, pbrMaps)
        }
        Graphics.batchDraw(model.model, transforms.count)
    }

    static render() {
        Graphics.drawBegin(World.modelShader)
        Graphics.drawSetMat4(0, World.camViewProj)
        Graphics.drawSetVec3(2, World.camPos)
        Graphics.drawBindCubemap(3, 1, World.skyboxIrrMap)
        Graphics.drawBindCubemap(4, 2, World.skyboxPfMap)
        Graphics.drawBindTexture(5, 3, World.brdfLut)
        Graphics.drawEnd(Primitive.triangles)
    }
}