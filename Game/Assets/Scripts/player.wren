import "framework" for GameObject, Transform
import "math" for Vec3
import "core" for Time

class Camera is GameObject {
    construct new() { super() }

    target { _target }
    target=(v) {
        _target = v
        _targetTrx = v.getComponent(Transform)
    }

    start() {
        _trx = addComponent(Transform)
        _trx.name = "Camera"
    }

    update() {
        if (_targetTrx) {
            _trx.position = _targetTrx.position + _targetTrx.rotation * Vec3.forward
        }
    }
}

class Player is GameObject {
    construct new() { super() }

    start() {
        _trx = addComponent(Transform)
        _trx.name = "Player"
        
        _cam = Camera.new()
        _cam.target = this
    }

    update() {
        _trx.position = _trx.position + Vec3.forward * Time.deltaTime
    }
}

GameObject.register(Camera)
GameObject.register(Player)