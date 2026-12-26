import "random" for Random
import "core" for Time
import "device" for Input, Key
import "math" for Math, Vec3, Vec4, Quat, Mat4
import "physics" for Physics, CollisionFlags, Navigation
import "framework" for GameObject, Transform, Camera, MeshFilter, MeshRenderer, Animator, CharacterController, Attributes
import "graphics" for Particles
import "enemy" for Enemy, EnemyState
import "character" for Character
import "player" for Player, PlayerState
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "online" for Online
import "interactables" for Pickup
import "director" for Director
import "achievements" for Achievements
import "waves" for Waves

class Skeleton is Enemy {
    // A base for other game objects: not listed in the editor's Add menu.
    static isAbstract { true }

    // Scales a held prop (staff, weapon, shield) down to the skeleton's bones. Made once: building
    // it every frame for every skeleton was garbage for the collector.
    static propOffset {
        if (__propOffset == null) __propOffset = Mat4.trs(Vec3.new(0, 0, 0), Quat.euler(0, 0, 0), Vec3.new(0.01, 0.01, 0.01))
        return __propOffset
    }

    construct new(data) {
        super(data)
    }

    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)
    }

    // Gold dropped on death.
    loot { 1 }

    // Online, on a client: the body burns away as on the host, which then removes it.
    netStateChanged(oldState, newState) {
        super.netStateChanged(oldState, newState)
        if (newState == EnemyState.dead) _timer = 4.0
    }

    puppetUpdate() {
        super.puppetUpdate()
        if (state == EnemyState.dead && _timer != null) {
            _timer = _timer - Time.deltaTime
            dissolve(((1.8 - _timer) / 1.6).clamp(0, 1))
        }
    }

    netRemove() { onDeath() }

    // Raised by a bone pile or a necromancer: nothing in its pockets.
    barren { _barren == true }
    barren=(v) { _barren = v }

    // An elite (Waves.raiseElite): a glow in its trait's colour and one trait. hasted: 40%
    // faster; vampiric: every blow it lands heals it; splitting: two minions burst out of it
    // when it falls; warded: blows glance off until three of them have broken the ward. It
    // carries three more coins.
    elite { _elite }
    static eliteTraits { ["hasted", "vampiric", "splitting", "warded"] }
    static eliteColor(trait) {
        if (trait == "hasted") return Vec4.new(1, 0.85, 0.2, 1)
        if (trait == "vampiric") return Vec4.new(1, 0.15, 0.2, 1)
        if (trait == "splitting") return Vec4.new(0.45, 1, 0.35, 1)
        return Vec4.new(0.4, 0.7, 1, 1)
    }
    // Who can be made one: vampiric needs blows of its own to land.
    canBeElite(trait) { trait != "vampiric" || this is SkeletonMelee }

    makeElite(trait) {
        _elite = trait
        if (trait == "hasted") speedScale = 1.4
        if (trait == "warded") _ward = 3
        if (Online.isHost) {
            Online.flush()
            rpc("netElite_", [trait])
        }
    }

    // Online, on a client: the host made it an elite, or its ward took a blow (n left).
    #!rpc(replay = true)
    netElite_(trait) { makeElite(trait) }
    #!rpc(replay = true)
    netWard_(n) { _ward = n }

    // A vampiric elite drinks from a blow it landed.
    drink(dmg) {
        if (_elite != "vampiric" || health <= 0) return
        health = Math.min(maxHealth, health + dmg * 1.5)
        Fx.heal(transform.position + Vec3.up * 0.8)
        Fx.number(transform.position + Vec3.up * 0.4, "+%((dmg * 1.5).round)", Vec3.new(1, 0.35, 0.35))
    }

    getHit(dir, dmg) {
        if (ally) return false
        // The ward takes the blow instead, until it breaks.
        if (_ward != null && _ward > 0 && health > 0 && state != EnemyState.dead) {
            _ward = _ward - 1
            if (Online.isHost) rpc("netWard_", [_ward])
            flash()
            var c = transform.position + Vec3.up * 1.1
            Sfx.at("block", c, 0.8, 1.3)
            Fx.sparks(c, Vec3.new(-dir.x, 0.3, -dir.z))
            Fx.number(transform.position, _ward > 0 ? "warded" : "ward broken", Vec3.new(0.5, 0.75, 1))
            if (_ward == 0) {
                Fx.spellBurst(c)
                Sfx.at("spell_hit", c, 0.8, 1.4)
                Fx.shake(0.06)
            }
            if (target == null) target = GameState.nearestHero(transform.position)
            return true
        }
        if (super.getHit(dir, dmg)) {
            controller.applyImpulse(Vec3.new(dir.x, 0, dir.z) * 10)

            if (health > 0) {
                _timer = 0.5
                state = EnemyState.hit

            } else {
                _timer = 4.0
                state = EnemyState.dead
                // The Bone Charm from the merchant shakes one more coin loose.
                if (keybearer) dropKey()
                // Under a blood moon, twice the coins.
                var coins = barren ? 0 : (loot + (GameState.boneCharm ? 1 : 0) + (_elite != null ? 3 : 0)) * (GameState.bloodMoon ? 2 : 1)
                if (_elite == "splitting") split()
                var at = fellAt != null ? fellAt : transform.position
                Pickup.burst(at + Vec3.up, at.y, coins, 0)
            }

            return true
        }
        return false
    }

    // --- Thralls: the dead a necromancer turns to fight for the heroes ---

    // Poison finishes the common dead (Enemy.poison).
    poisonKills { true }

    // The kinds a necromancer can raise: no treasure, no other raiser, no boss's own.
    static raisable { ["SkeletonMinion", "SkeletonWarrior", "SkeletonRogue", "SkeletonShieldbearer", "SkeletonMage", "SkeletonArcher"] }
    canRaise { Skeleton.raisable.contains(type.name) && !ally && fellAt == null }

    // How strong each kind of thrall rises: [share of full health, damage scale, seconds it
    // lasts, speed scale]. "turned": taken alive by the staff's tap. "reaped": a marked one the
    // necromancer (her staff or her poison) killed. "risen": a marked one someone else killed.
    static thrallTier(name) {
        if (name == "turned") return [1.0, 1.6, 24, 1.15]
        if (name == "reaped") return [0.6, 1.2, 16, 1.0]
        return [0.35, 0.7, 10, 0.85]
    }
    static thrallColor(name) {
        if (name == "turned") return Vec4.new(0.55, 1, 0.3, 1)
        if (name == "reaped") return Vec4.new(0.3, 0.95, 0.7, 1)
        return Vec4.new(0.5, 0.62, 0.55, 1)
    }

    // The necromancer it serves, and how it was raised (a thrallTier name).
    master { _master }
    thrallTier { _thrallTier }
    // Damage scale of its blows and shots (1 for the hostile dead).
    power { ally ? _power : 1 }
    // How much of its time is left, 1 to 0.
    lifeLeft { _life == null || _lifeMax == null ? 0 : (_life / _lifeMax).clamp(0, 1) }

    // Turns it (alive, or a body still on the floor) into a thrall of master's.
    raise(master, tier) {
        var t = Skeleton.thrallTier(tier)
        ally = true
        _master = master
        _thrallTier = tier
        _power = t[1]
        _life = t[2]
        _lifeMax = t[2]
        _foeCheck = 0
        GameState.removeEnemy(this)
        if (!GameState.allies.contains(this)) GameState.addAlly(this)
        health = Math.max(1, (maxHealth * t[0]).round)
        // It withers as its time runs out: its health is the time it has left.
        _drain = health / _lifeMax
        speedScale = (elite == "hasted" ? 1.4 : 1) * t[3]
        fellAt = null
        target = null
        dissolve(0)
        move = Vec3.new(0, 0, 0)
        state = EnemyState.roaming
        var c = Skeleton.thrallColor(tier)
        Fx.death(transform.position)
        Fx.glow(transform.position + Vec3.up * 0.4, c, 24)
        Sfx.at("bones", transform.position, 1, tier == "turned" ? 0.6 : 0.8)
        if (Online.isHost) {
            Online.flush()
            rpc("netRaise_", [tier])
        }
    }

    // Online, on a client: the host raised it.
    #!rpc(replay = true)
    netRaise_(tier) {
        ally = true
        _thrallTier = tier
        GameState.removeEnemy(this)
        if (!GameState.allies.contains(this)) GameState.addAlly(this)
        _timer = 4.0
        dissolve(0)
    }

    // Its time is up (or its master is gone): it falls to dust, with nothing in its pockets.
    crumble() {
        if (state == EnemyState.dead) return
        if (keybearer) dropKey()
        health = 0
        _timer = 1.8
        move = Vec3.new(0, 0, 0)
        state = EnemyState.dead
        Fx.death(transform.position)
        Sfx.at("bones", transform.position, 0.7, 0.7)
    }

    // The nearest of the hostile dead it can go for: close to it, and not far from its master.
    nearestFoe() {
        var pos = transform.position
        var home = _master != null && _master.isValid ? _master.transform.position : pos
        var best = null
        var bestD = 12
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && !e.isTreasure && e.state != EnemyState.dead) {
                var d = (e.transform.position - pos).magnitude
                if (d < bestD && (e.transform.position - home).magnitude < 16) {
                    best = e
                    bestD = d
                }
            }
        }
        return best
    }

    // A thrall's own thinking, before the usual states run: it withers, and picks its foes from
    // the hostile dead (or follows its master when there are none).
    updateThrall(dt) {
        _life = _life - dt
        health = Math.max(0, health - _drain * dt)
        if (_life <= 0 || health <= 0 || transform.position.y < Character.deathPlane || _master == null || !_master.isValid) {
            crumble()
            return
        }
        _foeCheck = _foeCheck - dt
        var lost = target == null || !target.isValid || target.health <= 0 || target.ally
        if (lost || _foeCheck <= 0) {
            _foeCheck = 0.4
            var foe = nearestFoe()
            if (foe == null) {
                target = null
                if (state == EnemyState.seeking || state == EnemyState.attack || state == EnemyState.cheer || state == EnemyState.fleeing || state == EnemyState.idle) state = EnemyState.roaming
            } else if (lost || (foe != target && (foe.transform.position - transform.position).magnitude + 2 < targetDistance)) {
                target = foe
                if (state == EnemyState.idle || state == EnemyState.roaming || state == EnemyState.cheer) state = EnemyState.seeking
            }
        }
    }

    // With no foe about, a thrall keeps near its master.
    followMaster() {
        if (_master == null || !_master.isValid) {
            move = Vec3.new(0, 0, 0)
            return
        }
        var d = _master.transform.position - transform.position
        d.y = 0
        var m = d.magnitude
        move = m > (_followGap == null ? 3 : _followGap) ? steerTo(_master.transform.position) : Vec3.new(0, 0, 0)
        // Stop well inside the ring, so it doesn't stutter at its edge.
        _followGap = move.sqrMagnitude > 0 ? 2 : 3.2
        alignToMove()
    }

    start() {
        super.start()

        __rng = Random.new()
        _timer = __rng.float()

        move = Vec3.new(0, 0, 0)
        moveSpeed = 2.5
        animator.blendTime = 0.18
    }

    alignToMove() {
        if (move.sqrMagnitude > 0) {
            var angle = Math.degrees(move.x.atan(move.z))
            transform.rotation = Quat.euler(0, angle, 0)
        }
    }

    // The way towards goal along the navigation mesh, as a flat unit direction: the path is asked
    // for a couple of times a second (or when the goal moves), and followed corner by corner.
    // Without a mesh (or a way), it heads straight at the goal.
    steerTo(goal) {
        var pos = transform.position
        _pathTimer = (_pathTimer == null ? 0 : _pathTimer) - Time.deltaTime
        if (_path == null || _pathTimer <= 0 || (_pathGoal - goal).magnitude > 1.5) {
            _pathTimer = 0.4 + __rng.float() * 0.2 // spread the skeletons' requests over frames
            _pathGoal = goal
            _path = Navigation.findPath(pos, goal)
            _pathIndex = 1 // the first point is where it stands
        }
        while (_pathIndex < _path.count) {
            var d = _path[_pathIndex] - pos
            d.y = 0
            if (d.magnitude > 0.5) break
            _pathIndex = _pathIndex + 1
        }
        var next = _pathIndex < _path.count ? _path[_pathIndex] : goal
        var dir = next - pos
        dir.y = 0
        return dir.magnitude > 0.05 ? dir.normalized : Vec3.new(0, 0, 0)
    }

    // A reachable spot a few metres away to wander to, or a random heading without a mesh.
    pickRoam() {
        _roamGoal = Navigation.randomPoint(transform.position, 5)
        _path = null
        move = Vec3.new(1 - __rng.float() * 2, 0, 1 - __rng.float() * 2).normalized
    }

    faceTarget() {
        if (target != null) {
            var d = target.transform.position - transform.position
            transform.rotation = Quat.euler(0, Math.degrees(d.x.atan(d.z)), 0)
        }
    }

    update_idle() {
        if (ally) {
            state = EnemyState.roaming
            return
        }
        super.update_idle()

         _timer = _timer - Time.deltaTime
         if (_timer <= 0) {
            _timer = __rng.float()

            state = __rng.int(EnemyState.idle, EnemyState.roaming + 1)
            if (state == EnemyState.roaming) pickRoam()
         }
         // A player who walks up gets noticed even while idling.
         super.update_roaming()
    }

    update_roaming() {
        if (ally) return followMaster()
        super.update_roaming()

        _timer = _timer - Time.deltaTime
        if (_timer <= 0) {
            _timer = __rng.float()

            state = __rng.int(EnemyState.idle, EnemyState.roaming + 1)
            if (state == EnemyState.idle) {
                move = Vec3.new(0, 0, 0)

            } else if (state == EnemyState.roaming) {
                pickRoam()
            }
        }

        if (state == EnemyState.roaming && _roamGoal != null) {
            var left = _roamGoal - transform.position
            left.y = 0
            move = left.magnitude > 0.5 ? steerTo(_roamGoal) : Vec3.new(0, 0, 0)
        }

        alignToMove()
    }

    update_seeking() {
        super.update_seeking()

        if (target != null) move = steerTo(target.transform.position)

        alignToMove()
    }

    update_fleeing() {
        super.update_fleeing()

        if (target != null) {
            move = (transform.position - target.transform.position).normalized
            move.y = 0
        }

        alignToMove()
    }

    update_attack() {
        super.update_attack()
        move = Vec3.new(0, 0, 0)
    }

    update_hit() {
        super.update_hit()
        move = Vec3.new(0, 0, 0)

        _timer = _timer - Time.deltaTime
        if (_timer <= 0) {
            state = EnemyState.seeking
        }
    }

    // Carries the key to the level's gold chest (Waves.placeLockedChest): it glows, with the key
    // turning over its head, and drops it when it falls.
    keybearer { _keyMark != null }
    giveKey() {
        if (_keyMark == null) _keyMark = GameObject.load("[assets]/GameObjects/Props/KeyMark.gameobject")
        if (Online.isHost) {
            Online.flush()
            rpc("netKey_", [true])
        }
    }

    // Online, on a client: the host gave it the key (true) or it dropped it.
    #!rpc(replay = true)
    netKey_(on) {
        if (on) return giveKey()
        if (_keyMark != null) _keyMark.destroy()
        _keyMark = null
    }

    dropKey() {
        if (Online.isHost) rpc("netKey_", [false])
        var pos = fellAt != null ? fellAt : transform.position
        Pickup.spawn("key", pos + Vec3.up * 1.2, Vec3.new(0, 6, 0), pos.y)
        Fx.gold(pos + Vec3.up * 1.5)
        _keyMark.destroy()
        _keyMark = null
    }

    // A splitting elite comes apart into two minions as it falls.
    split() {
        var at = transform.position
        for (i in 0...2) {
            var obj = GameObject.load("[assets]/GameObjects/Skeletons/SkeletonMinion.gameobject")
            Online.spawned(obj, "[assets]/GameObjects/Skeletons/SkeletonMinion.gameobject")
            obj.transform.position = Waves.spotNear(at)
            obj.target = GameState.nearestHero(at)
            obj.barren = true
            Fx.death(obj.transform.position)
        }
        Sfx.at("bones", at, 1, 0.7)
    }

    onDeath() {
        System.print(isBoss ? "Boss %(name) defeated" : "%(name) defeated")
        if (_keyMark != null) _keyMark.destroy()
        onRemoved()
        destroy()
    }

    // Burns the body away (0..1) with the lit shaders' Dissolve property; subclasses add their props.
    dissolve(amount) {
        meshRenderer.setFloat("Dissolve", amount)
    }

    update_dead() {
        super.update_dead()

        move = Vec3.new(0, 0, 0)

        _timer = _timer - Time.deltaTime
        dissolve(((1.8 - _timer) / 1.6).clamp(0, 1))
        if (_timer <= 0) {
            Fx.bigDust(transform.position, 10)
            onDeath()
        }
    }

    update_cheer() {
        super.update_cheer()
        move = Vec3.new(0, 0, 0)
    }

    update() {
        if (ally && !puppet && health > 0 && state != EnemyState.dead) updateThrall(Time.deltaTime)
        super.update()
        if (_keyMark != null && isValid) {
            var t = Time.time
            _keyMark.transform.position = transform.position + Vec3.up * (2.75 + (t * 3).sin * 0.08)
            _keyMark.transform.rotation = Quat.euler(0, t * 120, 0) * Quat.euler(0, 0, 90)
            _keyMark.meshRenderer.highlight = Vec4.new(1, 0.82, 0.35, 0.55 + (t * 4).sin * 0.15)
        }
        if (ally && isValid && health > 0 && !flashing) {
            // A thrall glows in its tier's green, and gives off the odd wisp.
            var t = Time.time
            var c = Skeleton.thrallColor(_thrallTier)
            meshRenderer.highlight = Vec4.new(c.x, c.y, c.z, 0.3 + (t * 4).sin * 0.08)
            if (Fx.rng.float() < Time.deltaTime * 6 * Fx.particleScale) {
                Fx.glow(transform.position + Vec3.new(Fx.rng.float(-0.4, 0.4), Fx.rng.float(0.4, 1.8), Fx.rng.float(-0.4, 0.4)), c, 1)
            }
        } else if (_keyMark != null && isValid) {
            var t = Time.time
            meshRenderer.highlight = Vec4.new(0.6, 0.85, 1, 0.18 + (t * 4).sin * 0.06)
        } else if (_elite != null && isValid && health > 0 && !flashing) {
            var t = Time.time
            var c = Skeleton.eliteColor(_elite)
            var warded = _ward != null && _ward > 0
            var a = (_elite == "warded" && !warded ? 0.1 : 0.26) + (t * 5).sin * 0.08
            meshRenderer.highlight = Vec4.new(c.x, c.y, c.z, a)
            if (Fx.rng.float() < Time.deltaTime * (warded ? 10 : 5) * Fx.particleScale) {
                var p = transform.position + Vec3.new(Fx.rng.float(-0.5, 0.5), Fx.rng.float(0.3, 1.9), Fx.rng.float(-0.5, 0.5))
                Fx.glow(p, c, 1)
            }
        }
    }
}

