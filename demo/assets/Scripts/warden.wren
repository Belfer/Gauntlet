import "core" for Time
import "math" for Math, Vec3, Vec4, Quat, Mat4
import "framework" for GameObject
import "enemy" for Enemy, EnemyState
import "player" for PlayerState
import "gamestate" for GameState
import "online" for Online
import "fx" for Fx, Sfx
import "interactables" for Pickup
import "waves" for Waves

// The Warden: the last guard at the heart of the Deep, a skeleton warrior grown huge, with an
// axe and a tower of a shield.
//
//   - It stands dormant until the hero comes close (or strikes it), then wakes.
//   - It walks the hero down behind its shield: hits from the front glance off (a fraction lands).
//   - Close up it brings the axe down in a slow, telegraphed smash, or sweeps all around when
//     the hero gets behind it. After a smash it is left open, and hits land harder.
//   - From afar it charges in a straight line. If it runs into a wall it is stunned for a
//     moment, wide open: lead it into one.
//   - Wounded, it leaps onto the hero with a shockwave, and twice calls the garrison to its side.
class Warden is Enemy {
    construct new(data) {
        super(data)
    }

    // Animation slots, in the order of WARDEN_ANIMS in levelgen.py.
    static idle { 0 }
    static walk { 1 }
    static hit { 2 }
    static death { 3 }
    static chop { 4 }
    static taunt { 5 }
    static run { 6 }
    static spin { 7 }
    static leap { 8 }
    static summon { 9 }
    static awaken { 10 }
    static dormant { 11 }
    static guard { 12 }

    // Tunables: set them on Warden.gameobject or in the inspector.
    #!property(type = "float", default = 1300, min = 100, max = 6000, tip = "Hit points")
    maxHealth { (property("maxHealth") * GameState.bossScale).round }
    #!property(type = "float", default = 26, min = 0, max = 80, tip = "Damage of the axe smash")
    smashDamage { property("smashDamage") }
    #!property(type = "float", default = 18, min = 0, max = 80, tip = "Damage of the spinning sweep")
    sweepDamage { property("sweepDamage") }
    #!property(type = "float", default = 20, min = 0, max = 80, tip = "Damage when its charge runs the hero down")
    chargeDamage { property("chargeDamage") }
    #!property(type = "float", default = 22, min = 0, max = 80, tip = "Damage of the leap's shockwave")
    slamDamage { property("slamDamage") }
    #!property(type = "float", default = 2.3, min = 0.5, max = 8, tip = "Walking speed (m/s)")
    walkSpeed { property("walkSpeed") }
    #!property(type = "float", default = 11, min = 2, max = 25, tip = "Charging speed (m/s)")
    chargeSpeed { property("chargeSpeed") }
    #!property(type = "float", default = 0.35, min = 0, max = 1, tip = "Share of a hit to the front that gets past the shield")
    guardShare { property("guardShare") }

    // Read by the HUD (Director.drawBossBar).
    isBoss { true }
    barHeight { 4.6 }
    title { "THE WARDEN" }
    subtitle { "KEEPER OF THE DEEP" }
    revealed { _act != "dormant" }
    enraged { _phase == 3 }
    warded { _act == "summon" }
    phaseMarks { [0.6, 0.25] }

    start() {
        super.start()
        GameState.boss = this
        _axe = GameObject.load("[assets]/GameObjects/Skeletons/Axe.gameobject")
        _shield = GameObject.load("[assets]/GameObjects/Skeletons/Shield.gameobject")
        _yaw = Math.degrees(forward.x.atan(forward.z))
        _phase = 1
        _pending = 0
        _next = 1.5
        _minions = []
        _last = transform.position.copy
        _slow = 0
        animator.blendTime = 0.2
        enter("dormant")
    }

    forward { transform.rotation * Vec3.new(0, 0, 1) }

    enter(act) {
        _act = act
        _t = 0
        _done = false
        _struck = false
        if (Online.isHost) rpc("netAct_", [act, _phase])
    }

