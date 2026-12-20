import "random" for Random
import "core" for Time
import "math" for Math, Vec3, Vec4
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Collider, RigidBody, Light
import "fx" for Fx

class StaticModel is GameObject {
    construct new(data) {
        super(data)

        _trx = addComponent(Transform)
        _mf = addComponent(MeshFilter)
        _mr = addComponent(MeshRenderer)
        _coll = addComponent(Collider)
    }

    // Components
    transform { _trx }
    meshFilter { _mf }
    meshRenderer { _mr }
    collider { _coll }

    start() {}
    update() {}
}

class InvisibleCollider is GameObject {
    construct new(data) {
        super(data)

        _trx = addComponent(Transform)
        _coll = addComponent(Collider)
    }

    // Components
    transform { _trx }
    collider { _coll }

    start() {}
    update() {}
}

class LightSource is GameObject {
    construct new(data) {
        super(data)

        _trx = addComponent(Transform)
        _light = addComponent(Light)
    }

    // Components
    transform { _trx }
    light { _light }

    #!property(type = "float", default = 0.5, min = 0, max = 4, tip = "How far the brightness wanders either way")
    flicker { property("flicker") }
    #!property(type = "float", default = 5, min = 0, max = 20, tip = "How fast it follows each new brightness")
    flickerSpeed { property("flickerSpeed") }

    start() {
        __rng = Random.new()

        _intensity = light.intensity
        _color = light.color
        _min = _intensity - flicker
        _max = _intensity + flicker
        _flickerSpeed = flickerSpeed
        _timer = 0
    }

    update() {
        _timer = _timer - Time.deltaTime
        if (_timer <= 0) {
            _timer = __rng.float(0.1, 0.3)
            _intensity = __rng.float(_min, _max)

            var color = __rng.int(0, 3) // end is exclusive
            if (color == 0) {
                _color = Vec3.new(1.0, 0.4, 0.0)
            } else if (color == 1) {
                _color = Vec3.new(1.0, 0.3, 0.0)
            } else {
                _color = Vec3.new(1.0, 0.2, 0.0)
            }
        }
        light.intensity = Math.lerp(light.intensity, _intensity, _flickerSpeed * Time.deltaTime)
        light.color = Vec3.lerp(light.color, _color, _flickerSpeed * Time.deltaTime)
    }
}

// A flickering light that also draws its own flame and embers. Placed at a torch's flame.
class Torch is LightSource {
    construct new(data) {
        super(data)
    }

    start() {
        super.start()
        _flameTimer = 0
    }

    update() {
        super.update()

        _flameTimer = _flameTimer - Time.deltaTime
        if (_flameTimer <= 0) {
            _flameTimer = 0.05
            Fx.flame(transform.position)
            if (Fx.rng.float() < 0.25) Fx.ember(transform.position + Vec3.up * 0.2)
        }
    }
}

// Dark top of a solid block of wall, so solid map cells read as solid from the top-down camera.
class WallCap is GameObject {
    construct new(data) {
        super(data)

        _trx = addComponent(Transform)
        _mf = addComponent(MeshFilter)
        _mr = addComponent(MeshRenderer)
    }

    transform { _trx }
    meshRenderer { _mr }

    start() {
        meshRenderer.highlight = Vec4.new(0.07, 0.055, 0.075, 0.93)
    }

    update() {}
}

class DynamicObject is GameObject {
    construct new(data) {
        super(data)

        _trx = addComponent(Transform)
        _mf = addComponent(MeshFilter)
        _mr = addComponent(MeshRenderer)
        _coll = addComponent(Collider)
        _rb = addComponent(RigidBody)
    }

    // Components
    transform { _trx }
    meshFilter { _mf }
    meshRenderer { _mr }
    collider { _coll }
    rigidBody { _rb }

    start() {}
    update() {}
}
