import "core" for Time
import "math" for Vec3, Vec4
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Animator, CharacterController, Attributes

#!components(Transform, MeshFilter, MeshRenderer, Animator, CharacterController, Attributes)
class Character is GameObject {
    // A base for other game objects: not listed in the editor's Add menu.
    static isAbstract { true }

    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _anim = component(Animator)
        _cc = component(CharacterController)
        _att = component(Attributes)

        _health = 100
        _maxHealth = 100
        _flash = 0
        _move = Vec3.new(0, 0, 0)
        _moveSpeed = 1
        _speedScale = 1
    }

    // Components
    transform { _trx }
    meshFilter { _mf }
    meshRenderer { _mr }
    animator { _anim }
    controller { _cc }
    attributes { _att }

    health { _health }
    health=(v) { _health = v }

    maxHealth { _maxHealth }
    maxHealth=(v) { _maxHealth = v }

    // Brief white flash on the mesh when hit.
    flash() { _flash = 1 }

    state { _state }
    state=(v) {
        onStateChange(_state, v)
        _state = v
    }

    move { _move }
    move=(v) { _move = v }

    moveSpeed { _moveSpeed }
    moveSpeed=(v) { _moveSpeed = v }

    // Scales every move it makes (a hasted elite skeleton).
    speedScale { _speedScale }
    speedScale=(v) { _speedScale = v }

    // Whether the hit flash is still showing (anything else tinting the mesh waits for it).
    flashing { _flash > 0 }

    onStateChange(oldState, newState) {}

    takeDamage(dmg) {
        health = health - dmg
        if (health < 0) {
            health = 0
        }
    }

    getHit(dir, dmg) {
        takeDamage(dmg)
        return true
    }
    
    start() {}
    update() {
        controller.moveVector = move * moveSpeed * _speedScale * Time.deltaTime

        if (_flash > 0) {
            _flash = _flash - Time.unscaledDeltaTime * 6
            meshRenderer.highlight = Vec4.new(1, 0.95, 0.9, _flash > 0 ? _flash * 0.7 : 0)
        }
    }
}