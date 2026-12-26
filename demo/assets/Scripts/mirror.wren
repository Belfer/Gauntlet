import "core" for Time
import "math" for Math, Vec3, Vec4, Quat, Mat4
import "framework" for GameObject, Transform
import "enemy" for Enemy, EnemyState
import "player" for Player, PlayerState
import "gamestate" for GameState
import "online" for Online
import "network" for Network
import "fx" for Fx, Sfx
import "interactables" for Pickup
import "achievements" for Achievements

// The Mirror Vault (Vesper's Hoard IV): a round room of gold where each hero meets their own
// reflection, with their own weapon and their own moves, and harder to bring down. It hunts its
// own hero first. The way on opens once every reflection is broken.

// Where a reflection rises: the first in the room (by place) is the first player's, and so on.
#!components(Transform)
class MirrorSpawn is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
    }

    transform { _trx }

    // Seconds after the level comes into play before they step out.
    static delay { 1.5 }

    start() {
        GameState.register(name, this)
        _t = 0
        _raised = false
    }

    // Its place among the spawns in the room: by z, then x.
    index {
        var me = transform.position
        var i = 0
        for (s in GameState.find(name)) {
            var p = s.transform.position
            if (s != this && (p.z < me.z - 0.01 || ((p.z - me.z).abs <= 0.01 && p.x < me.x))) i = i + 1
        }
        return i
    }

    update() {
        if (_raised || Online.puppet || Director.state != "play") return
        _t = _t + Time.deltaTime
        if (_t < MirrorSpawn.delay) return
        _raised = true
        var party = GameState.party
        var i = index
        if (i >= party.count || party[i].hero == null) return
        var m = party[i]
        var path = "[assets]/GameObjects/Characters/Reflection%(m.hero.name).gameobject"
        var obj = GameObject.load(path)
        obj.memberSlot = m.slot
        Online.spawned(obj, path, {"memberSlot": m.slot})
        obj.transform.position = transform.position
        Fx.bigDust(transform.position, 20)
        Fx.gold(transform.position + Vec3.up)
        Sfx.at("coins", transform.position, 1, 0.6)
        Sfx.at("spell_cast", transform.position, 0.8, 0.7)
        if (i == 0) {
            Fx.shake(0.2)
            Director.toast(party.count > 1 ? "Your reflections step out of the gold. Break them" : "Your reflection steps out of the gold. Break it")
        }
    }
}

// A hero's reflection: their model and weapon on a fighter of the dead, gilded. Each hero's has
// their animation slots (the order of the hero's .gameobject) and their style of fighting.
class Reflection is Enemy {
    // A base for other game objects: not listed in the editor's Add menu.
    static isAbstract { true }

    construct new(data) {
        super(data)
    }

    // --- What each hero's reflection overrides ---
    idleSlot { 0 }
    runSlot { 2 }
    hitSlot { 8 }
    deathSlot { 9 }
    attackSlots { [6] }
    // [gameobject, node, yaw, scale], as Player.gear.
    gear { [] }
    // "melee" or "ranged".
    style { "melee" }
    reach { 2.4 }
    windup { 0.6 }
    damage { 14 }
    runSpeed { 4.2 }
    // Health per point of its hero's.
    toughness { 2.2 }

    barHeight { 2.3 }

    // The member whose reflection it is.
    member { _member }
    memberSlot=(slot) {
        _member = null
        for (m in GameState.party) {
            if (m.slot == slot) _member = m
        }
        if (_member != null && health != null) health = maxHealth
    }

    maxHealth { _member != null ? (_member.maxHealth * toughness).round : 220 }

    forward { transform.rotation * Vec3.new(0, 0, 1) }

    start() {
        super.start()
        _gear = []
        _offsets = []
        for (g in gear) {
            _gear.add(GameObject.load("[assets]/GameObjects/Characters/%(g[0]).gameobject"))
            var s = g.count > 3 ? g[3] : 1
            _offsets.add(Mat4.trs(Vec3.zero, Quat.euler(0, g.count > 2 ? g[2] : 0, 0), Vec3.new(s, s, s)))
        }
        _yaw = Math.degrees(forward.x.atan(forward.z))
        _cool = 0.8
        _attacks = 0
        _side = 1
        _hurt = false
        _fade = 1
        animator.blendTime = 0.15
        enter("rise")
    }

    enter(act) {
        _act = act
        _t = 0
        _struck = false
    }

    // --- Online, on a client ---

    puppetUpdate() {
        super.puppetUpdate()
        if (_gone) return
        updateLook()
        attach()
    }

    netRemove() {
        if (_gone) return
        _gone = true
        for (g in _gear) g.destroy()
        destroy()
    }

