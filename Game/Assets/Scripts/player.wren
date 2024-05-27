import "core" for Time, Resource
import "device" for Screen
import "math" for Vec3, Quat
import "graphics" for Shader, Material, Texture, Mesh
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Camera

class ThirdPersonCamera is GameObject {
    construct new() {
        super()

        trx = addComponent(Transform)
        trx.name = "Camera"

        cam = addComponent(Camera)
    }

    trx { _trx }
    trx=(x) { _trx = x }

    cam { _cam }
    cam=(x) { _cam = x }

    target { _target }
    target=(x) { _target = x }

    start() {
    }

    update() {
        cam.aspect = Screen.width / Screen.height

        if (target) {
            trx.rotation = target.trx.rotation * Quat.euler(-90, 0, 0)
            trx.position = target.trx.position + trx.rotation * Vec3.back * 5
        }
    }
}

class Player is GameObject {
    construct new() {
        super()

        trx = addComponent(Transform)
        trx.name = "Player"
        trx.rotation = Quat.euler(90, 0, 0)

        mf = addComponent(MeshFilter)
        mr = addComponent(MeshRenderer)

        mf.mesh = Resource.create(Mesh, "[assets]//Environment/Models/DamagedHelmet.0.mesh")
        //mr.material = Resource.create(Material, "[assets]/Environment/Models/DamagedHelmet.0.material")
    }

    trx { _trx }
    trx=(x) { _trx = x }

    mf { _mf }
    mf=(x) { _mf = x }

    mr { _mr }
    mr=(x) { _mr = x }

    start() {
        _cam = ThirdPersonCamera.new()
        _cam.target = this

        _time = 0
    }

    update() {
        _time = _time + Time.deltaTime * 50
        trx.rotation = Quat.euler(90, _time, 0)
    }
}

GameObject.register(ThirdPersonCamera)
GameObject.register(Player)