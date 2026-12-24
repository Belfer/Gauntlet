import "core" for Time
import "math" for Math, Vec3, Vec4
import "player" for Player, PlayerState
import "enemy" for Enemy
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "interactables" for Barrel

// A highlander with a claymore, unlocked by beating the Unchained. Slow, wide swings that
// cut through every skeleton in front of him (the third spins all the way round), and on
// right mouse a whirlwind: for a moment he spins the blade around him as he trudges along,
// cutting everything close and batting spells back.
class Highlander is Player {
    construct new(data) {
        super(data)
    }

    // Animation slots, in the order of HIGHLANDER_ANIMS in levelgen.py.
    idle_anim { 0 }
    running_anim { 2 }
    strafe_left_anim { 3 }
    strafe_right_anim { 4 }
    walking_backwards_anim { 5 }
    whirl_anim { 6 }
    swing_anim { 7 }          // 7, 8, 9: slice, chop, spin
    hit_anim { 10 }
    death_anim { 11 }

    runSpeed { 4.4 }

    gear { [["Claymore", "2H_Sword", 0, 1.15]] }
    blade { gearItem(0) }

    // Right mouse is the whirlwind, not a roll.
    altState { null }

    // --- Tunables ---
    whirlTime { 2.6 }
    whirlCooldown { 7 }
    whirlSpeed { 2.2 }
    whirlRadius { 3.0 }
    whirlDamage { 12 }
    whirlTick { 0.28 }

    // Every swing that lands leaves him untouchable for a moment: he turns to polished metal
    // (the Metal sheen of SkinnedSimpleLit.shader) while it lasts.
    guardTime { 0.4 }
    whirlGuardTime { 0.15 }

    comboLength { 3 }
    swingDamage { [45, 55, 75][_combo] }
    swingReach { isFinisher ? 3.6 : 3.2 }
    // How wide the arc is (dot with facing); the finisher spins all the way round.
    swingArc { isFinisher ? -1.1 : 0.05 }
    swingSpeed { isFinisher ? 1.1 : 1.3 }
    // A click during a swing chains the next one this far into it (fraction of the swing),
    // with no pause; the finisher can't be cut short.
    chainAt { 0.6 }
    // After a swing ends there's this long to click for the next one...
    chainGrace { 0.2 }
    // ...after which (and always after the finisher) he hauls the blade back up, unable to act.
    recoveryTime { isFinisher ? 0.6 : 0.5 }
    isFinisher { _combo == comboLength - 1 }

    start() {
        super.start()
        _combo = 0
        _queued = false
        _swingTime = 0
        _struck = []
        _grace = 0
        _recover = 0
        _whirlT = 0
        _whirlCd = 0
        _tick = 0
        _spin = 0
        _guard = 0
        _fade = 0
        _pulse = 0
        updateGuard(0)
    }

    // Opens the window: a hit just landed.
    guard(seconds) {
        if (seconds > _guard) _guard = seconds
        _pulse = 1
    }

    // Hits during the window glance off the metal.
    blocks(dir) {
        if (_guard <= 0) return false
        _pulse = 1
        var c = transform.position + Vec3.up * 0.9
        var flat = Vec3.new(dir.x, 0, dir.z)
        if (flat.sqrMagnitude > 0.0001) Fx.sparks(c - flat.normalized * 0.5, flat * -1)
        Sfx.at("block", c, 0.7, 1.5)
        return true
    }

    updateGuard(dt) {
        _guard = Math.max(0, _guard - dt)
        _pulse = Math.max(0, _pulse - dt * 4)
        // Snaps to metal on the hit, eases back to flesh as the window closes.
        var want = _guard > 0 ? 1 : 0
        _fade = _fade + (want - _fade) * Math.min(1, dt * (want > _fade ? 30 : 8))
        meshRenderer.setFloat("Metal", Math.min(1, _fade * (0.85 + _pulse * 0.15)))
    }

