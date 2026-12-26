import "core" for Time
import "math" for Math, Vec3, Vec4
import "player" for Player, PlayerState
import "enemy" for Enemy, EnemyState
import "skeleton" for Skeleton
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "online" for Online
import "interactables" for Barrel

// The necromancer: a light two-handed staff she fights with up close, in a quick four-hit combo,
// and the dead she turns against each other on right mouse.
//
// Tap right mouse: the nearest skeleton is turned where it stands and fights for her at full
// strength (a "turned" thrall). Hold it: everything around her is marked. A mark poisons, a
// little at a time, and fades after a while; a marked skeleton that dies rises as a thrall, at
// middling strength if she (her staff or her poison) killed it ("reaped"), weak if anyone else
// did ("risen"). Thralls wither away after a while (Skeleton.raise in skeleton.wren).
class Necromancer is Player {
    construct new(data) {
        super(data)
    }

    // Animation slots, in the order of NECROMANCER_ANIMS in levelgen.py.
    idle_anim { 0 }
    running_anim { 2 }
    strafe_left_anim { 3 }
    strafe_right_anim { 4 }
    walking_backwards_anim { 5 }
    channel_anim { 6 }
    swing_anim { 7 }          // 7, 8, 9, 10: slice, stab, chop, spin
    hit_anim { 11 }
    death_anim { 12 }
    turn_anim { 13 }
    mark_anim { 14 }

    runSpeed { 5.3 }

    gear { [["Staff", "handslot.r"]] }
    staff { gearItem(0) }

    // Right mouse is her raising, not a roll.
    altState { null }

    // --- Tunables: the staff ---
    comboLength { 4 }
    swingDamage { [16, 18, 22, 36][_combo] }
    swingReach { [2.6, 3.0, 2.6, 2.9][_combo] }
    // How wide each swing cuts (dot with facing): the stab is narrow, the last spins all round.
    swingArc { [0.0, 0.6, 0.2, -1.1][_combo] }
    swingSpeed { [1.9, 2.0, 1.8, 1.5][_combo] }
    // When in each swing the staff connects (fractions of the swing).
    strikeFrom { [0.25, 0.3, 0.3, 0.2][_combo] }
    strikeTo { [0.6, 0.55, 0.6, 0.75][_combo] }
    // A click chains the next swing this far into the current one.
    chainAt { 0.5 }
    isFinisher { _combo == comboLength - 1 }

    // --- Tunables: raising ---
    // Released before this (seconds), right mouse is a tap: turn. Held this long, it marks.
    tapWindow { 0.3 }
    markCharge { 0.9 }
    turnRange { 8 }
    turnCooldown { 12 }
    markRadius { 5 }
    markCooldown { 9 }
    markTime { 7 }
    poisonTick { 0.5 }
    poisonDamage { 3 }
    // Seconds a marked one lies dead before it rises.
    riseDelay { 0.9 }
    // The most thralls she keeps: raising another crumbles the one with the least time left.
    maxThralls { 5 }

    start() {
        super.start()
        _combo = 0
        _queued = false
        _swingTime = 0
        _struck = []
        _recover = 0
        _turnCd = 0
        _markCd = 0
        _castT = 0
        _cast = null
        _wantCast = 0
        _ringT = 0
        _marks = []
    }

    // Her thralls still standing.
    thralls { GameState.allies.where {|a| a.isValid && a.health > 0 && a.master == this }.toList }

    // The HUD shows her thralls as pips.
    ammo { [thralls.count, maxThralls, 1] }
    ammoLabel { "THRALLS" }

    // Cooldowns, 0 to 1 (1: ready), for anything that wants to show them.
    turnReady { _turnCd <= 0 }
    markReady { _markCd <= 0 }

    update() {
        var dt = Time.deltaTime
        _turnCd = Math.max(0, _turnCd - dt)
        _markCd = Math.max(0, _markCd - dt)
        // A right click is remembered briefly, so one made mid-swing still starts a cast.
        _wantCast = altPressed ? 0.3 : Math.max(0, _wantCast - dt)
        super.update()
        if (!puppet) updateMarks(dt)
        // The staff smoulders green while a raising is ready.
        if (staff != null && staff.isValid) {
            var k = turnReady || markReady ? 0.18 + (Time.time * 3).sin * 0.06 : 0
            if (_cast == "charge") k = 0.25 + 0.35 * Math.min(1, _castT / markCharge)
            staff.meshRenderer.highlight = Vec4.new(0.55, 1, 0.3, k)
        }
    }