// Keeps its distance and throws dark energy balls.
class SkeletonMage is Skeleton {
    construct new(data) {
        super(data)
    }

    idle_anim { 0 }
    walking_anim { 1 }
    hit_anim { 2 }
    death_anim { 3 }
    shoot_anim { 4 }
    cheer_anim { 5 }

    #!property(type = "float", default = 100, min = 1, max = 500, tip = "Hit points")
    maxHealth { property("maxHealth") }
    #!property(type = "int", default = 2, min = 0, max = 20, tip = "Coins dropped on death")
    loot { property("loot") }

    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)

        if (newState == EnemyState.attack) {
            _cast = false
            castSound()
        }
    }

    // What it wears and carries (the variants swap them): a hat on its head (or none) and a
    // staff in its right hand.
    hatFile { "[assets]/GameObjects/Skeletons/Hat.gameobject" }
    staffFile { "[assets]/GameObjects/Skeletons/Staff.gameobject" }

    start() {
        super.start()

        seekDistance = 12
        attackDistance = 6

        _hat = hatFile != null ? GameObject.load(hatFile) : null
        _staff = GameObject.load(staffFile)
    }

    // The wind-up, the effect while it builds, and the shot when the cast ends: a ball of dark
    // energy that a hero's blade can knock back.
    castSound() { Sfx.at("spell_cast", transform.position, 0.6) }
    charge() { Fx.spellCharge(staffTip) }
    cast(origin, aim) {
        var spell = GameObject.load("[assets]/GameObjects/Skeletons/Spell.gameobject")
        spell.transform.position = origin
        spell.transform.scale = spell.transform.scale * 0.7
        spell.target = foeClass
        spell.owner = this
        spell.direction = aim.normalized
        spell.speed = 11
        if (ally) {
            spell.damage = (spell.damage * power).round
            spell.rimColor = Skeleton.thrallColor(thrallTier)
        }
        Online.shot(spell, "[assets]/GameObjects/Skeletons/Spell.gameobject")
    }

    update_idle() {
        super.update_idle()

        animator.looping = true
        animator.current = idle_anim
    }

    update_roaming() {
        super.update_roaming()

        animator.looping = true
        animator.current = ally && move.sqrMagnitude == 0 ? idle_anim : walking_anim
        // A thrall keeps up with its master.
        if (ally) moveSpeed = 4
    }

    update_seeking() {
        if (ally) moveSpeed = 3.2
        super.update_seeking()
        // Too close to cast in peace: back off if there's room, otherwise stand and fight.
        if (state == EnemyState.fleeing) {
            _fleeCheck = 0
            if (fleeDirection() == null) state = EnemyState.attack
        }

        animator.looping = true
        animator.current = walking_anim
    }

    update_fleeing() {
        super.update_fleeing()
        if (state != EnemyState.fleeing) return

        // Looks for a way out a few times a second; cornered, it turns and casts.
        _fleeCheck = (_fleeCheck == null ? 0 : _fleeCheck) - Time.deltaTime
        if (_fleeCheck <= 0) {
            _fleeCheck = 0.25
            _fleeDir = fleeDirection()
        }
        if (_fleeDir == null) {
            state = EnemyState.attack
            return
        }
        move = _fleeDir
        alignToMove()

        animator.looping = true
        animator.current = walking_anim
    }

    // Angles (degrees off straight away from the hero) tried when backing off.
    static fleeAngles {
        if (__fleeAngles == null) __fleeAngles = [0, 45, -45, 90, -90]
        return __fleeAngles
    }

    // A clear way to back off from the hero (straight away, or up to 90 degrees to a side, with
    // room to take a few steps), or null when walls, props or lava are in the way.
    fleeDirection() {
        if (target == null) return null
        var away = transform.position - target.transform.position
        away.y = 0
        if (away.sqrMagnitude < 0.0001) return null
        away = away.normalized
        var walls = CollisionFlags.default | CollisionFlags.Static
        var eye = transform.position + Vec3.up
        for (angle in SkeletonMage.fleeAngles) {
            var dir = Quat.euler(0, angle, 0) * away
            if (!Physics.sphereCast(eye, dir, 2.5, 0.4, walls, walls).hasHit) return dir
        }
        return null
    }

    staffTip { _staff.transform.position + Vec3.up * 0.6 }

    update_attack() {
        super.update_attack()
        faceTarget()

        animator.looping = false
        animator.current = shoot_anim

        charge()

        if (animator.hasEnded) {
            var origin = transform.position + Vec3.up * 1.2 + transform.rotation * Vec3.new(0, 0, 0.6)
            var aim = target != null ? target.transform.position + Vec3.up * 1.0 - origin : transform.rotation * Vec3.new(0, 0, 1)
            cast(origin, aim)
            state = EnemyState.seeking
        }
    }

    update_hit() {
        super.update_hit()

        animator.looping = false
        animator.current = hit_anim
    }

    onDeath() {
        super.onDeath()

        if (_hat != null) _hat.destroy()
        _staff.destroy()
    }

    dissolve(amount) {
        super.dissolve(amount)
        if (_hat != null) _hat.meshRenderer.setFloat("Dissolve", amount)
        _staff.meshRenderer.setFloat("Dissolve", amount)
    }

    update_dead() {
        super.update_dead()

        animator.looping = false
        animator.current = death_anim
    }

    update_cheer() {
        super.update_cheer()

        animator.looping = true
        animator.current = cheer_anim
    }

    update() {
        super.update()

        var matrix = transform.matrix
        if (_hat != null) _hat.transform.matrix = matrix * animator.getBoneMatrix("head")
        _staff.transform.matrix = matrix * animator.getBoneMatrix("handslot.r") * Skeleton.propOffset
    }
}

