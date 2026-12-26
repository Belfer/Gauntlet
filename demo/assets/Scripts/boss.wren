import "random" for Random
import "core" for Time
import "math" for Math, Vec3, Vec4, Quat, Mat4
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Animator
import "enemy" for Enemy, EnemyState
import "skeleton" for SkeletonMinion
import "player" for Player, PlayerState
import "gamestate" for GameState
import "director" for Director
import "fx" for Fx, Sfx
import "online" for Online

// The final boss, in three parts:
// - Captive: the minion locked behind the sanctum gate, who keeps swinging at you through the
//   bars. The first two runs he just dies. On the third (two story runs won, kept in the player
//   save) he gets back up, sheds his body, grows wings and warps the level away to the aerie.
// - Demigod: what he becomes there, a small bone drake. Its body flies above a tall hitbox on
//   the ground, so every hero's attacks reach it: it keeps its distance and rains bone-fire,
//   dives at you and lands, open to the blade for a moment, and calls up the dead. Burst it down
//   too fast and it punishes you with a bigger wave of them.
// - BoneAvatar and DrakeRig: the drake's look, made from the kit's own parts: his skeleton
//   scaled up, with blades for wing bones, horns and tail spines.

// The demigod's body: the captive's skeleton, without physics, which the boss scripts move.
#!components(Transform, MeshFilter, MeshRenderer, Animator)
class BoneAvatar is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _anim = component(Animator)
    }

    transform { _trx }
    meshFilter { _mf }
    meshRenderer { _mr }
    animator { _anim }

    // Animation slots, the order of the Animator's list in DemigodBody.gameobject.
    static fly { 0 }
    static shoot { 1 }
    static summon { 2 }
    static hit { 3 }
    static death { 4 }
    static taunt { 5 }
    static land { 6 }
    static stand { 7 }
    static arrive { 8 }
    static takeoff { 9 }

    play(slot, loop) {
        animator.looping = loop
        animator.current = slot
    }

    // Starts a clip again even if it is the one playing.
    replay(slot, loop) {
        animator.current = slot == BoneAvatar.fly ? BoneAvatar.stand : BoneAvatar.fly
        play(slot, loop)
    }

    start() {
        animator.blendTime = 0.2
    }

    update() {}
}

// Bone wings, horns and tail spines on a BoneAvatar, made of the skeletons' blades and moved
// each frame from the avatar's bones.
class DrakeRig {
    static blade { "[assets]/GameObjects/Skeletons/Blade.gameobject" }

    construct new(body) {
        _body = body
        _parts = []
        // Four finger bones a wing: [object, side, finger].
        _wings = []
        for (side in [-1, 1]) {
            for (i in 0...4) _wings.add([add(), side, i])
        }
        _horns = [[add(), -1], [add(), 1]]
        _tail = [add(), add(), add()]
        _phase = 0
        _grow = 1
        _spread = 1
        _flap = 1
        _sheen = Vec4.new(0.75, 0.4, 1, 0.02)
        _flash = 0
    }

    add() {
        var p = GameObject.load(DrakeRig.blade)
        _parts.add(p)
        return p
    }

    // How far grown the wings, horns and tail are (0..1): they sprout as the captive rises.
    grow { _grow }
    grow=(v) { _grow = v }

    // Wings open (1) or folded along the back (0).
    spread { _spread }
    spread=(v) { _spread = v }

    // Wingbeats per second, roughly.
    flap { _flap }
    flap=(v) { _flap = v }

    // A colour laid over the bones (rgb, strength): violet, or angry red when enraged.
    sheen=(v) { _sheen = v }

    flash() { _flash = 1 }

    // Roughly where the head is, in the world: bone-fire comes from here.
    head {
        var a = _horns[0][0].transform.position
        var b = _horns[1][0].transform.position
        return (a + b) * 0.5
    }

    // Where the wings meet the back.
    back { _wings[0][0].transform.position }

    bone(name) { _body.transform.matrix * _body.animator.getBoneMatrix(name) }

    // A blade (authored in cm, pointing along +Y from its grip) placed on a bone.
    place(part, frame, pos, rot, length) {
        var k = 0.01 * length * Math.max(_grow, 0.001)
        part.transform.matrix = frame * Mat4.trs(pos, rot, Vec3.new(k, k, k))
    }