    // This player broke their reflection without taking a hit.
    #!rpc
    netClean_(slot) {
        for (m in GameState.party) {
            if (m.slot == slot && Online.isLocal(m)) Achievements.unlock("ACH_REFLECTION")
        }
    }

    play(slot, speed, loop) {
        animator.speed = speed
        animator.looping = loop
        animator.current = slot
    }
    replay(slot, speed) {
        animator.looping = false
        animator.current = slot == idleSlot ? runSlot : idleSlot
        play(slot, speed, false)
    }

    // --- Being hit ---

    getHit(dir, dmg) {
        if (puppet || _act == "dying" || state == EnemyState.dead) return false
        if (!super.getHit(dir, guarded(dir, dmg))) return false
        if (health <= 0) die()
        return true
    }

    // What gets through of a blow (the barbarian's reflection blocks).
    guarded(dir, dmg) { dmg }

    die() {
        state = EnemyState.dead
        enter("dying")
        replay(deathSlot, 1)
        Fx.shake(0.15)
        Sfx.at("spell_hit", transform.position, 0.8, 1.4)
        Fx.gold(transform.position + Vec3.up)
        Pickup.burst(transform.position + Vec3.up * 1.2, transform.position.y, 6, 1)
        Director.toast(_member != null ? "%(_member)'s reflection shatters" : "A reflection shatters")
        if (_member != null && !_hurt) {
            if (Online.isLocal(_member)) Achievements.unlock("ACH_REFLECTION")
            if (Online.isHost) rpc("netClean_", [_member.slot])
        }
    }

    // --- Frame ---

    update() {
        if (_gone) return
        if (puppet) return super.update()
        var dt = Time.deltaTime
        _t = _t + dt
        _cool = _cool - dt

        // Whether its hero has taken a hit since it rose.
        var mine = _member != null ? _member.obj : null
        if (mine != null && mine.isValid) {
            if (_lastHealth != null && mine.health < _lastHealth) _hurt = true
            _lastHealth = mine.health
        }

        // Its own hero, while they stand; anyone else after.
        var hero = mine != null && mine.isValid && _member.standing ? mine : GameState.nearestHero(transform.position)
        target = hero
        var to = forward
        var dist = 100
        if (hero != null) {
            to = hero.transform.position - transform.position
            to.y = 0
            dist = to.magnitude
            to = dist > 0.01 ? to / dist : forward
        }

        move = Vec3.new(0, 0, 0)
        moveSpeed = 1

        if (_act == "rise") {
            play(idleSlot, 1, true)
            turn(to, 4)
            if (_t > 1.0) enter("hunt")
        } else if (_act == "hunt") {
            if (hero == null) {
                play(idleSlot, 1, true)
            } else {
                turn(to, 8)
                hunt(dist, to)
            }
        } else if (_act == "attack") {
            attack(hero, dist, to)
        } else if (_act == "after") {
            play(idleSlot, 1, true)
            if (_t > 0.35) enter("hunt")
        } else if (_act == "roll") {
            move = _dir
            moveSpeed = 9
            if (_t > 0.45) enter("hunt")
        } else if (_act == "dying") {
            dying()
            if (_gone) return
        }

        super.update()
        updateLook()
        attach()
    }

    // Closes in, or keeps its distance, and attacks when it can.
    hunt(dist, to) {
        if (style == "melee") {
            if (dist > reach - 0.3) {
                move = to
                moveSpeed = runSpeed
                play(runSlot, 1, true)
            } else {
                play(idleSlot, 1, true)
            }
            if (dist < reach + 0.4 && _cool <= 0) startAttack()
        } else {
            if (dist > 9) {
                move = to
                moveSpeed = runSpeed
                play(runSlot, 1, true)
            } else if (dist < 3.5 && _rollCool != null && _rollCool > 0) {
                move = to * -1
                moveSpeed = runSpeed * 0.7
                play(runSlot, 1, true)
            } else if (dist < 3.5) {
                // Too close: rolls away.
                _rollCool = 3
                _dir = to * -1
                enter("roll")
                replay(rollSlot, 1.2)
            } else {
                move = Vec3.new(to.z, 0, -to.x) * _side
                moveSpeed = 2.2
                play(runSlot, 0.7, true)
                if (_cool <= 0) startAttack()
            }
            if (_rollCool != null) _rollCool = _rollCool - Time.deltaTime
        }
    }

    rollSlot { 11 }

    startAttack() {
        _attacks = _attacks + 1
        var slots = attackSlots
        _slot = slots[_attacks % slots.count]
        enter("attack")
        replay(_slot, attackSpeed)
    }

    attackSpeed { 1 }

