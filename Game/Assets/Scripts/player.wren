import "random" for Random
import "core" for Time, Resource
import "math" for Vec3, Quat
import "graphics" for Shader, Material, Texture, Mesh
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Camera

class ThirdPersonCamera is GameObject {
    construct new() { super() }

    target { _target }
    target=(v) {
        _target = v
        _targetTrx = v.getComponent(Transform)
    }

    start() {
        __rnd = Random.new()

        _trx = addComponent(Transform)
        _trx.name = "Camera"

        _cam = addComponent(Camera)
    }

    update() {
        if (_target) {
            var t = Time.time
            var f = Quat.euler(t.sin * 180, t.cos * 180, t.sin * 180) * Vec3.forward
            _trx.position = _targetTrx.position + f * 5
        }
    }
}

class Player is GameObject {
    construct new() { super() }

    start() {
        _trx = addComponent(Transform)
        _trx.name = "Player"

        _mf = addComponent(MeshFilter)
        _mf.mesh = Resource.create(Mesh, "[assets]/Environment/Models/DamagedHelmet.glb")

        _mr = addComponent(MeshRenderer)
        _mr.material = Resource.create(Material, "[assets]/Environment/Models/player.glb")
        System.print(_mr.material.isValid)

        _cam = ThirdPersonCamera.new()
        _cam.target = this
    }

    update() {
        _trx.position = _trx.position + Vec3.forward * Time.deltaTime
    }
}

GameObject.register(ThirdPersonCamera)
GameObject.register(Player)