    update(dt) {
        _phase = _phase + dt * _flap * Num.pi * 2
        _flash = Math.max(0, _flash - dt * 6)

        var chest = bone("chest")
        var rise = [62, 40, 18, -4]      // finger angle above the horizon, open
        var sweep = [4, 20, 38, 56]      // and how far back it points
        var length = [1.25, 1.45, 1.3, 1.05]
        for (w in _wings) {
            var part = w[0]
            var s = w[1]
            var i = w[2]
            // Each finger trails the one before it a little, so the wing ripples.
            var beat = (_phase - i * 0.35).sin * 32 * _spread
            var up = Math.lerp(-70, rise[i], _spread) + beat
            var back = Math.lerp(80, sweep[i], _spread)
            var rot = Quat.euler(0, s * back, 0) * Quat.euler(0, 0, -s * (90 - up))
            place(part, chest, Vec3.new(s * 0.1, 0.12, -0.2), rot, length[i])
        }

        var head = bone("head")
        for (h in _horns) {
            var s = h[1]
            place(h[0], head, Vec3.new(s * 0.13, 0.32, 0.02), Quat.euler(0, 0, -s * 25) * Quat.euler(-40, 0, 0), 0.4)
        }

        var hips = bone("hips")
        for (i in 0..._tail.count) {
            var wave = (_phase * 0.5 - i * 0.8).sin * 14
            var rot = Quat.euler(0, (i - 1) * 14 + wave, 0) * Quat.euler(-104 - i * 4, 0, 0)
            place(_tail[i], hips, Vec3.new(0, 0, -0.18), rot, [0.9, 1.15, 0.9][i])
        }

        var c = _sheen
        var f = _flash
        var tint = Vec4.new(Math.lerp(c.x, 1, f), Math.lerp(c.y, 0.95, f), Math.lerp(c.z, 0.9, f), Math.max(c.w, f * 0.75))
        _body.meshRenderer.highlight = tint
        for (p in _parts) p.meshRenderer.highlight = tint

        // Soul-light drifts off the wings.
        if (_grow > 0.3 && Fx.rng.float() < dt * 30) {
            var w = _wings[Fx.rng.int(0, _wings.count)][0]
            var d = w.transform.rotation * Vec3.up
            Fx.glow(w.transform.position + d * Fx.rng.float(0.3, 1.4), Vec4.new(0.7, 0.4, 1, 0.8), 1)
        }
    }

    // Burns the drake away (0..1), body and bones.
    dissolve(amount) {
        _body.meshRenderer.setFloat("Dissolve", amount)
        for (p in _parts) p.meshRenderer.setFloat("Dissolve", amount)
    }
}

// The minion behind the sanctum gate. Fights like any minion; what happens when he falls
// depends on how many runs have been won (GameState.ascends).
class Captive is SkeletonMinion {
    construct new(data) {
        super(data)
    }

    // His clips after the minion's (see CAPTIVE_ANIMS in levelgen.py).
    resurrect_anim { 8 }

    start() {
        super.start()
        // Only in the story: the vaults' copies of the sanctum have no captive.
        _ascends = GameState.ascends && GameState.campaign.id == "main"
        _rising = false
        _rise = 0
    }

    getHit(dir, dmg) {
        var hit = super.getHit(dir, dmg)
        if (hit && health <= 0 && !_rising) fallen()
        return hit
    }

    fallen() {
        if (_ascends) {
            _rising = true
            _rise = 0
            if (Online.isHost) rpc("netRise_", [])
            return
        }
        var runs = GameState.runsFinished
        Director.toast(runs == 0 ? "He only wanted out." : "His bones twitch... then settle. For now.")
    }

    // Online, on a client: the host's captive is rising. The client plays the rising here (the
    // light, the body he sheds, the drake climbing out); the host sends the rest, as for any
    // character: his clips, the toasts, shakes and sounds, and the warp.
    #!rpc(replay = true)
    netRise_() {
        _rising = true
        _rise = 0
    }

    puppetUpdate() {
        super.puppetUpdate()
        if (_rising) rise()
    }