    whirling { state == PlayerState.special }

    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)
        if (newState == PlayerState.attack) {
            _queued = false
            _grace = 0
            _recover = 0
            _swingTime = 0
            _struck = []
            Sfx.at("swing", transform.position, isFinisher ? 1 : 0.8, isFinisher ? 0.7 : 0.85)
        }
        if (newState == PlayerState.special && _whirlT <= 0) {
            _whirlT = whirlTime
            _whirlCd = whirlCooldown
            _tick = 0
            Fx.bigDust(transform.position, 14)
            Sfx.at("swing", transform.position, 1, 0.6)
            Director.toast(["For the glen!", "Come on then!", "Mind the blade!"][Fx.rng.int(0, 3)])
        }
    }

    // While he whirls, hits land lighter and don't knock him out of it.
    getHit(dir, dmg) {
        if (whirling) {
            var landed = super.getHit(dir, (dmg * 0.6).round)
            if (landed && state == PlayerState.hit) state = PlayerState.special
            return landed
        }
        return super.getHit(dir, dmg)
    }

    update() {
        _whirlCd = Math.max(0, _whirlCd - Time.deltaTime)
        // A right click is remembered briefly, so one made mid-swing still starts the whirlwind.
        _wantWhirl = altPressed ? 0.4 : Math.max(0, (_wantWhirl == null ? 0 : _wantWhirl) - Time.deltaTime)
        super.update()
        updateGuard(Time.deltaTime)
    }

    // Starts the whirlwind from standing or running.
    tryWhirl() {
        if (_wantWhirl > 0 && _whirlCd <= 0) {
            _wantWhirl = 0
            state = PlayerState.special
            return true
        }
        return false
    }

    update_idle() {
        if (tryWhirl()) return
        super.update_idle()
    }

    update_movement() {
        if (tryWhirl()) return
        super.update_movement()
    }

    // --- The claymore ---

    update_attack() {
        faceAim()
        var dur = animator.duration(swing_anim + _combo)
        animator.speed = swingSpeed
        animator.looping = false
        animator.current = swing_anim + _combo

        _swingTime = _swingTime + Time.deltaTime
        var t = _swingTime * swingSpeed / dur

        // A heavy step into the swing, then he plants his feet.
        if (t < 0.4) {
            move = aimDirection
            moveSpeed = (isFinisher ? 3.5 : 2.5) * (1 - t * 2.5)
        } else {
            move = Vec3.new(0, 0, 0)
        }

        // The blade turns spells in its arc back at their casters, as the swing comes round.
        if (t > 0.1 && t < 0.85) parrySpells()

        // The blade's strike: every skeleton in the arc, once each.
        var from = isFinisher ? 0.2 : 0.3
        var to = isFinisher ? 0.8 : 0.62
        if (t > from && t < to) {
            var fwd = forward
            var any = false
            for (e in GameState.enemies.toList) {
                if (e.isValid && e.health > 0 && !_struck.contains(e)) {
                    var d = e.transform.position - transform.position
                    d.y = 0
                    var m = d.magnitude
                    if (m < swingReach && m > 0.01 && Vec3.dot(d / m, fwd) > swingArc) {
                        _struck.add(e)
                        var dir = d / m
                        var dmg = swingDamage
                        if (e.getHit(dir, dmg)) {
                            any = true
                            registerHit()
                            var point = e.transform.position + Vec3.up * 1.1 - dir * 0.3
                            Fx.sparks(point, dir)
                            Fx.boneHit(point, dir)
                            Fx.number(e.transform.position, isFinisher ? "%(dmg)!" : "%(dmg)", isFinisher ? Vec3.new(0.5, 1, 0.7) : Vec3.new(1, 0.9, 0.6))
                            if (e.health > 0 && e.controller != null) e.controller.applyImpulse(dir * (isFinisher ? 14 : 8))
                        }
                    }
                }
            }
            if (Barrel.smashArc(transform.position, fwd, swingReach, swingArc)) Fx.hitStop(0.04)
            if (any) {
                guard(guardTime)
                Sfx.at("hit", transform.position, 1, isFinisher ? 0.7 : 0.85)
                Fx.hitStop(isFinisher ? 0.16 : 0.1)
                Fx.shake(isFinisher ? 0.26 : 0.14)
                if (isFinisher) Fx.bigDust(transform.position, 18)
            }
        }

        if (_wantWhirl > 0 && _whirlCd <= 0 && (t > 0.5 || _recover > 0)) {
            _wantWhirl = 0
            _combo = 0
            state = PlayerState.special
            return
        }

        // Recovering: the blade comes back up, and clicks wait until it's there.
        if (_recover > 0) {
            if (attacked) _queued = true
            move = Vec3.new(0, 0, 0)
            animator.speed = 1
            animator.looping = true
            animator.current = idle_anim
            _recover = _recover - Time.deltaTime
            if (_recover <= 0) {
                _combo = 0
                moveSpeed = runSpeed
                if (_queued) {
                    state = PlayerState.attack
                } else {
                    state = PlayerState.idle
                }
            }
            return
        }

        // Keeping the combo going: a click lets the next swing cut in before this one ends.
        if (attacked) _queued = true
        if (_queued && !isFinisher && (t >= chainAt || animator.hasEnded)) {
            _combo = _combo + 1
            state = PlayerState.attack
            return
        }
        if (animator.hasEnded) {
            _grace = _grace + Time.deltaTime
            if (isFinisher || _grace > chainGrace) {
                _queued = false
                _recover = recoveryTime
            }
        }
    }

    // A swing knocks incoming spells in its arc back: at their caster if it still stands,
    // else the way they came.
    parrySpells() {
        var fwd = forward
        var chest = transform.position + Vec3.up
        for (p in GameState.projectiles.toList) {
            // A bolt the blade meets breaks.
            if (p.canSmash && p.target != Enemy) {
                var d = p.transform.position - chest
                var flat = Vec3.new(d.x, 0, d.z)
                var m = flat.magnitude
                if (d.magnitude < swingReach && (m < 0.3 || Vec3.dot(flat / m, fwd) > swingArc)) p.smash()
            }
            if (p.canDeflect && p.target != Enemy) {
                var d = p.transform.position - chest
                var flat = Vec3.new(d.x, 0, d.z)
                var m = flat.magnitude
                if (d.magnitude < swingReach && (m < 0.3 || Vec3.dot(flat / m, fwd) > swingArc)) {
                    var back = p.owner != null && p.owner.isValid && p.owner.health > 0 ? p.owner.transform.position + Vec3.up - p.transform.position : p.direction * -1
                    p.deflect(back, Enemy)
                    guard(guardTime)
                    Fx.sparks(p.transform.position, back.normalized)
                    Sfx.at("block", chest, 0.8, 1.2)
                }
            }
        }
    }

    // --- The whirlwind ---

    update_special() {
        var dt = Time.deltaTime
        _whirlT = _whirlT - dt
        _tick = _tick - dt

        animator.looping = true
        animator.speed = 1.3
        animator.current = whirl_anim

        // He trudges where he's steered, slowly.
        move = move.sqrMagnitude > 0 ? screenMove : Vec3.new(0, 0, 0)
        moveSpeed = whirlSpeed

        if (_tick <= 0) {
            _tick = whirlTick
            var any = false
            for (e in GameState.enemies.toList) {
                if (e.isValid && e.health > 0) {
                    var d = e.transform.position - transform.position
                    d.y = 0
                    var m = d.magnitude
                    if (m < whirlRadius && m > 0.01) {
                        var dir = d / m
                        if (e.getHit(dir, whirlDamage)) {
                            any = true
                            registerHit()
                            Fx.sparks(e.transform.position + Vec3.up, dir)
                            Fx.number(e.transform.position, "%(whirlDamage)", Vec3.new(0.6, 1, 0.75))
                            if (e.health > 0 && e.controller != null) e.controller.applyImpulse(dir * 7)
                        }
                    }
                }
            }
            Barrel.smashAround(transform.position, whirlRadius, forward)
            Sfx.at(any ? "hit" : "swing", transform.position, any ? 0.8 : 0.5, Fx.rng.float(0.8, 1.1))
            if (any) {
                guard(whirlGuardTime)
                Fx.shake(0.06)
            }
            Fx.dust(transform.position)
        }

        // Spells that reach the blade fly back the way they came.
        var chest = transform.position + Vec3.up
        for (p in GameState.projectiles.toList) {
            if (p.canSmash && p.target != Enemy && (p.transform.position - chest).magnitude < whirlRadius - 0.3) p.smash()
            if (p.canDeflect && p.target != Enemy && (p.transform.position - chest).magnitude < whirlRadius - 0.3) {
                var back = p.owner != null && p.owner.isValid && p.owner.health > 0 ? p.owner.transform.position + Vec3.up - p.transform.position : p.direction * -1
                p.deflect(back, Enemy)
                Sfx.at("block", chest, 0.7, 1.3)
            }
        }

        if (_whirlT <= 0) {
            _whirlT = 0
            moveSpeed = runSpeed
            state = PlayerState.idle
        }
    }
}

import "director" for Director
