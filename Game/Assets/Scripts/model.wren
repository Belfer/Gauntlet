import "math" for Vec3, Vec4, Vec4i, Quat, Mat4
import "graphics" for Primitive, Graphics
import "ecs" for Entity
import "components" for Transform, MeshFilter, MeshRenderer

import "world" for World

class Model {
    construct new(name, pos, rot, scl, diffuse, pbr, modelPath, albedoPath, normalPath, metallicPath, roughnessPath) {
        _name = name
        _model = Graphics.loadModel(modelPath)
        _albedoMap = Graphics.loadTexture(albedoPath)
        _normalMap = Graphics.loadTexture(normalPath)
        _metallicMap = Graphics.loadTexture(metallicPath)
        _roughnessMap = Graphics.loadTexture(roughnessPath)

        _entity = Entity.create()

        var trx = _entity.addComponent(Transform)
        trx.name = _name
        trx.position = pos
        trx.rotation = rot
        trx.scale = scl

        var mf = _entity.addComponent(MeshFilter)
        mf.mesh = _model

        var mr = _entity.addComponent(MeshRenderer)
        mr.addMaterial(_albedoMap)
        mr.addMaterial(_normalMap)
        mr.addMaterial(_metallicMap)
        mr.addMaterial(_roughnessMap)
    }

    name { _name }
    diffuse { _diffuse }
    pbr { _pbr }
    model { _model }
    albedoMap { _albedoMap }
    metallicMap { _metallicMap }
    normalMap { _normalMap }
    roughnessMap { _roughnessMap }
}