    // While he rises, a client's skeleton doesn't burn his body away when the host's word of his
    // death comes in: the rising does, when he sheds it.
    dissolve(amount) {
        if (!puppet || !_rising || _shedding) super.dissolve(amount)
    }

    update_dead() {
        if (!_rising) return super.update_dead()
        rise()
    }

    // The rising, a step at a time. What changes the game (and what the host's echoes bring) is
    // the host's alone.
    rise() {
        var host = !puppet
        move = Vec3.new(0, 0, 0)
        var dt = Time.deltaTime
        var was = _rise
        _rise = _rise + dt
        var t = _rise
        var pos = transform.position

        if (t < 1.4) {
            if (host) {
                animator.looping = false
                animator.current = death_anim
            }
            return
        }

        if (host && was < 1.4) {
            Director.beginAscension()
            Director.toast("...he's getting back up?")
            Sfx.at("spell_cast", pos, 1, 0.5)
            Fx.shake(0.25)
            // The others stop to cheer him on.
            for (e in GameState.enemies) {
                if (e != this && e.health > 0) e.state = EnemyState.cheer
            }
        }

        // Violet light gathers around him.
        var k = Math.min((t - 1.4) / 2, 1)
        for (i in 0...3) {
            var a = Fx.rng.float(0, Num.pi * 2)
            var r = Fx.rng.float(0.4, 2.4) * (1.2 - k * 0.6)
            Fx.glow(pos + Vec3.new(a.cos * r, Fx.rng.float(0, 2.2), a.sin * r), Vec4.new(0.7, 0.4, 1, 0.9), 1)
        }
        if (host) Fx.shake(0.04 + k * 0.08)

        if (t < 3.4) {
            if (host) {
                animator.looping = false
                animator.current = resurrect_anim
            }
            meshRenderer.highlight = Vec4.new(0.75, 0.4, 1, k * 0.6)
            return
        }

        // He sheds his body: the drake climbs out of it and grows its wings.
        if (_body == null) {
            _body = GameObject.load("[assets]/GameObjects/Skeletons/DemigodBody.gameobject")
            _body.transform.position = pos
            _body.transform.rotation = transform.rotation
            _body.play(BoneAvatar.taunt, false)
            _rig = DrakeRig.new(_body)
            _rig.grow = 0
            _rig.spread = 0
            var fwd = transform.rotation * Vec3.new(0, 0, 1)
            _yaw = Math.degrees(fwd.x.atan(fwd.z))
            if (host) {
                Fx.bigDust(pos, 30)
                Fx.death(pos)
                Sfx.at("bones", pos, 1, 0.6)
                Fx.shake(0.3)
            }
        }
        var u = Math.min((t - 3.4) / 2.4, 1)
        var e = 1 - (1 - u) * (1 - u)
        _shedding = true
        dissolve(Math.min((t - 3.4) / 0.5, 1))
        _shedding = false
        if (u > 0.35) _body.play(BoneAvatar.fly, true)
        // Turns to face the camera (down the screen) as it climbs.
        _yaw = _yaw + angleTo(_yaw, 180) * Math.min(dt * 2, 1)
        _body.transform.position = pos + Vec3.up * (e * 2.2)
        _body.transform.rotation = Quat.euler(0, _yaw, 0) * Quat.euler(e * 20, 0, 0)
        _body.transform.scale = Vec3.new(1, 1, 1) * (1 + e * 0.3)
        _rig.grow = e
        _rig.spread = Math.min(u * 2, 1)
        _rig.flap = 0.6 + e * 0.8
        _rig.update(dt)

        if (host && was < 4.6 && t >= 4.6) {
            Director.toast("THE CAPTIVE IS UNCHAINED")
            Sfx.at("spell_cast", pos, 1, 0.35)
            Fx.shake(0.35)
        }
        if (host && was < 6.2 && t >= 6.2) Director.warpTo(GameState.aerie)
    }

    // The signed turn, in degrees, from one heading to another (-180..180).
    angleTo(from, to) { Math.mod(to - from + 180, 360) - 180 }
}

// The Unchained: the captive risen as a small bone drake, the true final boss (on the aerie).
class Demigod is Enemy {
    construct new(data) {
        super(data)
    }