    // --- Online, on a client: the host runs the fight; this shows its act for the boss bar ---

    #!rpc(replay = true)
    netAct_(act, phase) {
        _act = act
        _phase = phase
        _t = 0
    }

    puppetUpdate() {
        super.puppetUpdate()
        if (_gone) return
        _t = _t + Time.deltaTime
        if (_act == "dying") {
            var fade = Math.clamp((_t - 2.5) / 1.5, 0, 1)
            meshRenderer.setFloat("Dissolve", fade)
            _axe.meshRenderer.setFloat("Dissolve", fade)
            _shield.meshRenderer.setFloat("Dissolve", fade)
        }
        attach()
    }

    netRemove() {
        if (_gone) return
        _gone = true
        _axe.destroy()
        _shield.destroy()
        destroy()
    }

    // Plays a clip once from its start (or keeps looping one).
    play(slot, speed, loop) {
        animator.speed = speed
        animator.looping = loop
        animator.current = slot
    }
    replay(slot, speed) {
        animator.looping = false
        animator.current = slot == Warden.idle ? Warden.walk : Warden.idle
        play(slot, speed, false)
    }

    // Seconds into a clip played at a speed, as a share of it.
    progress(slot, speed) { _t * speed / animator.duration(slot) }

    // --- Being hit ---

    getHit(dir, dmg) {
        if (puppet || _act == "dying" || state == EnemyState.dead) return false
        if (_act == "dormant") wake()

        var share = 1
        var front = Vec3.dot(Vec3.new(dir.x, 0, dir.z), forward) < -0.3
        if (_act == "recover") {
            share = 1.5
        } else if (_act == "stunned") {
            share = 2
        } else if (_act == "summon") {
            share = 0.3
        } else if (front && (_act == "stalk" || _act == "awaken")) {
            share = guardShare
            Fx.number(transform.position + Vec3.up * 3.2, "guard", Vec3.new(0.75, 0.75, 0.8))
            Sfx.at("block", transform.position, 0.7, 0.8)
            Fx.sparks(_shield.transform.position, Vec3.new(-dir.x, 0, -dir.z))
        }
        if (!super.getHit(dir, Math.max(1, (dmg * share).round))) return false
        if (health <= 0) {
            die()
        } else {
            var t = health / maxHealth
            var phase = t <= 0.25 ? 3 : (t <= 0.6 ? 2 : 1)
            if (phase > _phase && phase > _pending) _pending = phase
        }
        return true
    }

    wake() {
        if (_act != "dormant") return
        enter("awaken")
        replay(Warden.awaken, 1)
        Sfx.at("bones", transform.position, 1, 0.5)
        Fx.bigDust(transform.position, 30)
        Fx.shake(0.25)
    }

    die() {
        state = EnemyState.dead
        enter("dying")
        replay(Warden.death, 0.8)
        Sfx.at("bones", transform.position, 1, 0.45)
        Sfx.at("block", transform.position, 1, 0.5)
        Fx.hitStop(0.25)
        Fx.shake(0.45)
        GameState.kills = GameState.kills + 1
    }

    // --- Frame ---

