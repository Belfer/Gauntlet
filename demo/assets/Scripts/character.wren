import "core" for Time
import "math" for Vec3, Vec4
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Animator, CharacterController, Attributes
import "online" for Online

#!components(Transform, MeshFilter, MeshRenderer, Animator, CharacterController, Attributes)
class Character is GameObject {
    // A base for other game objects: not listed in the editor's Add menu.
    static isAbstract { true }

    // Below this height a character has fallen off the world: the lowest floor of any level
    // sits above y = -5, so this never catches one still on solid ground.
    static deathPlane { -12 }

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
    
    // --- Online (online.wren): on a client the host moves and animates every character ---

    // Whether this character only follows the host (on a client). Subclasses' update() returns
    // early on these after super.update(), which runs puppetUpdate() instead of their logic.
    puppet { Online.puppet }

    // The host's state, animation and health for this character arrived.
    netApply(state, clip, speed, looping, health) {
        if (health < _health) flash()
        _health = health
        if (_state != state) {
            var old = _state
            _state = state
            netStateChanged(old, state)
        }
        _anim.looping = looping
        _anim.speed = speed
        _anim.current = clip
    }

    // What a client shows when the host's state changes (no game logic: that ran on the host).
    netStateChanged(oldState, newState) {}

    // The host removed it: take it and whatever it carries away.
    netRemove() { destroy() }

    // A client's update: the network places it; this keeps it still and draws the hit flash.
    puppetUpdate() {
        controller.moveVector = Vec3.new(0, 0, 0)
        if (_flash > 0) {
            _flash = _flash - Time.unscaledDeltaTime * 6
            meshRenderer.highlight = Vec4.new(1, 0.95, 0.9, _flash > 0 ? _flash * 0.7 : 0)
        }
    }

    start() {}
    update() {
        if (puppet) return puppetUpdate()
        controller.moveVector = move * moveSpeed * _speedScale * Time.deltaTime

        if (_flash > 0) {
            _flash = _flash - Time.unscaledDeltaTime * 6
            meshRenderer.highlight = Vec4.new(1, 0.95, 0.9, _flash > 0 ? _flash * 0.7 : 0)
        }
    }
}