    // Tunables: set them on Demigod.gameobject or in the inspector.
    #!property(type = "float", default = 900, min = 100, max = 5000, tip = "Hit points")
    maxHealth { (property("maxHealth") * GameState.bossScale).round }
    #!property(type = "float", default = 12, min = 0, max = 60, tip = "Damage of each bone-fire bolt")
    boltDamage { property("boltDamage") }
    #!property(type = "float", default = 22, min = 0, max = 80, tip = "Damage when its dive hits")
    diveDamage { property("diveDamage") }
    #!property(type = "float", default = 10, min = 0, max = 60, tip = "Damage of the slam when it lands, near it")
    slamDamage { property("slamDamage") }
    #!property(type = "float", default = 4, min = 1, max = 10, tip = "Seconds of damage it remembers when judging your fury")
    furyWindow { property("furyWindow") }
    #!property(type = "float", default = 0.12, min = 0.02, max = 0.5, tip = "Share of its health dealt within the window that makes it summon in answer")
    furyThreshold { property("furyThreshold") }
    #!property(type = "float", default = 0.06, min = 0.01, max = 0.5, tip = "Each further share of its health in the window adds one more skeleton to the answer")
    furyStep { property("furyStep") }
    #!property(type = "int", default = 8, min = 1, max = 20, tip = "Most summoned skeletons standing at once")
    maxMinions { property("maxMinions") }

    // Read by the HUD (Director.drawBossBar).
    isBoss { true }
    title { "THE UNCHAINED" }
    subtitle { "DEMIGOD OF THE SANCTUM" }
    revealed { _revealed == true }
    enraged { _phase == 3 }
    warded { _ward > 0 }
    phaseMarks { [0.6, 0.3] }

    start() {
        super.start()
        GameState.boss = this
        __rng = Random.new()

        _body = GameObject.load("[assets]/GameObjects/Skeletons/DemigodBody.gameobject")
        _body.transform.scale = Vec3.new(1.3, 1.3, 1.3)
        _rig = DrakeRig.new(_body)

        _act = "intro"
        _t = 0
        _clock = 0
        _alt = 9
        _tilt = 0
        _bank = 0
        _yaw = 180
        _phase = 1
        _pendingPhase = 0
        _orbit = 1
        _orbitTimer = 6
        _next = 2
        _summonCooldown = 12
        _punishCooldown = 0
        _ward = 0
        _fury = []            // [time, damage] of recent hits
        _minions = []         // [skeleton, age]
        _wave = []
        _revealed = false
        _taunted = false
        moveSpeed = 1
    }

    // --- Being hit ---

    getHit(dir, dmg) {
        if (puppet || _act == "intro" || _act == "dying" || state == EnemyState.dead) return false
        if (_ward > 0) {
            Fx.number(transform.position + Vec3.up * 2, "warded", Vec3.new(0.8, 0.55, 1))
            Sfx.at("block", transform.position, 0.6, 1.3)
            Fx.spellBurst(_rig.back)
            return false
        }
        if (!super.getHit(dir, dmg)) return false
        _rig.flash()
        _fury.add([_clock, dmg])
        if (health <= 0) {
            die()
        } else {
            var t = health / maxHealth
            var phase = t <= 0.3 ? 3 : (t <= 0.6 ? 2 : 1)
            if (phase > _phase && phase > _pendingPhase) _pendingPhase = phase
        }
        return true
    }

    // Damage dealt to it within the fury window.
    fury {
        var since = _clock - furyWindow
        while (_fury.count > 0 && _fury[0][0] < since) _fury.removeAt(0)
        var sum = 0
        for (f in _fury) sum = sum + f[1]
        return sum
    }

    die() {
        state = EnemyState.dead
        enter("dying")
        _ward = 0
        _body.replay(BoneAvatar.death, false)
        Sfx.at("spell_hit", transform.position, 1, 0.5)
        Fx.hitStop(0.2)
        Fx.shake(0.4)
    }

    // --- Acts ---

    enter(act) {
        _act = act
        _t = 0
        _done = false
    }

    // --- Online: the host flies it; clients get its pose (the body hovers over the hitbox) ---