    update() {
        if (_gone) return
        if (puppet) return super.update()
        var dt = Time.deltaTime
        _t = _t + dt
        _next = _next - dt

        var player = GameState.pickTarget(target, transform.position)
        if (player != null && !player.isValid) player = null
        target = player
        var to = forward
        var dist = 100
        if (player != null) {
            to = player.transform.position - transform.position
            to.y = 0
            dist = to.magnitude
            to = dist > 0.01 ? to / dist : forward
        }
        var playerDown = player == null || player.state == PlayerState.dead || player.health <= 0

        move = Vec3.new(0, 0, 0)
        moveSpeed = 1
        var mul = [1, 1.15, 1.35][_phase - 1]

        if (_act == "dormant") {
            play(Warden.dormant, 1, true)
            if (dist < 11) wake()

        } else if (_act == "awaken") {
            if (_t > 0.8 && !_done) {
                _done = true
                Director.toast("THE WARDEN STIRS")
                Sfx.at("spell_cast", transform.position, 1, 0.4)
            }
            turn(to, 2)
            if (animator.hasEnded || _t > 3) {
                enter("roar")
                replay(Warden.taunt, 1)
            }

        } else if (_act == "roar") {
            turn(to, 4)
            if (_t > 0.4 && !_done) {
                _done = true
                Fx.shake(0.3)
                Sfx.at("bones", transform.position, 1, 0.4)
            }
            if (animator.hasEnded || _t > 2.5) enter("stalk")

        } else if (_act == "stalk") {
            // Phase changes wait for it to be on its feet.
            if (_pending > _phase) {
                _phase = _pending
                enter("summon")
                replay(Warden.summon, 0.9)
                Director.toast(_phase == 3 ? "The Warden calls the last of the garrison" : "The Warden calls the garrison")
                Sfx.at("spell_cast", transform.position, 1, 0.5)
            } else if (playerDown) {
                play(Warden.idle, 1, true)
            } else {
                turn(to, 3 * mul)
                if (dist > 2.6) {
                    move = to
                    moveSpeed = walkSpeed * mul
                    play(Warden.walk, 0.9 * mul, true)
                } else {
                    play(Warden.idle, 1, true)
                }
                if (_next <= 0) choose(dist, to)
            }

        } else if (_act == "smash") {
            var speed = 0.75 * mul
            var p = progress(Warden.chop, speed)
            if (p < 0.3) turn(to, 4)
            var at = transform.position + forward * 2.6
            // The telegraph: a red glow where the axe will land.
            if (p < 0.45 && (_t * 10).floor % 2 == 0) Fx.glow(at + Vec3.up * 0.1, Vec4.new(1, 0.25, 0.15, 0.9), 2)
            if (p >= 0.45 && !_struck) {
                _struck = true
                Fx.bigDust(at, 30)
                Fx.shake(0.32)
                Sfx.at("block", at, 1, 0.5)
                Sfx.at("hit", at, 1, 0.6)
                strike(player, at, 2.4, smashDamage, 14)
            }
            if (animator.hasEnded || p > 1) open(1.2)

        } else if (_act == "sweep") {
            var speed = 0.9 * mul
            var p = progress(Warden.spin, speed)
            if (p > 0.3 && p < 0.7 && !_struck) {
                if (player != null && dist < 3.8) {
                    _struck = true
                    strike(player, transform.position, 3.8, sweepDamage, 18)
                }
                if ((_t * 12).floor % 2 == 0) Fx.dust(transform.position + forward * 2)
            }
            if (p > 0.3 && !_done) {
                _done = true
                Sfx.at("swing", transform.position, 1, 0.55)
            }
            if (animator.hasEnded || p > 1) rest()

        } else if (_act == "windup") {
            // Lowers its head and paws the ground before charging.
            turn(to, 5)
            play(Warden.guard, 1, false)
            if ((_t * 8).floor % 2 == 0) Fx.dust(transform.position - forward)
            if (_t > 0.75) {
                enter("charge")
                _dir = forward
                _last = transform.position.copy
                _slow = 0
                Sfx.at("bones", transform.position, 0.8, 0.6)
            }

        } else if (_act == "charge") {
            play(Warden.run, 1.5, true)
            move = _dir
            moveSpeed = chargeSpeed * mul
            if ((_t * 14).floor % 2 == 0) Fx.dust(transform.position)
            if (!_struck && player != null && dist < 2.4 && Vec3.dot(to, _dir) > 0.1) {
                _struck = true
                var side = Vec3.new(_dir.z, 0, -_dir.x)
                if (Vec3.dot(side, to) < 0) side = side * -1
                if (player.getHit(_dir, chargeDamage)) {
                    player.controller.applyImpulse(side * 16 + _dir * 8)
                    Fx.shake(0.3)
                    Sfx.at("hit", player.transform.position, 1, 0.7)
                }
            }
            // Ran into something: a wall stops it cold and leaves it dazed.
            var moved = transform.position - _last
            moved.y = 0
            var expected = chargeSpeed * mul * dt
            _last = transform.position.copy
            if (_t > 0.2 && expected > 0.001 && moved.magnitude < expected * 0.3) {
                _slow = _slow + 1
            } else {
                _slow = 0
            }
            if (_slow >= 2) {
                enter("stunned")
                replay(Warden.hit, 0.6)
                Director.toast("The Warden is stunned!")
                Fx.bigDust(transform.position + _dir * 1.2, 36)
                Fx.shake(0.4)
                Sfx.at("block", transform.position, 1, 0.45)
            } else if (_t > 1.4) {
                rest()
            }

        } else if (_act == "stunned") {
            if (animator.hasEnded) play(Warden.idle, 0.5, true)
            if ((_t * 3).floor % 2 == 0) Fx.glow(transform.position + Vec3.up * 4, Vec4.new(1, 0.9, 0.4, 0.8), 1)
            if (_t > 2.2) rest()

        } else if (_act == "leap") {
            var speed = 0.8 * mul
            var p = progress(Warden.leap, speed)
            if (p < 0.15) {
                turn(to, 6)
                if (player != null) _goal = player.transform.position.copy
            }
            if (_goal != null && (_t * 10).floor % 2 == 0 && p < 0.5) Fx.glow(_goal + Vec3.up * 0.1, Vec4.new(1, 0.25, 0.15, 0.9), 2)
            if (p >= 0.15 && p < 0.5 && _goal != null) {
                var d = _goal - transform.position
                d.y = 0
                var left = (0.5 - p) * animator.duration(Warden.leap) / speed
                if (d.magnitude > 0.3 && left > 0.01) {
                    move = d.normalized
                    moveSpeed = Math.min(14, d.magnitude / left)
                }
            }
            if (p >= 0.5 && !_struck) {
                _struck = true
                Fx.bigDust(transform.position, 44)
                Fx.shake(0.45)
                Sfx.at("block", transform.position, 1, 0.4)
                Sfx.at("bones", transform.position, 1, 0.5)
                strike(player, transform.position, 4.2, slamDamage, 16)
            }
            if (animator.hasEnded || p > 1) open(1.0)

        } else if (_act == "summon") {
            var p = progress(Warden.summon, 0.9)
            if (p > 0.5 && !_done) {
                _done = true
                raise(_phase == 3 ? ["warrior", "rogue", "rogue", "mage"] : ["rogue", "rogue", "minion", "minion"], player)
            }
            if (animator.hasEnded || p > 1) rest()

        } else if (_act == "recover") {
            play(Warden.idle, 0.6, true)
            if (_t > _open) rest()

        } else if (_act == "dying") {
            dying()
            if (_gone) return
        }

        updateMinions(dt, player)
        super.update()
        attach()
    }