// Runs in and swings. Shared by the quick minion and the armoured warrior.
class SkeletonMelee is Skeleton {
    // A base for other game objects: not listed in the editor's Add menu.
    static isAbstract { true }

    construct new(data) {
        super(data)
    }

    idle_anim { 0 }
    walking_anim { 1 }
    hit_anim { 2 }
    death_anim { 3 }
    attack_anim { 4 }
    cheer_anim { 5 }
    running_anim { 6 }
    attack2_anim { 7 }

    // Tunables: set them on the .gameobject asset or per object in the inspector.
    #!property(type = "float", default = 100, min = 1, max = 500, tip = "Hit points")
    maxHealth { property("maxHealth") }
    #!property(type = "float", default = 12, min = 0, max = 60, tip = "Damage per hit")
    damage { property("damage") }
    #!property(type = "float", default = 3.6, min = 0.5, max = 10, tip = "Chase speed (m/s)")
    runSpeed { property("runSpeed") }
    #!property(type = "float", default = 0.45, min = 0.1, max = 2, tip = "Seconds from the start of a swing to the hit")
    windup { property("windup") }
    #!property(type = "int", default = 1, min = 0, max = 20, tip = "Coins dropped on death")
    loot { property("loot") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/Blade.gameobject")
    weaponFile { property("weaponFile") }
    #!property(type = "asset", ext = "gameobject", default = "")
    shieldFile { property("shieldFile") }

    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)