    flash() {
        super.flash()
        if (_rig != null) _rig.flash()
    }

    sendPose_(dt) {
        _poseClock = (_poseClock == null ? 0 : _poseClock) - dt
        if (_poseClock > 0) return
        _poseClock = 1 / 15
        var a = _body.animator
        rpc("netPose_", [_act, _alt, _tilt, _bank, _yaw, a.current, a.looping, _rig.spread, _rig.flap, _ward > 0, _revealed, _phase])
    }

    #!rpc(reliability = "unreliable")
    netPose_(act, alt, tilt, bank, yaw, clip, looping, spread, flap, ward, revealed, phase) {
        if (act != _act) {
            _act = act
            _t = 0
        }
        _pose = [alt, tilt, bank, yaw]
        if (_body.animator.current != clip || _body.animator.looping != looping) {
            _body.animator.looping = looping
            _body.animator.current = clip
        }
        _rig.spread = spread
        _rig.flap = flap
        _ward = ward ? 1 : 0
        _revealed = revealed
        if (phase == 3 && _phase != 3) _rig.sheen = Vec4.new(1, 0.25, 0.4, 0.06)
        _phase = phase
    }

    puppetUpdate() {
        super.puppetUpdate()
        var dt = Time.deltaTime
        _t = _t + dt
        if (_pose != null) {
            var k = Math.min(dt * 12, 1)
            _alt = Math.lerp(_alt, _pose[0], k)
            _tilt = Math.lerp(_tilt, _pose[1], k)
            _bank = Math.lerp(_bank, _pose[2], k)
            _yaw = _yaw + angleTo(_yaw, _pose[3]) * k
        }
        if (_act == "dying") _rig.dissolve(Math.clamp((_t - 2) / 1.6, 0, 1))
        _body.transform.position = transform.position + Vec3.up * _alt
        _body.transform.rotation = Quat.euler(0, _yaw, 0) * Quat.euler(0, 0, _bank) * Quat.euler(_tilt, 0, 0)
        _rig.update(dt)
    }

    // Seconds between its attacks; shorter as it weakens.
    pause { __rng.float(1.3, 2.3) * [1, 0.85, 0.65][_phase - 1] }