    // The attack it is making (an attackSlots entry).
    slotNow { _slot }

    // The swing or the shot: a tell (a gold glint where it will land), then the blow.
    attack(hero, dist, to) {
        var w = windupFor(_slot)
        if (_t < w * 0.6) turn(to, 8)
        if (_t < w && (_t * 10).floor % 2 == 0) tell()
        if (_t >= w && !_struck) {
            _struck = true
            strike(hero, to)
        }
        if (_t > w + 0.35) {
            _cool = cooldown
            _side = Fx.rng.float() < 0.5 ? -1 : 1
            enter("after")
        }
    }

    windupFor(slot) { windup }
    cooldown { Fx.rng.float(0.7, 1.2) }

    tell() { Fx.glow(transform.position + forward * reach * 0.7 + Vec3.up * 0.1, Vec4.new(1, 0.8, 0.3, 0.9), 2) }

    // A melee blow: every hero in a cone in front, within reach.
    strike(hero, to) {
        Sfx.at("swing", transform.position, 1, 0.9)
        hitAround(transform.position, reach, 0.3, damage)
    }

    hitAround(at, r, cone, dmg) {
        for (h in GameState.heroObjects) {
            if (h.health > 0) {
                var d = h.transform.position - at
                d.y = 0
                var m = d.magnitude
                if (m <= r && (m < 0.01 || Vec3.dot(d / m, forward) >= cone)) {
                    var dir = m > 0.01 ? d / m : forward
                    if (h.getHit(dir, dmg)) {
                        h.controller.applyImpulse(dir * 8)
                        Fx.sparks(h.transform.position + Vec3.up, dir)
                    }
                }
            }
        }
    }

    // Gilded, and faded in as it rises (and out as it breaks).
    updateLook() {
        var want = _act == "dying" ? Math.clamp((_t - 0.8) / 1.2, 0, 1) : 0
        _fade = Math.damp(_fade, want, _act == "rise" ? 3 : 12, Time.deltaTime)
        meshRenderer.setFloat("Dissolve", _fade)
        for (g in _gear) g.meshRenderer.setFloat("Dissolve", _fade)
        if (!flashing) meshRenderer.highlight = Vec4.new(1, 0.8, 0.3, 0.3 + (Time.time * 3).sin * 0.06)
        for (g in _gear) g.meshRenderer.highlight = Vec4.new(1, 0.8, 0.3, 0.3)
    }

    dying() {
        if (_t > 2.2 && !_gone) {
            _gone = true
            for (g in _gear) g.destroy()
            onRemoved()
            destroy()
        }
    }

    attach() {
        if (_gear == null || _gone) return
        var list = gear
        for (i in 0..._gear.count) {
            _gear[i].transform.matrix = transform.matrix * animator.getBoneMatrix(list[i][1]) * _offsets[i]
        }
    }

    turn(dir, rate) {
        var want = Math.degrees(dir.x.atan(dir.z))
        _yaw = _yaw + (Math.mod(want - _yaw + 180, 360) - 180) * Math.min(1, rate * Time.deltaTime)
        transform.rotation = Quat.euler(0, _yaw, 0)
    }
}

// Axe and shield: quick chops, and it turns blows from the front aside while it recovers.
class ReflectionBarbarian is Reflection {
    construct new(data) {
        super(data)
    }

    hitSlot { 13 }
    deathSlot { 14 }
    attackSlots { [7, 8, 9, 10] }
    gear { [["Axe1H", "1H_Axe", 180], ["ShieldRound", "Barbarian_Round_Shield"]] }
    reach { 2.3 }
    windup { 0.55 }
    damage { 14 }
    attackSpeed { 1.1 }

    // Hits to its front glance off its shield between swings.
    guarded(dir, dmg) {
        var front = Vec3.dot(Vec3.new(dir.x, 0, dir.z), forward) < -0.3
        if (front && Fx.rng.float() < 0.4) {
            Sfx.at("block", transform.position, 0.8, 0.9)
            Fx.sparks(transform.position + Vec3.up * 1.1 + forward * 0.5, forward)
            Fx.number(transform.position + Vec3.up * 2.2, "blocked", Vec3.new(1, 0.85, 0.5))
            return Math.max(1, (dmg * 0.25).round)
        }
        return dmg
    }
}

// The claymore: wide, heavy swings, and every third a whirl all around.
class ReflectionHighlander is Reflection {
    construct new(data) {
        super(data)
    }

    idleSlot { 0 }
    hitSlot { 10 }
    deathSlot { 11 }
    attackSlots { [7, 8, 6] }
    gear { [["Claymore", "2H_Sword", 0, 1.15]] }
    reach { 2.8 }
    windup { 0.7 }
    damage { 20 }
    runSpeed { 3.8 }
    toughness { 2.5 }