        if (newState == EnemyState.attack) {
            _swing = 0
            _struck = false
            _combo = (_combo + 1) % 2
        }
    }

    start() {
        super.start()

        seekDistance = 14
        attackDistance = 1.6
        moveSpeed = runSpeed
        _combo = 0
        _cooldown = 0

        _weapon = GameObject.load(weaponFile)
        _shield = shieldFile != null && shieldFile != "" ? GameObject.load(shieldFile) : null
    }

    update_idle() {
        super.update_idle()
        animator.looping = true
        animator.current = idle_anim
    }

    update_roaming() {
        super.update_roaming()
        animator.looping = true
        if (ally) {
            // A thrall runs to keep up with its master.
            moveSpeed = runSpeed
            animator.current = move.sqrMagnitude > 0 ? running_anim : idle_anim
            return
        }
        moveSpeed = 1.2
        animator.current = walking_anim
    }

    update_seeking() {
        moveSpeed = runSpeed
        _cooldown = _cooldown - Time.deltaTime

        if (targetDown) {
            state = ally ? EnemyState.roaming : EnemyState.cheer
            return
        }
        if (targetDistance > seekDistance) {
            target = null
            state = EnemyState.roaming
            return
        }
        if (targetDistance < attackDistance && _cooldown <= 0) {
            state = EnemyState.attack
            return
        }

        if (target != null) {
            // Around walls and lava along the navigation mesh; close in, it squares up to the hero.
            move = targetDistance < attackDistance * 0.8 ? Vec3.new(0, 0, 0) : steerTo(target.transform.position)
            if (targetDistance < 3) {
                faceTarget()
            } else {
                alignToMove()
            }
        }

        animator.looping = true
        animator.current = move.sqrMagnitude > 0 ? running_anim : idle_anim
    }

    update_fleeing() {
        state = EnemyState.seeking
    }

    update_attack() {
        move = Vec3.new(0, 0, 0)
        _swing = _swing + Time.deltaTime

        animator.looping = false
        animator.current = _combo == 0 ? attack_anim : attack2_anim

        if (_swing < windup * 0.7) faceTarget()

        if (!_struck && _swing >= windup) {
            _struck = true
            Sfx.at("whoosh", transform.position, 0.6, 0.8)
            var fwd = transform.rotation * Vec3.new(0, 0, 1)
            if (target != null && targetDistance < attackDistance + 0.6) {
                var to = (target.transform.position - transform.position).normalized
                if (Vec3.dot(to, fwd) > 0.3) {
                    var dmg = (damage * power).round
                    if (target.getHit(fwd, dmg)) {
                        Sfx.at("hit", target.transform.position)
                        Fx.sparks(target.transform.position + Vec3.up * 1.1, fwd)
                        if (ally) Fx.number(target.transform.position, "%(dmg)", Vec3.new(0.6, 1, 0.45))
                        drink(dmg)
                    }
                }
            }
        }

        if (animator.hasEnded) {
            _cooldown = 0.6
            state = EnemyState.seeking
        }
    }

    update_hit() {
        super.update_hit()
        animator.looping = false
        animator.current = hit_anim
    }

    onDeath() {
        super.onDeath()
        _weapon.destroy()
        if (_shield != null) _shield.destroy()
    }

    dissolve(amount) {
        super.dissolve(amount)
        _weapon.meshRenderer.setFloat("Dissolve", amount)
        if (_shield != null) _shield.meshRenderer.setFloat("Dissolve", amount)
    }

    update_dead() {
        super.update_dead()
        animator.looping = false
        animator.current = death_anim
    }

    update_cheer() {
        super.update_cheer()
        animator.looping = true
        animator.current = cheer_anim
    }

    update() {
        super.update()

        var matrix = transform.matrix
        var offset = Skeleton.propOffset
        _weapon.transform.matrix = matrix * animator.getBoneMatrix("handslot.r") * offset
        if (_shield != null) _shield.transform.matrix = matrix * animator.getBoneMatrix("handslot.l") * offset
    }
}