    update() {
        if (puppet) return super.update()
        var dt = Time.deltaTime
        _clock = _clock + dt
        _t = _t + dt
        _ward = Math.max(0, _ward - dt)
        _summonCooldown = _summonCooldown - dt
        _punishCooldown = _punishCooldown - dt

        var player = GameState.pickTarget(target, transform.position)
        if (player != null && !player.isValid) player = null
        target = player
        var to = Vec3.new(0, 0, 1)
        var dist = 10
        if (player != null) {
            to = player.transform.position - transform.position
            to.y = 0
            dist = to.magnitude
            to = dist > 0.01 ? to / dist : Vec3.new(0, 0, 1)
        }
        var playerDown = player == null || player.state == PlayerState.dead || player.health <= 0

        updateMinions(dt, player)

        // Hit it too hard, too fast, and the dead rise to answer.
        if (!playerDown && _punishCooldown <= 0 && (_act == "hover" || _act == "volley" || _act == "grounded" || _act == "takeoff")) {
            var f = fury
            if (f >= maxHealth * furyThreshold) punish(f)
        }
        if (_pendingPhase > _phase && _act == "hover") {
            _phase = _pendingPhase
            enter("roar")
        }

        move = Vec3.new(0, 0, 0)
        var face = to
        var wantAlt = 1.6 + (_clock * 2.1).sin * 0.25
        var wantTilt = 22
        var wantBank = 0
        _rig.spread = 1
        _rig.flap = 1.1

        if (_act == "intro") {
            // Drops out of the dark and roars.
            wantAlt = _t < 1.8 ? Math.lerp(9, 1.6, Math.min(_t / 1.8, 1)) : wantAlt
            _alt = wantAlt
            _rig.flap = 1.6
            if (_t < 1.8) {
                _body.play(BoneAvatar.arrive, false)
            } else {
                if (!_revealed) {
                    _revealed = true
                    _body.replay(BoneAvatar.taunt, false)
                    Sfx.at("spell_cast", transform.position, 1, 0.4)
                    Sfx.at("bones", transform.position, 1, 0.5)
                    Fx.shake(0.35)
                    Fx.bigDust(transform.position, 30)
                }
            }
            if (_t > 3.4) {
                enter("hover")
                _next = 1.2
            }

        } else if (_act == "hover") {
            _body.play(BoneAvatar.fly, true)
            if (playerDown) {
                // Circles over the fallen hero, gloating.
                if (!_taunted) {
                    _taunted = true
                    _body.replay(BoneAvatar.taunt, false)
                }
            } else {
                _taunted = false
                // Circles the hero at a distance, swapping direction now and then.
                _orbitTimer = _orbitTimer - dt
                if (_orbitTimer <= 0) {
                    _orbit = -_orbit
                    _orbitTimer = __rng.float(4, 8)
                }
                var radius = [8, 7, 6.5][_phase - 1]
                var side = Vec3.new(to.z, 0, -to.x) * _orbit
                var pull = Math.clamp((dist - radius) * 0.6, -1, 1)
                move = side + to * pull
                if (move.sqrMagnitude > 0.0001) move = move.normalized
                moveSpeed = [4.5, 5, 6][_phase - 1]
                wantBank = -_orbit * 14

                _next = _next - dt
                if (_next <= 0) chooseAttack(dist)
            }

        } else if (_act == "volley") {
            // Bone-fire: a fan of bolts at the hero; enraged, two.
            if (_t < 0.05) _body.replay(BoneAvatar.shoot, false)
            wantTilt = 10
            if (_t > 0.15 && _t < 0.6) Fx.spellCharge(_rig.head)
            var salvos = _phase == 3 ? 2 : 1
            if (_shots < salvos && _t >= 0.55 + _shots * 0.55) {
                if (player != null) volley(player, _phase == 1 ? 3 : 5)
                _shots = _shots + 1
            }
            if (_t >= 0.9 + salvos * 0.55) {
                enter("hover")
                _next = pause
            }

        } else if (_act == "aim") {
            // Rears up, picks its spot, and screams.
            wantAlt = 3.2
            wantTilt = -10
            _rig.flap = 1.8
            if (!_done && player != null) {
                _done = true
                _diveTo = player.transform.position.copy
                _diveDir = to
                Sfx.at("spell_cast", transform.position, 0.9, 0.45)
            }
            if (_diveTo != null) {
                // Marks where it will land.
                var a = Fx.rng.float(0, Num.pi * 2)
                Fx.glow(_diveTo + Vec3.new(a.cos * 1.6, 0.1, a.sin * 1.6), Vec4.new(1, 0.35, 0.6, 0.9), 2)
                face = _diveTo - transform.position
                face.y = 0
                face = face.sqrMagnitude > 0.0001 ? face.normalized : to
                _diveDir = face
            }
            if (_t >= [0.95, 0.8, 0.6][_phase - 1] && _diveTo == null) {
                enter("hover")
                _next = pause
            } else if (_t >= [0.95, 0.8, 0.6][_phase - 1]) {
                enter("dive")
                _struck = false
                _last = transform.position.copy
                _stuck = 0
            }

        } else if (_act == "dive") {
            // Stoops along a straight line to the marked spot.
            face = _diveDir
            move = _diveDir
            moveSpeed = 15
            wantAlt = 0.4
            wantTilt = 55
            _rig.spread = 0.5
            _rig.flap = 0.4
            Fx.glow(_rig.back, Vec4.new(0.75, 0.4, 1, 0.8), 2)
            if (!_struck && player != null && dist < 1.8) {
                _struck = true
                if (player.getHit(_diveDir, diveDamage)) {
                    Sfx.at("hit", player.transform.position, 1, 0.7)
                    Fx.sparks(player.transform.position + Vec3.up, _diveDir)
                    Fx.shake(0.25)
                }
            }
            // Lands past the spot, at a wall, or against the hero.
            var moved = (transform.position - _last).magnitude
            _last = transform.position.copy
            _stuck = moved < dt * 4 ? _stuck + dt : 0
            var past = Vec3.dot(_diveTo - transform.position, _diveDir) <= 0
            if (past || _stuck > 0.15 || _t > 1.4) land(player, dist)

        } else if (_act == "grounded") {
            // On the ground and open to the blade until it takes off again.
            wantAlt = 0
            wantTilt = 0
            _rig.spread = 0.35
            _rig.flap = 0.3
            if (_t > 0.5) _body.play(BoneAvatar.stand, true)
            if (_t >= [2.6, 2.2, 1.8][_phase - 1]) {
                enter("takeoff")
                _body.replay(BoneAvatar.takeoff, false)
                Sfx.at("swing", transform.position, 1, 0.6)
                Fx.bigDust(transform.position, 16)
            }

        } else if (_act == "takeoff") {
            _rig.flap = 2
            if (_t >= 0.6) {
                enter("hover")
                _next = pause
            }

        } else if (_act == "summon" || _act == "roar") {
            // Raises its arms and the floor gives up its dead.
            wantTilt = 0
            _rig.flap = 1.6
            if (_t < 0.05) _body.replay(_act == "roar" ? BoneAvatar.taunt : BoneAvatar.summon, false)
            if (_t > 0.1 && _t < 0.8) Fx.spellCharge(_rig.head)
            if (!_done && _t >= 0.8) {
                _done = true
                if (_act == "roar") {
                    Sfx.at("spell_cast", transform.position, 1, 0.4)
                    Fx.shake(0.35)
                    Director.toast(_phase == 3 ? "The Unchained is enraged!" : "The Unchained calls its kin")
                    if (_phase == 3) _rig.sheen = Vec4.new(1, 0.25, 0.4, 0.06)
                }
                raise(_wave, player)
            }
            if (_t >= 1.5) {
                enter("hover")
                _next = pause
            }

        } else if (_act == "dying") {
            dying(dt)
            wantAlt = Math.max(0, 1.6 - _t * 2.5)
            wantTilt = 0
            _rig.spread = Math.max(0, 1 - _t)
            _rig.flap = Math.max(0, 1 - _t)
        }

        controller.moveVector = move * moveSpeed * dt

        // The body flies above the hitbox, leaning into its flight and turning to face its way.
        var want = Math.degrees(face.x.atan(face.z))
        _yaw = _yaw + angleTo(_yaw, want) * Math.min(dt * 8, 1)
        if (_act != "intro") _alt = Math.damp(_alt, wantAlt, _act == "dive" ? 10 : 5, dt)
        _tilt = Math.damp(_tilt, wantTilt, 6, dt)
        _bank = Math.damp(_bank, wantBank, 4, dt)
        _body.transform.position = transform.position + Vec3.up * _alt
        _body.transform.rotation = Quat.euler(0, _yaw, 0) * Quat.euler(0, 0, _bank) * Quat.euler(_tilt, 0, 0)
        _rig.update(dt)
        if (Online.isHost) sendPose_(dt)
    }

