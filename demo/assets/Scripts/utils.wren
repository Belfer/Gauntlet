import "random" for Random
import "core" for Time
import "math" for Math, Vec3, Vec4
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Collider, RigidBody, Light, AudioSource, ParticleSystem
import "fx" for Fx
import "gamestate" for GameState
import "graphics" for Particles

#!components(Transform, MeshFilter, MeshRenderer, Collider)
class StaticModel is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _coll = component(Collider)
    }

    // Components
    transform { _trx }
    meshFilter { _mf }
    meshRenderer { _mr }
    collider { _coll }

    start() {}
    update() {}
}

#!components(Transform, Collider)
class InvisibleCollider is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _coll = component(Collider)
    }

    // Components
    transform { _trx }
    collider { _coll }

    start() {}
    update() {}
}

#!components(Transform, AudioSource)
class SoundSource is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _audio = component(AudioSource)
    }

    // Components
    transform { _trx }
    audio { _audio }

    start() {}
    update() {}
}

#!components(Transform, Light)
class LightSource is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _light = component(Light)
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
        _scale = 1
        // An exit's light, so the exit can dim it while it's locked (Exit in interactables.wren).
        if (name == "ExitLight") GameState.register(name, this)
    }

    // How bright it is against its usual brightness: 0 is dark, above 1 a flare.
    scale { _scale }
    scale=(v) { _scale = v }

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
        light.intensity = Math.lerp(light.intensity, _intensity * _scale, Math.min(1, _flickerSpeed * Time.deltaTime))
        light.color = Vec3.lerp(light.color, _color, _flickerSpeed * Time.deltaTime)
    }
}

// A flickering light with its flame and embers. Placed at a torch's flame. The asset's
// ParticleSystem (Effects/TorchFlame.particles) draws them; a torch without one makes its own.
class Torch is LightSource {
    construct new(data) {
        super(data)
    }

    start() {
        super.start()
        _flameTimer = 0
        _particles = component(ParticleSystem)
    }

    update() {
        super.update()
        if (_particles != null) return

        _flameTimer = _flameTimer - Time.deltaTime
        if (_flameTimer <= 0) {
            _flameTimer = 0.05
            Fx.flame(transform.position)
            if (Fx.rng.float() < 0.25) Fx.ember(transform.position + Vec3.up * 0.2)
        }
    }
}

// The light over a lava pit. It also throws embers, a warm haze, the odd spatter of a bursting
// bubble and a thin smoke off the lava surface below it.
class LavaGlow is LightSource {
    construct new(data) {
        super(data)
    }

    #!property(type = "float", default = 1.8, min = 0, max = 20, tip = "Half the pit's size along x (m)")
    halfX { property("halfX") }
    #!property(type = "float", default = 1.8, min = 0, max = 20, tip = "Half the pit's size along z (m)")
    halfZ { property("halfZ") }
    #!property(type = "float", default = 1.9, min = 0, max = 10, tip = "How far below the light the lava surface is (m)")
    depth { property("depth") }

    start() {
        super.start()
        _emberTimer = 0
        _smokeTimer = 0
        _hazeTimer = 0
        _spatterTimer = 1
    }

    // A random point on the lava surface.
    spot() {
        var rng = Fx.rng
        return transform.position + Vec3.new(rng.float(-halfX, halfX), -depth, rng.float(-halfZ, halfZ))
    }

    update() {
        super.update()
        var rng = Fx.rng
        var dt = Time.deltaTime

        _emberTimer = _emberTimer - dt
        if (_emberTimer <= 0) {
            _emberTimer = rng.float(0.02, 0.06) / Fx.particleScale
            Particles.emit(spot(), Vec3.up * rng.float(0.8, 1.8), 0.35, 1,
                Vec4.new(1, 0.62, 0.22, 1), Vec4.new(1, 0.12, 0, 0), rng.float(0.06, 0.12), rng.float(1.4, 2.4), 0.5, true)
        }

        // A warm haze of heat hanging over the surface.
        _hazeTimer = _hazeTimer - dt
        if (_hazeTimer <= 0) {
            _hazeTimer = rng.float(0.08, 0.16) / Fx.particleScale
            Particles.emit(spot() + Vec3.up * rng.float(0.3, 1.2), Vec3.up * 0.25, 0.4, 1,
                Vec4.new(1, 0.42, 0.08, 0.07), Vec4.new(1, 0.25, 0.04, 0), rng.float(1.4, 2.2), rng.float(2.5, 3.5), 0.05, true)
        }

        _smokeTimer = _smokeTimer - dt
        if (_smokeTimer <= 0) {
            _smokeTimer = rng.float(0.25, 0.5) / Fx.particleScale
            Particles.emit(spot() + Vec3.up * 0.3, Vec3.up * 0.5, 0.3, 1,
                Vec4.new(0.09, 0.05, 0.04, 0.3), Vec4.new(0.04, 0.03, 0.03, 0), rng.float(0.6, 0.9), 2.4, 0.15, false)
        }

        // A bubble bursts: a spatter of molten drops that falls back in.
        _spatterTimer = _spatterTimer - dt
        if (_spatterTimer <= 0) {
            _spatterTimer = rng.float(0.6, 1.8)
            var at = spot()
            Fx.emit(at, Vec3.up * 2.6, 1.1, 10, Vec4.new(1, 0.7, 0.3, 1), Vec4.new(1, 0.2, 0, 0.2), 0.09, 0.7, -9, true)
            Particles.emit(at, Vec3.zero, 0.1, 1, Vec4.new(1, 0.55, 0.2, 0.8), Vec4.new(1, 0.2, 0, 0), 0.5, 0.25, 0, true)
        }
    }
}

// Dark top of a solid block of wall, so solid map cells read as solid from the top-down camera.
#!components(Transform, MeshFilter, MeshRenderer)
class WallCap is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
    }

    transform { _trx }
    meshRenderer { _mr }

    start() {
        meshRenderer.highlight = Vec4.new(0.07, 0.055, 0.075, 0.93)
    }

    update() {}
}

#!components(Transform, MeshFilter, MeshRenderer, Collider, RigidBody)
class DynamicObject is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _coll = component(Collider)
        _rb = component(RigidBody)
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