    // The end of the staff, where her magic leaves from.
    // The staff runs along its X axis, tip towards +X (as the wizard's does).
    staffTip { staff.transform.position + staff.transform.rotation * Vec3.new(0.9, 0, 0) }

    // --- Starting a raising ---

    tryCast() {
        if (_wantCast <= 0) return false
        _wantCast = 0
        if (!turnReady && !markReady) {
            Sfx.play("denied", 0.5)
            return false
        }
        state = PlayerState.special
        return true
    }

    update_idle() {
        if (tryCast()) return
        super.update_idle()
    }

    update_movement() {
        if (tryCast()) return
        super.update_movement()
    }

    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)
        if (newState == PlayerState.attack) {
            _queued = false
            _recover = 0
            _swingTime = 0
            _struck = []
            Sfx.at("whoosh", transform.position, isFinisher ? 0.8 : 0.5, isFinisher ? 0.8 : 1.15 + _combo * 0.05)
        }
        if (newState == PlayerState.special) {
            _cast = "charge"
            _castT = 0
            _ringT = 0
            Sfx.at("spell_cast", transform.position, 0.4, 0.55)
        } else {
            _cast = null
        }
    }

    // --- The staff ---

    update_attack() {
        faceAim()
        var slot = swing_anim + _combo
        var dur = animator.duration(slot)
        animator.speed = swingSpeed
        animator.looping = false
        animator.current = slot

        _swingTime = _swingTime + Time.deltaTime
        var t = _swingTime * swingSpeed / dur

        // A quick step into each swing.
        if (t < 0.35) {
            move = aimDirection
            moveSpeed = (isFinisher ? 3 : 4.5) * (1 - t / 0.35)
        } else {
            move = Vec3.new(0, 0, 0)
        }

        // The staff turns spells in its arc back at their casters, as it comes round.
        if (t > 0.1 && t < 0.85) parrySpells()

        // The staff sweeps every skeleton in its arc, once each.
        if (t > strikeFrom && t < strikeTo) {
            var fwd = forward
            var any = false
            GameState.reaper = this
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
                            Fx.boneHit(point, dir)
                            Fx.number(e.transform.position, isFinisher ? "%(dmg)!" : "%(dmg)", isFinisher ? Vec3.new(0.7, 1, 0.4) : Vec3.new(1, 0.9, 0.6))
                            if (e.health > 0 && e.controller != null) e.controller.applyImpulse(dir * (isFinisher ? 10 : 4))
                            if (marked(e)) Fx.necro(point, 4)
                        }
                    }
                }
            }
            GameState.reaper = null
            if (Barrel.smashArc(transform.position, fwd, swingReach, swingArc)) Fx.hitStop(0.03)
            if (any) {
                Sfx.at("hit", transform.position, 0.9, isFinisher ? 0.8 : 1.1)
                Fx.hitStop(isFinisher ? 0.1 : 0.035)
                Fx.shake(isFinisher ? 0.16 : 0.05)
                if (isFinisher) Fx.necro(transform.position + Vec3.up * 0.4, 16)
            }
        }

        // A right click cuts the swing short once its blow has landed.
        if (_wantCast > 0 && (t > strikeTo || _recover > 0) && tryCast()) {
            _combo = 0
            return
        }

        // After the finisher, a breath to bring the staff back round.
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
                state = _queued ? PlayerState.attack : PlayerState.idle
            }
            return
        }

        // Clicks are buffered, and chain the next swing before this one ends.
        if (attacked) _queued = true
        if (_queued && !isFinisher && (t >= chainAt || animator.hasEnded)) {
            _combo = _combo + 1
            state = PlayerState.attack
            return
        }
        if (animator.hasEnded) {
            if (isFinisher) {
                _queued = false
                _recover = 0.25
            } else {
                _combo = 0
                moveSpeed = runSpeed
                state = PlayerState.idle
            }
        }
    }

    // A swing knocks incoming spells in its arc back: at their caster if it still stands, else the
    // way they came. A crossbow bolt it meets breaks.
    parrySpells() {
        var fwd = forward
        var chest = transform.position + Vec3.up
        var reach = swingReach + 0.4
        for (p in GameState.projectiles.toList) {
            if (p.target == Enemy) continue
            var d = p.transform.position - chest
            var flat = Vec3.new(d.x, 0, d.z)
            var m = flat.magnitude
            var inArc = d.magnitude < reach && (m < 0.3 || Vec3.dot(flat / m, fwd) > swingArc)
            if (!inArc) continue
            if (p.canSmash) p.smash()
            if (p.canDeflect) {
                var back = p.owner != null && p.owner.isValid && p.owner.health > 0 ? p.owner.transform.position + Vec3.up - p.transform.position : p.direction * -1
                p.deflect(back, Enemy)
                Fx.sparks(p.transform.position, back.normalized)
                Fx.necro(p.transform.position, 6)
                Sfx.at("block", chest, 0.8, 1.25)
                Fx.hitStop(0.03)
            }
        }
    }

    // --- Raising ---

    update_special() {
        var dt = Time.deltaTime
        if (_cast == "charge") return updateCharge(dt)

        // The cast plays out, rooted.
        move = Vec3.new(0, 0, 0)
        animator.speed = 1.5
        animator.looping = false
        animator.current = _cast == "turn" ? turn_anim : mark_anim
        if (animator.hasEnded) {
            moveSpeed = runSpeed
            state = PlayerState.idle
        }
    }

    // Right mouse held: she can shuffle while it builds. A short press turns, a long one marks.
    updateCharge(dt) {
        _castT = _castT + dt
        faceAim()
        move = move.sqrMagnitude > 0 ? screenMove : Vec3.new(0, 0, 0)
        moveSpeed = runSpeed * 0.45
        animator.speed = 1
        animator.looping = true
        animator.current = channel_anim

        var k = Math.min(1, _castT / markCharge)
        if (Fx.rng.float() < dt * 30 * Fx.particleScale) Fx.glow(staffTip, Vec4.new(0.6, 1, 0.35, 1), 1)
        // Past a tap, the ring she will mark grows out around her.
        if (markReady && _castT > tapWindow) {
            _ringT = _ringT - dt
            if (_ringT <= 0) {
                _ringT = 0.08
                Fx.markRing(transform.position, markRadius * (0.35 + 0.65 * k), 14)
            }
        }

        if (!altHeld) {
            if (_castT < tapWindow) return turn()
            // Let go between a tap and a full hold: nothing happens.
            Sfx.at("spell_hit", staffTip, 0.3, 0.6)
            moveSpeed = runSpeed
            state = PlayerState.idle
            return
        }
        if (_castT >= markCharge) {
            if (markReady) return mark()
            // Nothing to mark with yet: keep holding, or let go.
        }
    }

    // The tap: the nearest skeleton in reach turns where it stands, at full strength.
    turn() {
        if (!turnReady) return fizzle("not ready")
        var best = null
        var bestD = turnRange
        var near = null
        var nearD = turnRange
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && e.state != EnemyState.dead && !e.isTreasure) {
                var d = (e.transform.position - transform.position).magnitude
                if (d < nearD) {
                    near = e
                    nearD = d
                }
                if (d < bestD && e is Skeleton && e.canRaise) {
                    best = e
                    bestD = d
                }
            }
        }
        if (best == null) return fizzle(near != null ? "resists" : "no one")
        _turnCd = turnCooldown
        _cast = "turn"
        var to = best.transform.position + Vec3.up * 1.1
        Fx.soulBeam(staffTip, to)
        Fx.necro(to, 20)
        Fx.shake(0.12)
        Sfx.at("spell_cast", transform.position, 0.9, 0.5)
        raiseThrall(best, "turned")
        Fx.number(best.transform.position, "turned", Vec3.new(0.6, 1, 0.35))
        member.rumble(0.3, 0.4, 0.15)
    }

    // The hold: everything around her is marked.
    mark() {
        _markCd = markCooldown
        _cast = "mark"
        var at = transform.position
        Fx.markRing(at, markRadius, 40)
        Fx.necro(at + Vec3.up * 0.3, 30)
        Fx.shake(0.14)
        Sfx.at("spell_cast", at, 1, 0.45)
        Sfx.at("bones", at, 0.6, 0.6)
        var n = 0
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && e.state != EnemyState.dead && !e.isTreasure) {
                var d = e.transform.position - at
                d.y = 0
                if (d.magnitude < markRadius) {
                    addMark(e)
                    n = n + 1
                    Fx.necro(e.transform.position + Vec3.up * 0.8, 8)
                }
            }
        }
        if (n > 0) Fx.number(at + Vec3.up * 0.6, n > 1 ? "%(n) marked" : "marked", Vec3.new(0.6, 1, 0.35))
        member.rumble(0.35, 0.5, 0.2)
    }

    fizzle(word) {
        Fx.necro(staffTip, 6)
        Fx.number(transform.position, word, Vec3.new(0.65, 0.75, 0.6))
        Sfx.play("denied", 0.5)
        _turnCd = Math.max(_turnCd, 0.5)
        moveSpeed = runSpeed
        state = PlayerState.idle
    }

    // --- Marks ---

    // Each mark: [enemy, seconds left, seconds to the next drop of poison, seconds until it
    // rises (null while it lives), the tier it rises as].
    marked(e) { _marks.any {|m| m[0] == e } }
    markCount { _marks.count }

    addMark(e) {
        for (m in _marks) {
            if (m[0] == e) {
                m[1] = markTime
                return
            }
        }
        _marks.add([e, markTime, poisonTick, null, null])
    }

    updateMarks(dt) {
        var i = 0
        while (i < _marks.count) {
            var m = _marks[i]
            var e = m[0]
            var keep = true
            if (!e.isValid || e.ally) {
                keep = false
            } else if (m[3] != null) {
                // Dead, waiting to rise.
                m[3] = m[3] - dt
                if (Fx.rng.float() < dt * 12) Fx.glow(e.transform.position + Vec3.up * 0.3, Skeleton.thrallColor(m[4]), 1)
                if (m[3] <= 0) {
                    keep = false
                    if (e.state == EnemyState.dead && e.canRaise) raiseThrall(e, m[4])
                }
            } else if (e.health <= 0 || e.state == EnemyState.dead) {
                // It fell: she reaped it herself, or someone else did. Only the common dead rise.
                if (e is Skeleton && e.canRaise) {
                    m[4] = e.reapedBy == this ? "reaped" : "risen"
                    m[3] = riseDelay
                    Fx.necro(e.transform.position + Vec3.up * 0.5, 10)
                } else {
                    keep = false
                }
            } else {
                m[1] = m[1] - dt
                m[2] = m[2] - dt
                if (m[2] <= 0) {
                    m[2] = poisonTick
                    GameState.reaper = this
                    e.poison(poisonDamage)
                    GameState.reaper = null
                    Fx.poison(e.transform.position)
                }
                if (m[1] <= 0) keep = false
            }
            if (keep) {
                i = i + 1
            } else {
                _marks.removeAt(i)
            }
        }
    }

    // Raises e as one of her thralls; past her limit, the one with the least time left crumbles.
    raiseThrall(e, tier) {
        var mine = thralls
        if (mine.count >= maxThralls) {
            var weakest = mine[0]
            for (t in mine) {
                if (t.lifeLeft < weakest.lifeLeft) weakest = t
            }
            weakest.crumble()
        }
        e.raise(this, tier)
        var c = Skeleton.thrallColor(tier)
        if (tier != "turned") Fx.number(e.transform.position, tier == "reaped" ? "reaped" : "risen", Vec3.new(c.x, c.y, c.z))
    }

    // Her thralls go with her when she leaves (a swap on the start screen).
    despawn() {
        for (t in thralls) t.crumble()
        super.despawn()
    }
}