    angleTo(from, to) { Math.mod(to - from + 180, 360) - 180 }

    chooseAttack(dist) {
        if (_summonCooldown <= 0 && alive < maxMinions) {
            _summonCooldown = [16, 13, 11][_phase - 1]
            _wave = _phase == 1 ? ["minion", "minion"] : (_phase == 2 ? ["minion", "minion", "minion"] : ["minion", "minion", "mage"])
            enter("summon")
            return
        }
        var diveChance = [0.45, 0.5, 0.6][_phase - 1]
        if (__rng.float() < diveChance) {
            enter("aim")
            _diveTo = null
        } else {
            enter("volley")
            _shots = 0
        }
    }

    // A fan of bone-fire bolts at the hero.
    volley(player, count) {
        var origin = _rig.head
        var aim = player.transform.position + Vec3.up * 1.0 - origin
        var spread = 13
        Sfx.at("spell_cast", origin, 0.9, 0.7)
        for (i in 0...count) {
            var a = (i - (count - 1) / 2) * spread
            var spell = GameObject.load("[assets]/GameObjects/Skeletons/Spell.gameobject")
            spell.transform.position = origin
            spell.transform.scale = spell.transform.scale * 0.8
            spell.target = Player
            spell.owner = this
            spell.direction = (Quat.euler(0, a, 0) * aim).normalized
            spell.speed = 10
            spell.damage = boltDamage
            spell.coreColor = Vec4.new(0.06, 0, 0.03, 1)
            spell.rimColor = Vec4.new(1, 0.35, 0.75, 1)
            Online.shot(spell, "[assets]/GameObjects/Skeletons/Spell.gameobject")
        }
    }

