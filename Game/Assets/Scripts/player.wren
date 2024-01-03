import "random" for Random
import "core" for Time, Resource
import "device" for Screen
import "math" for Vec3, Quat
import "graphics" for Shader, Material, Texture, Mesh
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Camera

class ThirdPersonCamera is GameObject {
    construct new() {
        super()

        _trx = addComponent(Transform)
        _trx.name = "Camera"

        _cam = addComponent(Camera)
    }

    target { _target }
    target=(v) {
        _target = v
        _targetTrx = v.getComponent(Transform)
    }

    start() {
        __rnd = Random.new()
    }

    update() {
        _cam.aspect = Screen.width / Screen.height

        if (_target) {
            _trx.rotation = _targetTrx.rotation * Quat.euler(-90, 0, 0)
            _trx.position = _targetTrx.position + _trx.rotation * Vec3.back * 5
        }
    }
}

class Player is GameObject {
    construct new() {
        super()

        _trx = addComponent(Transform)
        _trx.name = "Player"
        _trx.rotation = Quat.euler(90, 0, 0)

        _mf = addComponent(MeshFilter)
        _mr = addComponent(MeshRenderer)

        _mf.mesh = Resource.create(Mesh, "[assets]//Environment/Models/DamagedHelmet.0.mesh")
        _mr.material = Resource.create(Material, "[assets]/Environment/Models/DamagedHelmet.0.material")
    }

    start() {
        _cam = ThirdPersonCamera.new()
        _cam.target = this

        _time = 0
    }

    update() {
        _time = _time + Time.deltaTime * 50
        _trx.rotation = Quat.euler(90, _time, 0)
    }
}

GameObject.register(ThirdPersonCamera)
GameObject.register(Player)