    windupFor(slot) { slot == 6 ? 0.9 : windup }

    tell() {
        if (slotNow == 6) {
            for (i in 0...6) {
                var a = i * 60 + Time.time * 200
                Fx.glow(transform.position + Quat.euler(0, a, 0) * Vec3.new(0, 0.1, 3), Vec4.new(1, 0.8, 0.3, 0.9), 1)
            }
        } else {
            super.tell()
        }
    }

    strike(hero, to) {
        if (slotNow == 6) {
            Sfx.at("whoosh", transform.position, 1, 0.8)
            hitAround(transform.position, 3.3, -2, damage)
        } else {
            super.strike(hero, to)
        }
    }
}

// The grave staff: quick, darting swings, the last spinning all round.
class ReflectionNecromancer is Reflection {
    construct new(data) {
        super(data)
    }

    idleSlot { 0 }
    hitSlot { 11 }
    deathSlot { 12 }
    attackSlots { [7, 8, 10] }
    gear { [["Staff", "handslot.r"]] }
    reach { 2.6 }
    windup { 0.5 }
    damage { 13 }
    runSpeed { 4.6 }
    toughness { 2.0 }

    windupFor(slot) { slot == 10 ? 0.7 : windup }

    strike(hero, to) {
        if (slotNow == 10) {
            Sfx.at("whoosh", transform.position, 1, 0.9)
            hitAround(transform.position, 2.9, -2, damage)
        } else {
            super.strike(hero, to)
        }
    }
}

// The crossbow: keeps its distance, rolls away from a blade, and its bolts go through a block.
class ReflectionArcher is Reflection {
    construct new(data) {
        super(data)
    }

    attackSlots { [6] }
    gear { [["Crossbow2H", "2H_Crossbow", 90], ["ArcherCape", "Rogue_Cape"]] }
    style { "ranged" }
    windup { 0.7 }
    damage { 10 }
    toughness { 2.0 }

    tell() { Fx.glow(transform.position + Vec3.up * 1.4 + forward * 0.8, Vec4.new(1, 0.85, 0.4, 1), 1) }

    strike(hero, to) {
        var origin = transform.position + Vec3.up * 1.3 + forward * 0.8
        var aim = forward
        if (hero != null) aim = (hero.transform.position + Vec3.up * 1.0 - origin).normalized
        var bolt = GameObject.load("[assets]/GameObjects/Characters/Bolt.gameobject")
        bolt.transform.position = origin
        bolt.transform.rotation = Quat.euler(0, Math.degrees(aim.x.atan(aim.z)), 0) * Quat.euler(-90, 0, 0)
        bolt.kind = "bolt"
        bolt.target = Player
        bolt.owner = this
        bolt.direction = aim
        bolt.speed = 20
        bolt.lifetime = 1.5
        bolt.damage = damage
        bolt.reflectable = false
        Online.shot(bolt, "[assets]/GameObjects/Characters/Bolt.gameobject")
        Sfx.at("swing", origin, 0.8, 1.5)
    }
}

// The staff: arcane bolts a blade can turn back.
class ReflectionWizard is Reflection {
    construct new(data) {
        super(data)
    }

    attackSlots { [6, 6, 7] }
    gear { [["Staff", "2H_Staff"], ["WizardHat", "Mage_Hat"], ["WizardCape", "Mage_Cape"]] }
    style { "ranged" }
    windup { 0.65 }
    damage { 12 }
    toughness { 2.0 }

    tell() { Fx.glow(transform.position + Vec3.up * 1.5 + forward * 0.8, Vec4.new(1, 0.85, 0.4, 1), 1) }

    strike(hero, to) {
        var origin = transform.position + Vec3.up * 1.4 + forward * 0.9
        var aim = forward
        if (hero != null) aim = (hero.transform.position + Vec3.up * 1.0 - origin).normalized
        var spell = GameObject.load("[assets]/GameObjects/Skeletons/Spell.gameobject")
        spell.transform.position = origin
        spell.transform.scale = spell.transform.scale * 0.45
        spell.kind = "arcane"
        spell.target = Player
        spell.owner = this
        spell.direction = aim
        spell.speed = 14
        spell.lifetime = 2
        spell.damage = damage
        spell.coreColor = Vec4.new(0.1, 0.06, 0, 1)
        spell.rimColor = Vec4.new(1, 0.8, 0.3, 1)
        Online.shot(spell, "[assets]/GameObjects/Skeletons/Spell.gameobject")
        Sfx.at("spell_cast", origin, 0.6, 1.2)
    }
}

import "director" for Director