    // Picks the next attack.
    choose(dist, to) {
        var behind = Vec3.dot(forward, to) < 0.2
        var roll = Fx.rng.float()
        if (dist < 4.2) {
            if (behind || roll < 0.35) {
                enter("sweep")
                replay(Warden.spin, 0.9)
            } else {
                enter("smash")
                replay(Warden.chop, 0.75)
                Sfx.at("swing", transform.position, 0.8, 0.5)
            }
        } else if (dist < 15) {
            if (_phase >= 2 && roll < 0.5) {
                enter("leap")
                _goal = null
                replay(Warden.leap, 0.8)
                Sfx.at("swing", transform.position, 0.9, 0.5)
            } else {
                enter("windup")
            }
        } else {
            _next = 0.5
        }
    }

    // Back to walking after a pause that shortens as it weakens.
    rest() {
        enter("stalk")
        _next = Fx.rng.float(0.9, 1.6) * [1, 0.85, 0.6][_phase - 1]
    }

    // Left open after a heavy blow: hits land harder for a moment.
    open(seconds) {
        enter("recover")
        _open = seconds
        Fx.number(transform.position + Vec3.up * 3.5, "open!", Vec3.new(1, 0.85, 0.4))
    }

    // Hurts the hero if it is within reach of a point, and throws them back.
    strike(player, at, reach, damage, push) {
        if (player == null || player.health <= 0) return
        var d = player.transform.position - at
        d.y = 0
        if (d.magnitude > reach) return
        var dir = d.magnitude > 0.01 ? d.normalized : forward
        if (player.getHit(dir, damage)) {
            player.controller.applyImpulse(dir * push)
            Fx.sparks(player.transform.position + Vec3.up, dir)
        }
    }

