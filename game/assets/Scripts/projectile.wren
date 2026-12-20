import "core" for Time
import "math" for Vec3, Vec4
import "physics" for Physics, CollisionFlags
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer
import "gamestate" for GameState
import "fx" for Fx, Sfx

class Projectile is GameObject {
    construct new(init) {
        super(init)

        _trx = addComponent(Transform)
        _mf = addComponent(MeshFilter)
        _mr = addComponent(MeshRenderer)

        _target = null
        _owner = null
        _direction = Vec3.new(0, 0, 0)
        _speed = 0
        _lifetime = 3
        _damage = 12
        _reflected = false
    }

    transform { _trx }
    meshFilter { _mf }
    meshRenderer { _mr }

    // The class of object this projectile damages (Player, or Enemy once deflected).
    target { _target }
    target=(v) { _target = v }

    // Who cast it; a deflected spell flies back at them.
    owner { _owner }
    owner=(v) { _owner = v }

    direction { _direction }
    direction=(v) { _direction = v }

    speed { _speed }
    speed=(v) { _speed = v }

    lifetime { _lifetime }
    lifetime=(v) { _lifetime = v }

    damage { _damage }
    reflected { _reflected }

    // Knocked back by the player's weapon: now it hurts enemies, harder and faster.
    deflect(dir, newTarget) {
        _direction = dir.normalized
        _target = newTarget
        _speed = _speed * 1.6
        _damage = 35
        _lifetime = 3
        _reflected = true
        _mr.highlight = Vec4.new(1, 0.7, 0.25, 0.55)
        Fx.sparks(transform.position, _direction)
        Fx.spellBurst(transform.position)
        Fx.hitStop(0.06)
        Fx.shake(0.1)
        Sfx.at("block", transform.position)
        Sfx.at("spell_cast", transform.position, 0.5)
    }

    start() {
        GameState.addProjectile(this)
    }

    remove() {
        GameState.removeProjectile(this)
        destroy()
    }

    update() {
        transform.position = transform.position + direction * speed * Time.deltaTime
        if (_reflected) {
            Fx.reflectTrail(transform.position)
        } else {
            Fx.spellTrail(transform.position)
        }

        var origin = transform.position
        var hit = Physics.sphereCast(origin, direction, 0.1, 0.5, CollisionFlags.default, CollisionFlags.all)
        if (hit.hasHit) {
            if (hit.gameObject is target && hit.gameObject.getHit(direction, _damage) && _reflected) {
                Fx.number(hit.gameObject.transform.position, "%(_damage)", Vec3.new(1, 0.8, 0.35))
                Fx.shake(0.1)
            }
            Fx.spellBurst(transform.position)
            Sfx.at("spell_hit", transform.position, 0.8)
            remove()
            return
        }

        lifetime = lifetime - Time.deltaTime
        if (lifetime <= 0) {
            Fx.spellBurst(transform.position)
            remove()
        }
    }
}

GameObject.register(Projectile)