    land(player, dist) {
        enter("grounded")
        _body.replay(BoneAvatar.land, false)
        var pos = transform.position
        Sfx.at("block", pos, 1, 0.6)
        Sfx.at("bones", pos, 0.8, 0.7)
        Fx.bigDust(pos, 34)
        Fx.shake(0.3)
        if (player != null && dist < 3) {
            var away = player.transform.position - pos
            away.y = 0
            player.getHit(away.sqrMagnitude > 0.0001 ? away.normalized : _diveDir, slamDamage)
        }
    }

    // Answers a burst of damage with a wave of the dead: the harder the burst, the bigger the
    // wave. It is warded (takes no damage) while it calls them.
    punish(f) {
        var extra = ((f - maxHealth * furyThreshold) / (maxHealth * furyStep)).floor
        var wave = []
        for (i in 0...(2 + extra)) wave.add("minion")
        if (f >= maxHealth * 0.25) wave.add("warrior")
        if (f >= maxHealth * 0.35) wave.add("mage")
        _wave = wave
        _fury.clear()
        _punishCooldown = 7
        _ward = 1.5
        enter("summon")
        Director.toast(wave.count > 3 ? "Your fury wakes the dead!" : "The Unchained answers your fury")
        Fx.spellBurst(_rig.back)
        Sfx.at("spell_cast", transform.position, 1, 0.55)
    }

    // Summoned skeletons still standing.
    alive {
        var n = 0
        for (m in _minions) {
            if (m[0].isValid && m[0].health > 0) n = n + 1
        }
        return n
    }

    static kinds {
        return { "minion": "SkeletonMinion", "warrior": "SkeletonWarrior", "mage": "SkeletonMage" }
    }

    raise(kinds, player) {
        var room = Math.max(0, maxMinions - alive)
        var base = player != null ? transform.position + (player.transform.position - transform.position) * 0.35 : transform.position
        for (i in 0...Math.min(kinds.count, room)) {
            var file = Demigod.kinds[kinds[i]]
            var a = Fx.rng.float(0, Num.pi * 2)
            var r = Fx.rng.float(1.5, 3.2)
            var pos = Vec3.new(base.x + a.cos * r, transform.position.y, base.z + a.sin * r)
            var obj = GameObject.load("[assets]/GameObjects/Skeletons/%(file).gameobject")
            Online.spawned(obj, "[assets]/GameObjects/Skeletons/%(file).gameobject")
            obj.transform.position = pos
            _minions.add([obj, 0])
            Fx.bigDust(pos, 14)
            Fx.death(pos)
            Sfx.at("bones", pos, 0.8, 0.8)
        }
        if (kinds.count > room) Fx.number(transform.position + Vec3.up * 3, "no room", Vec3.new(0.8, 0.55, 1))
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

    dying(dt) {
        if (!_done) {
            _done = true
            // Its kin crumble with it.
            for (m in _minions) {
                if (m[0].isValid && m[0].health > 0) m[0].getHit(Vec3.new(0, 0, 1), 100000)
            }
            Director.toast("The Unchained falls")
        }
        var pos = transform.position
        if (_t > 0.65 && !_crashed) {
            _crashed = true
            Fx.bigDust(pos, 40)
            Fx.shake(0.4)
            Sfx.at("bones", pos, 1, 0.5)
            Sfx.at("block", pos, 1, 0.5)
        }
        if (_t > 1) {
            var a = Fx.rng.float(0, Num.pi * 2)
            Fx.glow(pos + Vec3.new(a.cos * 0.8, Fx.rng.float(0.2, 2), a.sin * 0.8), Vec4.new(0.7, 0.4, 1, 0.9), 2)
        }
        _rig.dissolve(Math.clamp((_t - 2) / 1.6, 0, 1))
        if (_t >= 4.2 && !_ended) {
            _ended = true
            Fx.death(pos)
            Director.descend()
        }
    }
}