class SkeletonMinion is SkeletonMelee {
    construct new(data) {
        super(data)
    }

    // Tunables: set them on the .gameobject asset or per object in the inspector.
    #!property(type = "float", default = 60, min = 1, max = 500, tip = "Hit points")
    maxHealth { property("maxHealth") }
    #!property(type = "float", default = 8, min = 0, max = 60, tip = "Damage per hit")
    damage { property("damage") }
    #!property(type = "float", default = 4.2, min = 0.5, max = 10, tip = "Chase speed (m/s)")
    runSpeed { property("runSpeed") }
    #!property(type = "float", default = 0.35, min = 0.1, max = 2, tip = "Seconds from the start of a swing to the hit")
    windup { property("windup") }
    #!property(type = "int", default = 1, min = 0, max = 20, tip = "Coins dropped on death")
    loot { property("loot") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/Blade.gameobject")
    weaponFile { property("weaponFile") }
    #!property(type = "asset", ext = "gameobject", default = "")
    shieldFile { property("shieldFile") }
}

class SkeletonWarrior is SkeletonMelee {
    construct new(data) {
        super(data)
    }

    // Tunables: set them on the .gameobject asset or per object in the inspector.
    #!property(type = "float", default = 175, min = 1, max = 500, tip = "Hit points")
    maxHealth { (property("maxHealth") * GameState.bossScale).round }
    #!property(type = "float", default = 18, min = 0, max = 60, tip = "Damage per hit")
    damage { property("damage") }
    #!property(type = "float", default = 3, min = 0.5, max = 10, tip = "Chase speed (m/s)")
    runSpeed { property("runSpeed") }
    #!property(type = "float", default = 0.5, min = 0.1, max = 2, tip = "Seconds from the start of a swing to the hit")
    windup { property("windup") }
    #!property(type = "int", default = 4, min = 0, max = 20, tip = "Coins dropped on death")
    loot { property("loot") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/Axe.gameobject")
    weaponFile { property("weaponFile") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/Shield.gameobject")
    shieldFile { property("shieldFile") }

    isBoss { true }
    barHeight { 2.9 }
}

// Quick and fragile: darts in with two blades, stabs, and falls back into the dark.
class SkeletonRogue is SkeletonMelee {
    construct new(data) {
        super(data)
    }

    // Tunables: set them on the .gameobject asset or per object in the inspector.
    #!property(type = "float", default = 55, min = 1, max = 500, tip = "Hit points")
    maxHealth { property("maxHealth") }
    #!property(type = "float", default = 9, min = 0, max = 60, tip = "Damage per hit")
    damage { property("damage") }
    #!property(type = "float", default = 5.4, min = 0.5, max = 10, tip = "Chase speed (m/s)")
    runSpeed { property("runSpeed") }
    #!property(type = "float", default = 0.28, min = 0.1, max = 2, tip = "Seconds from the start of a swing to the hit")
    windup { property("windup") }
    #!property(type = "int", default = 2, min = 0, max = 20, tip = "Coins dropped on death")
    loot { property("loot") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/Blade.gameobject")
    weaponFile { property("weaponFile") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/Blade.gameobject")
    shieldFile { property("shieldFile") }
    #!property(type = "float", default = 0.9, min = 0, max = 3, tip = "Seconds it backs off after each strike")
    retreat { property("retreat") }

    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)
        if (oldState == EnemyState.attack && newState == EnemyState.seeking) _back = retreat
    }

    start() {
        super.start()
        seekDistance = 16
        _back = 0
    }

    update_seeking() {
        // Backs off after a strike, still facing the hero, then comes again.
        if (_back > 0 && target != null) {
            _back = _back - Time.deltaTime
            move = transform.position - target.transform.position
            move.y = 0
            move = move.sqrMagnitude > 0.0001 ? move.normalized : Vec3.new(0, 0, 0)
            moveSpeed = runSpeed * 0.75
            faceTarget()
            animator.looping = true
            animator.current = walking_anim
            return
        }
        super.update_seeking()
    }
}

// A rare treasure skeleton, clutching a coin stack in each hand. It never fights: once a hero is
// seen it runs, along the navigation mesh, always to the spot farthest from the heroes, and after
// a few seconds it slips away for good. Caught in time, it bursts into a pile of coins.
class SkeletonGilded is SkeletonMelee {
    construct new(data) {
        super(data)
    }

    // Tunables: set them on the .gameobject asset or per object in the inspector.
    #!property(type = "float", default = 45, min = 1, max = 500, tip = "Hit points")
    maxHealth { property("maxHealth") }
    #!property(type = "float", default = 0, min = 0, max = 60, tip = "Damage per hit (it never swings)")
    damage { property("damage") }
    #!property(type = "float", default = 4.8, min = 0.5, max = 10, tip = "Running speed (m/s)")
    runSpeed { property("runSpeed") }
    #!property(type = "float", default = 0.3, min = 0.1, max = 2, tip = "Unused: it never swings")
    windup { property("windup") }
    #!property(type = "int", default = 10, min = 0, max = 60, tip = "Coins it bursts into when caught (5 gold each)")
    loot { property("loot") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Dressing/CoinsSmall.gameobject")
    weaponFile { property("weaponFile") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Dressing/CoinsSmall.gameobject")
    shieldFile { property("shieldFile") }
    #!property(type = "float", default = 12, min = 3, max = 60, tip = "Seconds from being seen until it slips away")
    escape { property("escape") }

    // Treasure, not a foe: the level's "left" count, cleared exits and ambushes don't wait on it.
    isTreasure { true }

    // Seconds left before it slips away (null until a hero sees it).
    clock { _clock }

    start() {
        super.start()
        seekDistance = 9
        _clock = null
        _goalT = 0
        _sparkle = 0
        _hitT = 0
    }

    getHit(dir, dmg) {
        if (!super.getHit(dir, dmg)) return false
        _hitT = 0.15
        return true
    }

    onKilled() {
        super.onKilled()
        Fx.gold(transform.position + Vec3.up)
        Sfx.at("coins", transform.position, 1, 0.9)
        Director.toast("Caught! The gilded one bursts into coins")
        Achievements.unlock("ACH_GILDED_CATCH")
    }

    // The farthest reachable spot from the heroes of a few tried around it.
    pickRefuge() {
        var pos = transform.position
        var best = null
        var bestScore = -1
        for (i in 0...4) {
            var p = Navigation.randomPoint(pos, 7)
            var h = GameState.nearestHero(p)
            var score = h == null ? 0 : (h.transform.position - p).magnitude
            if (score > bestScore) {
                best = p
                bestScore = score
            }
        }
        _refuge = best
    }

    update_seeking() {
        // Seen: the clock starts, and it runs.
        if (_clock == null) {
            _clock = escape
            Sfx.at("coins", transform.position, 0.8, 1.2)
            Director.toast("A gilded skeleton! Catch it before it slips away")
        }
        if (target == null || !target.isValid) target = GameState.nearestHero(transform.position)
        _goalT = _goalT - Time.deltaTime
        if (_refuge == null || _goalT <= 0 || (_refuge - transform.position).magnitude < 1) {
            _goalT = 0.8
            pickRefuge()
        }
        moveSpeed = runSpeed
        move = _refuge != null ? steerTo(_refuge) : Vec3.new(0, 0, 0)
        alignToMove()
        animator.looping = true
        animator.current = move.sqrMagnitude > 0 ? running_anim : idle_anim
    }

    // It never swings, it runs.
    update_attack() { state = EnemyState.seeking }
    update_cheer() { state = EnemyState.seeking }

    // Out of time: a puff of gold and it's gone, coins and all.
    vanish() {
        var pos = transform.position
        Fx.gold(pos + Vec3.up)
        Fx.bigDust(pos, 12)
        Sfx.at("coins", pos, 0.7, 0.7)
        Director.toast("The gilded skeleton slipped away")
        onDeath()
    }

    update() {
        super.update()
        if (!isValid || puppet) return
        var dt = Time.deltaTime
        var alive = health > 0 && state != EnemyState.dead
        if (alive && _clock != null) {
            _clock = _clock - dt
            if (_clock <= 0) return vanish()
        }
        if (!alive) return
        // Gilt glow (white for a moment when struck), and a trail of glints, faster as time runs out.
        _hitT = _hitT - dt
        var pulse = 0.3 + (Time.time * 6).sin * 0.08
        meshRenderer.highlight = _hitT > 0 ? Vec4.new(1, 0.95, 0.9, 0.7) : Vec4.new(1, 0.75, 0.2, pulse)
        _sparkle = _sparkle - dt
        if (_sparkle <= 0) {
            _sparkle = _clock != null && _clock < 4 ? 0.08 : 0.2
            Fx.glow(transform.position + Vec3.new(Fx.rng.float(-0.3, 0.3), Fx.rng.float(0.4, 1.6), Fx.rng.float(-0.3, 0.3)), Vec4.new(1, 0.8, 0.3, 1), 1)
        }
    }
}

// A warrior behind a great spiked shield: blows from in front glance off it, so it has to be
// flanked (it turns slowly), struck from behind, or caught while it swings. Falls, fire and
// spikes still hurt it. Waves.variants swaps a warrior for one now and then.
class SkeletonShieldbearer is SkeletonWarrior {
    construct new(data) {
        super(data)
    }

    #!property(type = "float", default = 150, min = 1, max = 500, tip = "Hit points")
    maxHealth { (property("maxHealth") * GameState.bossScale).round }
    #!property(type = "float", default = 16, min = 0, max = 60, tip = "Damage per hit")
    damage { property("damage") }
    #!property(type = "float", default = 2.6, min = 0.5, max = 10, tip = "Chase speed (m/s)")
    runSpeed { property("runSpeed") }
    #!property(type = "float", default = 0.6, min = 0.1, max = 2, tip = "Seconds from the start of a swing to the hit")
    windup { property("windup") }
    #!property(type = "int", default = 5, min = 0, max = 20, tip = "Coins dropped on death")
    loot { property("loot") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/Blade.gameobject")
    weaponFile { property("weaponFile") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/ShieldSpiked.gameobject")
    shieldFile { property("shieldFile") }
    #!property(type = "float", default = 140, min = 30, max = 720, tip = "How fast it turns (degrees a second)")
    turnRate { property("turnRate") }

    start() {
        super.start()
        var f = transform.rotation * Vec3.new(0, 0, 1)
        _yaw = Math.degrees(f.x.atan(f.z))
    }

    // Turns towards a heading at its own slow pace.
    turnTo(dir) {
        if (dir.x.abs + dir.z.abs < 0.0001) return
        var want = Math.degrees(dir.x.atan(dir.z))
        var d = (want - _yaw + 540) % 360 - 180
        var step = turnRate * Time.deltaTime
        _yaw = ((_yaw + d.clamp(-step, step)) % 360 + 360) % 360
        transform.rotation = Quat.euler(0, _yaw, 0)
    }

    faceTarget() {
        if (target != null) turnTo(target.transform.position - transform.position)
    }

    alignToMove() { turnTo(move) }

    getHit(dir, dmg) {
        if (ally) return false
        var flat = Vec3.new(dir.x, 0, dir.z)
        if (health > 0 && state != EnemyState.attack && state != EnemyState.dead && flat.sqrMagnitude > 0.0001) {
            var fwd = transform.rotation * Vec3.new(0, 0, 1)
            // The blow travels against the way it faces: it came from in front.
            if (Vec3.dot(flat.normalized, fwd) < -0.3) {
                var c = transform.position + Vec3.up * 1.1 + fwd * 0.5
                Sfx.at("block", c, 0.9, 0.8)
                Fx.sparks(c, fwd)
                Fx.number(transform.position, "blocked", Vec3.new(0.75, 0.8, 0.9))
                if (target == null) target = GameState.nearestHero(transform.position)
                return false
            }
        }
        return super.getHit(dir, dmg)
    }

    update() {
        super.update()
        if (isValid && health > 0 && elite == null && !keybearer && !flashing && !ally) {
            meshRenderer.highlight = Vec4.new(0.55, 0.65, 0.85, 0.12)
        }
    }
}

// A mage with nothing to throw: it hangs back and raises the dead instead, a minion every few
// seconds (two of its own at most), out of the floor in front of it. Kill it first. Its minions
// carry no coins. Waves.variants swaps a mage for one now and then.
class SkeletonNecromancer is SkeletonMage {
    construct new(data) {
        super(data)
    }

    #!property(type = "float", default = 85, min = 1, max = 500, tip = "Hit points")
    maxHealth { property("maxHealth") }
    #!property(type = "int", default = 3, min = 0, max = 20, tip = "Coins dropped on death")
    loot { property("loot") }
    #!property(type = "float", default = 9, min = 2, max = 60, tip = "Seconds between raisings")
    period { property("period") }
    #!property(type = "int", default = 2, min = 1, max = 6, tip = "Most of its minions up at once")
    most { property("most") }

    hatFile { null }
    staffFile { "[assets]/GameObjects/Skeletons/Staff.gameobject" }

    start() {
        super.start()
        _cool = 2
        _raised = []
    }

    ready { _cool <= 0 && _raised.count < most }

    castSound() {
        if (ready) Sfx.at("spell_cast", transform.position, 0.6, 0.7)
    }

    charge() {
        if (Fx.rng.float() < Time.deltaTime * 30 * Fx.particleScale) {
            Fx.glow(staffTip + Vec3.new(Fx.rng.float(-0.2, 0.2), Fx.rng.float(-0.2, 0.2), Fx.rng.float(-0.2, 0.2)), Vec4.new(0.5, 1, 0.45, 1), 1)
        }
    }

    // Out of the floor between it and the hero.
    cast(origin, aim) {
        _cool = period
        var flat = Vec3.new(aim.x, 0, aim.z)
        var at = transform.position + (flat.sqrMagnitude > 0.0001 ? flat.normalized * 2 : Vec3.new(0, 0, 0))
        var pos = Waves.spotNear(at)
        var obj = GameObject.load("[assets]/GameObjects/Skeletons/SkeletonMinion.gameobject")
        Online.spawned(obj, "[assets]/GameObjects/Skeletons/SkeletonMinion.gameobject")
        obj.transform.position = pos
        obj.target = target
        obj.barren = true
        _raised.add(obj)
        Fx.death(pos)
        Fx.glow(pos + Vec3.up * 0.3, Vec4.new(0.5, 1, 0.45, 1), 16)
        Sfx.at("bones", pos, 1, 0.75)
    }

    update_seeking() {
        // Nothing to raise yet: keeps its distance, watching.
        if (!ready && target != null && target.state != PlayerState.dead && targetDistance < seekDistance) {
            if (targetDistance < attackDistance - 0.5) {
                state = EnemyState.fleeing
                return
            }
            if (targetDistance < attackDistance + 2.5) {
                move = Vec3.new(0, 0, 0)
                faceTarget()
                animator.looping = true
                animator.current = idle_anim
                return
            }
        }
        super.update_seeking()
    }

    update_attack() {
        if (!ready) {
            state = EnemyState.seeking
            return
        }
        super.update_attack()
    }

    update() {
        super.update()
        _cool = _cool - Time.deltaTime
        _raised = _raised.where {|m| m.isValid && m.health > 0 }.toList
        if (isValid && health > 0 && elite == null && !keybearer && !flashing) {
            meshRenderer.highlight = Vec4.new(0.4, 0.9, 0.35, 0.05 + (Time.time * 2).sin * 0.02)
        }
    }
}

// A crossbow in place of a staff: it keeps farther off than a mage and looses a slow, heavy bolt
// that no blade can turn back (Projectile.reflectable): a raised shield, a guard, a field, a
// dodge or a wall stops it. Waves.variants swaps a mage for one now and then.
class SkeletonArcher is SkeletonMage {
    construct new(data) {
        super(data)
    }

    #!property(type = "float", default = 80, min = 1, max = 500, tip = "Hit points")
    maxHealth { property("maxHealth") }
    #!property(type = "int", default = 3, min = 0, max = 20, tip = "Coins dropped on death")
    loot { property("loot") }
    #!property(type = "float", default = 16, min = 0, max = 60, tip = "Damage per bolt")
    damage { property("damage") }

    hatFile { null }
    staffFile { "[assets]/GameObjects/Skeletons/Crossbow.gameobject" }
    staffTip { transform.position + Vec3.up * 1.2 + transform.rotation * Vec3.new(0, 0, 0.6) }

    start() {
        super.start()
        seekDistance = 15
        attackDistance = 8
    }

    castSound() { Sfx.at("lever", transform.position, 0.4, 1.5) }

    // A glint as it takes aim, so a hero can see the shot coming.
    charge() {
        if (Fx.rng.float() < Time.deltaTime * 12) Fx.glow(staffTip, Vec4.new(1, 0.9, 0.6, 1), 1)
    }

    cast(origin, aim) {
        var bolt = GameObject.load("[assets]/GameObjects/Characters/Bolt.gameobject")
        var dir = aim.normalized
        bolt.transform.position = origin
        // The bolt model points up its own Y axis: tip it forward, then turn it to the shot.
        bolt.transform.rotation = Quat.euler(0, Math.degrees(dir.x.atan(dir.z)), 0) * Quat.euler(-90, 0, 0)
        bolt.kind = "bolt"
        bolt.target = foeClass
        bolt.owner = this
        bolt.direction = dir
        bolt.speed = 15
        bolt.lifetime = 1.6
        bolt.damage = (damage * power).round
        bolt.knockback = 8
        bolt.reflectable = false
        Online.shot(bolt, "[assets]/GameObjects/Characters/Bolt.gameobject")
        Sfx.at("crossbow", origin, 0.8, 0.8)
    }

    update() {
        super.update()
        if (isValid && health > 0 && elite == null && !keybearer && !flashing && !ally) {
            meshRenderer.highlight = Vec4.new(0.9, 0.7, 0.4, 0.1)
        }
    }
}

// A rogue with a smoke bomb in its off hand. Closing on a hero, it throws one at its feet and
// comes out of the cloud blades first; it carries two. In the smoke a skeleton is hidden: no
// health bar, no aim assist on it, and a hero's sight dims when aimed in (SmokeCloud).
// Waves.variants swaps a rogue for one now and then, one a level at most.
class SkeletonBomber is SkeletonRogue {
    construct new(data) {
        super(data)
    }

    #!property(type = "float", default = 60, min = 1, max = 500, tip = "Hit points")
    maxHealth { property("maxHealth") }
    #!property(type = "float", default = 9, min = 0, max = 60, tip = "Damage per hit")
    damage { property("damage") }
    #!property(type = "float", default = 5.2, min = 0.5, max = 10, tip = "Chase speed (m/s)")
    runSpeed { property("runSpeed") }
    #!property(type = "float", default = 0.28, min = 0.1, max = 2, tip = "Seconds from the start of a swing to the hit")
    windup { property("windup") }
    #!property(type = "int", default = 3, min = 0, max = 20, tip = "Coins dropped on death")
    loot { property("loot") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/Blade.gameobject")
    weaponFile { property("weaponFile") }
    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/SmokeBomb.gameobject")
    shieldFile { property("shieldFile") }
    #!property(type = "float", default = 0.9, min = 0, max = 3, tip = "Seconds it backs off after each strike")
    retreat { property("retreat") }
    #!property(type = "int", default = 2, min = 0, max = 6, tip = "Smoke bombs it carries")
    bombs { property("bombs") }
    #!property(type = "float", default = 9, min = 2, max = 60, tip = "Seconds between bombs")
    bombCooldown { property("bombCooldown") }

    start() {
        super.start()
        _bombs = bombs
        _bombCool = 0
    }

    bombsLeft { _bombs }

    update_seeking() {
        _bombCool = _bombCool - Time.deltaTime
        if (_bombs > 0 && _bombCool <= 0 && target != null && !target.isDown && targetDistance > 3 && targetDistance < 9) {
            throwBomb()
        }
        super.update_seeking()
    }

    // Lobbed to burst just short of the hero, so it comes at them out of the smoke.
    throwBomb() {
        _bombs = _bombs - 1
        _bombCool = bombCooldown
        var pos = transform.position
        var to = target.transform.position - pos
        to.y = 0
        var at = pos + (to.sqrMagnitude > 0.0001 ? to.normalized * (to.magnitude - 1.2) : Vec3.new(0, 0, 0))
        Fx.emit(pos + Vec3.up * 1.2, to.normalized * 3 + Vec3.up * 2, 0.3, 8, Vec4.new(0.4, 0.4, 0.44, 0.8), Vec4.new(0.3, 0.3, 0.34, 0), 0.5, 0.6, 3, false)
        var cloud = GameObject.load("[assets]/GameObjects/Skeletons/SmokeCloud.gameobject")
        cloud.transform.position = at
        // Clients have a cloud of their own, which thins away by itself as the host's does.
        Online.spawned(cloud, "[assets]/GameObjects/Skeletons/SmokeCloud.gameobject")
        cloud.syncTransform = false
        Sfx.at("whoosh", at, 1, 0.55)
        Sfx.at("spell_hit", at, 0.5, 0.5)
    }
}

// A bomber rogue's smoke: a grey cloud a few metres across that hides whatever is in it (no
// health bar, no aim assist, a dim sight: GameState.hidden) and thins away after a few seconds.
#!components(Transform)
class SmokeCloud is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
    }

    transform { _trx }

    #!property(type = "float", default = 6, min = 1, max = 30, tip = "Seconds before it has thinned away")
    life { property("life") }
    #!property(type = "float", default = 3, min = 0.5, max = 8, tip = "How far it spreads from its middle (m)")
    radius { property("radius") }

    start() {
        GameState.addCloud(this)
        _age = 0
        _puff = 0
        var p = transform.position
        if (!Online.puppet) Fx.bigDust(p, 30)
        Fx.emit(p + Vec3.up * 0.8, Vec3.up * 0.6, 3.2, 48, Vec4.new(0.34, 0.34, 0.38, 0.95), Vec4.new(0.26, 0.26, 0.3, 0), 2.4, 2.2, -0.05, false)
    }

    // Whether a point is inside, while it still hides anything.
    covers(p) {
        if (_age == null || _age > life - 0.8) return false
        var d = p - transform.position
        d.y = 0
        return d.magnitude < radius
    }

    update() {
        var dt = Time.deltaTime
        _age = _age + dt
        if (_age >= life) {
            GameState.removeCloud(this)
            destroy()
            return
        }
        _puff = _puff - dt
        if (_puff <= 0 && _age < life - 1.2) {
            _puff = 0.07 / Fx.particleScale
            var rng = Fx.rng
            for (i in 0...3) {
                var a = rng.float(0, Num.pi * 2)
                var r = radius * rng.float(0, 1).sqrt * 0.85
                var p = transform.position + Vec3.new(a.cos * r, rng.float(0.4, 1.6), a.sin * r)
                Particles.emit(p, Vec3.up * 0.2, 0.3, 1, Vec4.new(0.36, 0.36, 0.4, 0.9), Vec4.new(0.28, 0.28, 0.32, 0), rng.float(2.4, 3.4), 2.0, -0.04, false)
            }
        }
    }
}