    // Turns towards a flat direction at a rate.
    turn(dir, rate) {
        var want = Math.degrees(dir.x.atan(dir.z))
        _yaw = _yaw + (Math.mod(want - _yaw + 180, 360) - 180) * Math.min(1, rate * Time.deltaTime)
        transform.rotation = Quat.euler(0, _yaw, 0)
    }

    // --- The garrison ---

    static files {
        return { "minion": "SkeletonMinion", "rogue": "SkeletonRogue", "warrior": "SkeletonWarrior", "mage": "SkeletonMage" }
    }

    raise(kinds, player) {
        for (k in kinds) {
            var pos = Waves.spotNear(transform.position)
            var obj = GameObject.load("[assets]/GameObjects/Skeletons/%(Warden.files[k]).gameobject")
            Online.spawned(obj, "[assets]/GameObjects/Skeletons/%(Warden.files[k]).gameobject")
            obj.transform.position = pos
            _minions.add([obj, 0])
            Fx.bigDust(pos, 14)
            Fx.death(pos)
            Sfx.at("bones", pos, 0.8, 0.8)
        }
    }

    // New skeletons come up already hunting the hero.
    updateMinions(dt, player) {
        var i = 0
        while (i < _minions.count) {
            var m = _minions[i]
            // One a necromancer turned is no longer the boss's.
            if (!m[0].isValid || m[0].ally) {
                _minions.removeAt(i)
            } else {
                m[1] = m[1] + dt
                var s = m[0].state
                if (m[1] < 1 && player != null && (s == null || s == EnemyState.idle || s == EnemyState.roaming)) {
                    m[0].target = player
                    m[0].state = EnemyState.seeking
                }
                i = i + 1
            }
        }
    }

    // --- Falling ---

    dying() {
        if (!_done) {
            _done = true
            Director.toast("The Warden falls")
            for (m in _minions) {
                if (m[0].isValid && m[0].health > 0) m[0].getHit(Vec3.new(0, 0, 1), 100000)
            }
        }
        if (_t > 1.2 && !_paid) {
            _paid = true
            Fx.bigDust(transform.position, 40)
            Fx.shake(0.3)
            Pickup.burst(transform.position + Vec3.up * 1.5, transform.position.y, 30, 0)
        }
        var fade = Math.clamp((_t - 2.5) / 1.5, 0, 1)
        meshRenderer.setFloat("Dissolve", fade)
        _axe.meshRenderer.setFloat("Dissolve", fade)
        _shield.meshRenderer.setFloat("Dissolve", fade)
        if (_t > 4.2 && !_gone) {
            _gone = true
            _axe.destroy()
            _shield.destroy()
            onRemoved()
            destroy()
        }
    }

    // Keeps the axe and shield in its hands.
    attach() {
        if (_gone) return
        var offset = Mat4.trs(Vec3.new(0, 0, 0), Quat.euler(0, 0, 0), Vec3.new(0.01, 0.01, 0.01))
        _axe.transform.matrix = transform.matrix * animator.getBoneMatrix("handslot.r") * offset
        _shield.transform.matrix = transform.matrix * animator.getBoneMatrix("handslot.l") * offset
    }
}

import "director" for Director
