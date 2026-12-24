import "core" for Time
import "math" for Math, Vec3, Vec4, Quat, Mat4
import "physics" for Physics, CollisionFlags
import "framework" for GameObject
import "player" for Player, PlayerState
import "enemy" for Enemy
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "online" for Online
import "interactables" for Barrel

// Axe and shield: a four-hit combo, a shield block, and swings that knock spells back.
class Barbarian is Player {
    construct new(data) {
        super(data)
    }

    idle_anim { 0 }
    block_attack_anim { 6 }
    attack_chop_anim { 7 }
    blocking_anim { 11 }
    block_hit_anim { 12 }
    hit_anim { 13 }
    death_anim { 14 }

    altState { PlayerState.block }

    gear { [["Axe1H", "1H_Axe", 180], ["ShieldRound", "Barbarian_Round_Shield"]] }
    axe { gearItem(0) }
    shield { gearItem(1) }

    start() {
        super.start()
        _swingHit = false
        _queued = false
        _swingTime = 0
        _combo = 0
        _timer = 0
        _blocked = false
    }

    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)
        // A blow or a fall that knocks the barbarian out of the block cuts a bash short.
        if (oldState == PlayerState.block) _bashing = false

        if (newState == PlayerState.attack) {
            _stick = pickTarget()
            // The next click can chain once most of the swing has played; clicks before that are buffered.
            _timer = animator.duration(attack_chop_anim + _combo) / comboSpeed * 0.55
            _queued = false
            _swingHit = false
            _swingTime = 0
            Sfx.at("whoosh", transform.position, isFinisher ? 0.8 : 0.5, isFinisher ? 0.75 : 1 + _combo * 0.05)
        }
    }

    blocks(dir) {
        if (state == PlayerState.block && Vec3.dot(dir, forward) < 0) {
            _blocked = true
            Sfx.at("block", transform.position)
            Fx.sparks(shield.transform.position, -dir)
            Fx.shake(0.06)
            return true
        }
        return false
    }

    // Damage rises through the combo.
    attackDamage { [20, 24, 30, 48][_combo] }

    // Combo: chop, diagonal slice, horizontal slice, then a heavy stab finisher.
    isFinisher { _combo == 3 }
    comboSpeed { isFinisher ? 1.6 : 2 }

    // The enemy a swing goes for: the closest one roughly where the player aims.
    pickTarget() {
        var fwd = aimDirection
        var best = null
        var bestDist = 3.2
        for (e in GameState.enemies) {
            if (e.health > 0) {
                var d = e.transform.position - transform.position
                d.y = 0
                var dist = d.magnitude
                if (dist < bestDist && dist > 0.01 && Vec3.dot(d / dist, fwd) > 0.3) {
                    best = e
                    bestDist = dist
                }
            }
        }
        return best
    }

    // Through the first part of a swing the barbarian closes in on its target and stops at
    // striking range, so the combo stays on it; with no target it lunges along its aim.
    swingStep(t) {
        if (t > 0.5) {
            move = Vec3.new(0, 0, 0)
            return
        }
        if (_stick != null && _stick.isValid && _stick.health > 0) {
            var d = _stick.transform.position - transform.position
            d.y = 0
            var gap = d.magnitude - 1.3
            if (gap > 0.05 && gap < 2.5) {
                move = d.normalized
                moveSpeed = Math.min(9, gap * 10)
                return
            }
            move = Vec3.new(0, 0, 0)
            return
        }
        move = aimDirection
        moveSpeed = (isFinisher ? 6 : 4) * (1 - t * 2)
    }

    // A swing knocks incoming spells back: at their caster if it still stands,
    // else at the nearest enemy in front, else wherever the player is aiming.
    deflectSpells() {
        var fwd = forward
        var chest = transform.position + Vec3.up * 1.0
        for (p in GameState.projectiles.toList) {
            // A bolt the axe meets breaks.
            if (p.canSmash && p.target != Enemy) {
                var d = p.transform.position - chest
                var flat = Vec3.new(d.x, 0, d.z)
                if (d.magnitude < 2.2 && flat.sqrMagnitude > 0.0001 && Vec3.dot(flat.normalized, fwd) > 0) p.smash()
            }
            if (p.canDeflect && p.target != Enemy) {
                var d = p.transform.position - chest
                var dist = d.magnitude
                var flat = Vec3.new(d.x, 0, d.z)
                if (dist < 2.2 && flat.sqrMagnitude > 0.0001 && Vec3.dot(flat.normalized, fwd) > 0) {
                    var aimAt = null
                    if (p.owner != null && p.owner.health > 0) {
                        aimAt = p.owner
                    } else {
                        var best = 12
                        for (e in GameState.enemies) {
                            if (e.health > 0) {
                                var to = e.transform.position - transform.position
                                to.y = 0
                                var m = to.magnitude
                                if (m < best && m > 0.01 && Vec3.dot(to / m, fwd) > 0.3) {
                                    best = m
                                    aimAt = e
                                }
                            }
                        }
                    }
                    var dir = aimAt != null ? aimAt.transform.position + Vec3.up * 1.0 - p.transform.position : fwd
                    p.deflect(dir, Enemy)
                }
            }
        }
    }

    update_attack() {
        faceAim()

        animator.speed = comboSpeed
        animator.looping = false
        animator.current = attack_chop_anim + _combo

        deflectSpells()

        _swingTime = _swingTime + Time.deltaTime
        swingStep(_swingTime * comboSpeed / animator.duration(attack_chop_anim + _combo))
        var enemy = null
        var point = null
        var dir = null
        if (!_swingHit) {
            // The weapon's own sweep...
            var pos = axe.transform.position
            var wfwd = axe.transform.rotation * Vec3.new(0, 1, 0)
            var hit = Physics.sphereCast(pos + wfwd * 0.5, wfwd, isFinisher ? 1.0 : 0.8, 0.2, CollisionFlags.default, CollisionFlags.character)
            if (hit.hasHit && hit.gameObject is Enemy) {
                enemy = hit.gameObject
                point = hit.point
                dir = -hit.normal
            }
            // ...or a reach arc in front during the strike window, so every combo step connects.
            var t = _swingTime * comboSpeed / animator.duration(attack_chop_anim + _combo)
            if (enemy == null && t > 0.25 && t < 0.65) {
                var fwd = forward
                var reach = isFinisher ? 2.4 : 1.9
                for (e in GameState.enemies) {
                    if (enemy == null && e.health > 0) {
                        var d = e.transform.position - transform.position
                        d.y = 0
                        var m = d.magnitude
                        if (m < reach && m > 0.01 && Vec3.dot(d / m, fwd) > 0.35) {
                            enemy = e
                            dir = d / m
                            point = e.transform.position + Vec3.up * 1.1 - dir * 0.3
                        }
                    }
                }
            }
        }
        // Barrels in the swing's path break whether or not a skeleton is hit.
        var swingT = _swingTime * comboSpeed / animator.duration(attack_chop_anim + _combo)
        if (swingT > 0.25 && swingT < 0.65 && Barrel.smashArc(transform.position, forward, isFinisher ? 2.4 : 1.9, 0.35)) {
            Fx.hitStop(0.04)
        }
        if (enemy != null) {
            var dmg = attackDamage
            if (enemy.getHit(dir, dmg)) {
                _swingHit = true
                registerHit()
                Fx.sparks(point, dir)
                Fx.boneHit(point, dir)
                if (isFinisher) {
                    // Heavy last hit: knocks the enemy back and lands with weight.
                    var push = enemy.transform.position - transform.position
                    push.y = 0
                    if (push.sqrMagnitude > 0.0001) enemy.controller.applyImpulse(push.normalized * 14)
                    Sfx.at("hit", point, 1, 0.75)
                    Sfx.at("block", point, 0.6, 0.7)
                    Fx.bigDust(enemy.transform.position, 24)
                    Fx.number(enemy.transform.position, "%(dmg)!", Vec3.new(1, 0.55, 0.2))
                    Fx.hitStop(0.13)
                    Fx.shake(0.22)
                } else {
                    Sfx.at("hit", point, 1, 1 + _combo * 0.06)
                    Fx.number(enemy.transform.position, "%(dmg)", Vec3.new(1, 0.9, 0.6))
                    Fx.hitStop(0.06)
                    Fx.shake(0.07 + _combo * 0.02)
                }
            }
        }

        // Buffer clicks during the swing so the chain doesn't need frame-perfect timing.
        if (attacked) _queued = true

        _timer = _timer - Time.deltaTime
        if ((_timer <= 0 || animator.hasEnded) && _queued) {
            _combo = (_combo + 1) % 4
            state = PlayerState.attack
        } else if (animator.hasEnded) {
            move = Vec3.new(0, 0, 0)
            moveSpeed = runSpeed
            state = PlayerState.idle
            _combo = 0
        }
    }

    // How fast the barbarian walks behind the shield, as a share of running.
    blockMoveScale { 0.4 }

    // How hard a shield bash throws enemies back, and how far in front it reaches.
    bashPush { 15 }
    bashReach { 2.4 }
    bashSpeed { 1.5 }

    // An attack behind the shield bashes with it: enemies close in front are thrown back,
    // unhurt. The shield stays up throughout, and an attack pressed during the bash goes
    // straight on to the combo's second swing, as if the bash had been its first.
    startBash() {
        _bashing = true
        _bashTime = 0
        _bashHit = false
        _queued = false
        move = Vec3.new(0, 0, 0)
        Sfx.at("whoosh", transform.position, 0.6, 0.8)
    }

    update_bash() {
        animator.speed = bashSpeed
        animator.looping = false
        animator.current = block_attack_anim
        deflectSpells()

        _bashTime = _bashTime + Time.deltaTime
        var t = _bashTime * bashSpeed / animator.duration(block_attack_anim)
        // A short shove forward behind the shield.
        if (t < 0.35) {
            move = aimDirection
            moveSpeed = 5 * (1 - t / 0.35)
        } else {
            move = Vec3.new(0, 0, 0)
        }

        if (!_bashHit && t > 0.3) {
            _bashHit = true
            var fwd = forward
            var any = false
            for (e in GameState.enemies) {
                if (e.health > 0 && e.controller != null) {
                    var d = e.transform.position - transform.position
                    d.y = 0
                    var m = d.magnitude
                    if (m < bashReach && m > 0.01 && Vec3.dot(d / m, fwd) > 0.2) {
                        e.controller.applyImpulse(d / m * bashPush)
                        any = true
                    }
                }
            }
            var c = shield.transform.position
            Sfx.at("block", c, any ? 0.9 : 0.5, 0.7)
            if (any) {
                Fx.sparks(c, fwd)
                Fx.dust(transform.position + fwd * 1.2)
                Fx.hitStop(0.05)
                Fx.shake(0.12)
                member.rumble(0.4, 0.5, 0.15)
            }
        }

        if (attacked) _queued = true
        if (_queued && (t > 0.55 || animator.hasEnded)) {
            _bashing = false
            _blocked = false
            _combo = 1
            state = PlayerState.attack
        } else if (animator.hasEnded) {
            _bashing = false
            moveSpeed = runSpeed
            if (!altHeld) {
                _blocked = false
                state = PlayerState.idle
            }
        }
    }

    update_block() {
        faceAim()
        if (_bashing == true) return update_bash()
        if (attacked) return startBash()
        // Shield up, still walking: slowly, facing the cursor.
        if (move.sqrMagnitude > 0) {
            move = screenMove
            moveSpeed = runSpeed * blockMoveScale
            _blockStep = (_blockStep == null ? 0 : _blockStep) - Time.deltaTime
            if (_blockStep <= 0) {
                _blockStep = 0.5
                Sfx.at("step", transform.position, 0.2)
            }
        } else {
            move = Vec3.new(0, 0, 0)
        }

        if (_blocked) {
            animator.speed = 1
            animator.looping = false
            animator.current = block_hit_anim
            if (animator.hasEnded) {
                _blocked = false
            }

        } else {
            animator.speed = 1
            animator.looping = true
            animator.current = blocking_anim
        }

        if (!altHeld) {
            _blocked = false
            moveSpeed = runSpeed
            state = PlayerState.idle
        }
    }

}

// Shared by the heroes that shoot: hold left mouse to keep firing at the cursor.
class Shooter is Player {
    static isAbstract { true }

    construct new(data) {
        super(data)
    }

    aim_anim { 1 }
    shoot_anim { 6 }

    // Seconds between shots.
    fireDelay { 0.5 }

    start() {
        super.start()
        _cooldown = 0
        _aimOffset = 0
    }

    // The held weapon's barrel (crossbow) or tip (staff), as an axis of the weapon, and how far
    // along it shots leave from.
    barrelAxis { Vec3.new(0, 0, 1) }
    muzzleReach { 0.4 }

    barrel { gearItem(0).transform.rotation * barrelAxis }

    // While shooting, how far the pose holds the weapon off the body's facing: the body turns
    // by that much less, so the weapon, not the chest, points at the cursor.
    aimOffset { _aimOffset }

    canAttack { attackHeld && _cooldown <= 0 }

    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)
        if (newState == PlayerState.attack) {
            _cooldown = fireDelay
            _fired = false
            _time = 0
            // The shot plays on the upper body, so the legs keep walking underneath.
            animator.layerPlay(shoot_anim)
            animator.layerLooping = false
            animator.layerSpeed = 1.6
        } else {
            animator.layerWeight = 0
        }
    }

    // Where shots leave from: the end of the weapon.
    muzzle {
        var b = barrel
        b.y = 0
        return gearItem(0).transform.position + (b.sqrMagnitude > 0.01 ? b.normalized : forward) * muzzleReach
    }

    // The direction from the muzzle to the point under the cursor, kept level.
    shotDirection {
        var target = aim != null ? aim : transform.position + forward * 5
        var d = target - muzzle
        d.y = 0
        return d.sqrMagnitude > 0.01 ? d.normalized : forward
    }

    // Spawns the shot towards a direction (overridden).
    fire(dir) {}

    // The moment in the shot animation the shot leaves (seconds).
    releaseTime { 0.08 }

    update_attack() {
        faceAim()
        // Shooting on the move slows you down. The legs run, strafe or stand on the base
        // track; the upper body shoots, then holds its aim while the button is held. A little
        // of the walk shows through the upper body so it doesn't look stiff.
        if (move.sqrMagnitude > 0) {
            move = screenMove
            animateMove()
            moveSpeed = moveSpeed * 0.6
            animator.layerWeight = 0.93
        } else {
            moveSpeed = runSpeed
            animator.speed = 1
            animator.looping = true
            animator.current = idle_anim
            animator.layerWeight = 1
        }
        if (animator.layerCurrent == shoot_anim && animator.layerHasEnded) {
            animator.layerCurrent = aim_anim
            animator.layerLooping = true
            animator.layerSpeed = 1
        }

        _time = _time + Time.deltaTime
        if (!_fired && _time >= releaseTime) {
            _fired = true
            fire(shotDirection)
        }
        if (tryAlt()) return
        if (!_fired) return
        if (canAttack) {
            state = PlayerState.attack
        } else if (!attackHeld && (_time >= fireDelay * 0.8 || move.sqrMagnitude > 0)) {
            moveSpeed = runSpeed
            state = move.sqrMagnitude > 0 ? PlayerState.movement : PlayerState.idle
        }
    }

    update() {
        _cooldown = _cooldown - Time.deltaTime
        super.update()

        var target = 0
        if (state == PlayerState.attack) {
            var b = barrel
            if (b.x * b.x + b.z * b.z > 0.04) target = Math.mod(Math.degrees(b.x.atan(b.z)) - yaw + 180, 360) - 180
        }
        _aimOffset = _aimOffset + (target - _aimOffset) * Math.min(1, 8 * Time.deltaTime)
    }

    // Credits a landed shot to the combo counter and shows the damage.
    static landed(owner, enemy, dmg, color) {
        if (owner != null && owner.isValid) owner.registerHit()
        Fx.number(enemy.transform.position, "%(dmg)", color)
    }
}

// Crossbow: slow, heavy bolts that knock enemies back.
class Archer is Shooter {
    construct new(data) {
        super(data)
    }

    fireDelay { 0.62 }

    // Bolts per load, and the seconds it takes to load the next five once they're spent.
    magazine { 5 }
    reloadTime { 1.5 }

    barrelAxis { Vec3.new(0, 0, 1) }
    muzzleReach { 0.4 }

    gear { [["Crossbow2H", "2H_Crossbow", 90], ["ArcherCape", "Rogue_Cape"]] }
    runSpeed { 5.4 }

    start() {
        super.start()
        _bolts = magazine
        _reload = 0
    }

    canAttack { super.canAttack && _reload <= 0 }

    ammo { [_bolts, magazine, _reload > 0 ? 1 - _reload / reloadTime : 1] }

    update() {
        if (_reload > 0) {
            _reload = _reload - Time.deltaTime
            if (_reload <= 0) {
                _bolts = magazine
                // Online the host's click reaches clients with its other sounds.
                if (!puppet) Sfx.at("button", transform.position, 0.6, 1.3)
            }
        }
        super.update()
    }

    // Online, on a client: the bolts left after the host's shot, and the reload under way.
    #!rpc
    netAmmo_(bolts, reload) {
        _bolts = bolts
        _reload = reload
    }

    catchUp(peer) { rpcId(peer, "netAmmo_", [_bolts, _reload]) }

    // The last bolt of a load goes out as a spread: this many bolts across this many degrees,
    // each a little weaker and shorter-lived, so emptying the crossbow ends with a bang.
    spreadBolts { 5 }
    spreadAngle { 32 }

    fire(dir) {
        _bolts = _bolts - 1
        var last = _bolts <= 0
        if (last) {
            _reload = reloadTime
            Sfx.at("lever", transform.position, 0.45, 1.4)
        }
        if (Online.isHost) rpc("netAmmo_", [_bolts, _reload])

        var origin = muzzle
        if (last) {
            var yaw = Math.degrees(dir.x.atan(dir.z))
            for (i in 0...spreadBolts) {
                var a = yaw + (i / (spreadBolts - 1) - 0.5) * spreadAngle
                var d = Quat.euler(0, a, 0) * Vec3.new(0, 0, 1)
                bolt(origin, Vec3.new(d.x, 0, d.z).normalized, 22, 0.75)
            }
            Sfx.at("crossbow", origin, 1, 0.75)
            Sfx.at("spell_hit", origin, 0.5, 1.6)
            Fx.sparks(origin, dir)
            Fx.shake(0.12)
            controller.applyImpulse(-dir * 5)
        } else {
            bolt(origin, dir, 30, 1.2)
            Sfx.at("crossbow", origin, 0.9)
            Fx.shake(0.04)
            controller.applyImpulse(-dir * 1.5)
        }
    }

    bolt(origin, dir, damage, lifetime) {
        var bolt = GameObject.load("[assets]/GameObjects/Characters/Bolt.gameobject")
        bolt.transform.position = origin
        // The bolt model points up its own Y axis: tip it forward, then turn it to the shot.
        bolt.transform.rotation = Quat.euler(0, Math.degrees(dir.x.atan(dir.z)), 0) * Quat.euler(-90, 0, 0)
        bolt.kind = "bolt"
        bolt.target = Enemy
        bolt.owner = this
        bolt.direction = dir
        bolt.speed = 30
        bolt.lifetime = lifetime
        bolt.damage = damage
        bolt.knockback = 6
        bolt.onHit = Fn.new { |enemy, dmg| Shooter.landed(this, enemy, dmg, Vec3.new(1, 0.9, 0.6)) }
        Online.shot(bolt, "[assets]/GameObjects/Characters/Bolt.gameobject")
    }
}

// Staff: quick arcane bolts; every fourth bursts and hits everything around it.
class Wizard is Shooter {
    construct new(data) {
        super(data)
    }

    fireDelay { 0.34 }

    // The staff runs along its X axis, tip towards +X; spells leave from the tip.
    barrelAxis { Vec3.new(1, 0, 0) }
    muzzleReach { 0.9 }


    gear { [["Staff", "2H_Staff"], ["WizardHat", "Mage_Hat"], ["WizardCape", "Mage_Cape"]] }
    runSpeed { 4.8 }

    // Right mouse raises a force field instead of rolling: for a moment nothing gets through,
    // spells bounce back at their casters and anyone swinging at the bubble is pushed off.
    altState { null }
    shieldTime { 2 }
    shieldCooldown { 5 }
    shieldRadius { 1.3 }
    shieldColor { Vec4.new(0.35, 0.75, 1, 1) }

    start() {
        super.start()
        _casts = 0
        _shieldT = 0
        _shieldCd = 0
        _fade = 0
        _pulse = 0
        _bubble = GameObject.load("[assets]/GameObjects/Characters/WizardShield.gameobject")
        _bubbleScale = _bubble.transform.scale.copy
        _bubble.meshRenderer.setColor("ShieldColor", shieldColor)
        updateShield(0)
    }

    shielded { _shieldT > 0 }

    update() {
        super.update()
        updateShield(Time.deltaTime)
    }

    updateShield(dt) {
        _shieldCd = Math.max(0, _shieldCd - dt)
        // Online the host raises it (netShield_ tells clients).
        if (!puppet && altPressed && _shieldCd <= 0 && state != PlayerState.dead) {
            _shieldT = shieldTime
            _shieldCd = shieldCooldown
            _pulse = 1
            Fx.arcaneBurst(chest, 1.2)
            Sfx.at("spell_cast", chest, 0.8, 0.6)
            repel(12)
            if (Online.isHost) rpc("netShield_", [])
        }
        _shieldT = Math.max(0, _shieldT - dt)
        _pulse = Math.max(0, _pulse - dt * 3)

        // Grows in quickly, flickers in its last half second, then shrinks away.
        var on = _shieldT > 0 ? 1 : 0
        if (_shieldT > 0 && _shieldT < 0.5 && (_shieldT * 16).floor % 2 == 0) on = 0.45
        _fade = _fade + (on - _fade) * Math.min(1, dt * 14)

        _bubble.transform.position = chest
        var grow = _fade < 0.01 ? 0.0001 : (0.75 + 0.25 * _fade) * (1 + _pulse * 0.12)
        _bubble.transform.scale = _bubbleScale * grow
        _bubble.meshRenderer.setFloat("Fade", _fade)
        _bubble.meshRenderer.setFloat("Pulse", _pulse)

        if (shielded && !puppet) deflectSpells()
    }

    // --- Online, on a client: the host raised the field, or something struck it ---

    #!rpc
    netShield_() {
        _shieldT = shieldTime
        _shieldCd = shieldCooldown
        _pulse = 1
    }

    #!rpc(reliability = "unreliable")
    netPulse_() { _pulse = 1 }

    // A spell or a blow struck the field: it pulses (on clients too).
    pulse() {
        _pulse = 1
        if (Online.isHost) rpc("netPulse_", [])
    }

    chest { transform.position + Vec3.up * 0.9 }

    // Spells that reach the bubble fly back at whoever cast them.
    deflectSpells() {
        var c = chest
        for (p in GameState.projectiles.toList) {
            if (p.canDeflect && p.target != Enemy && (p.transform.position - c).magnitude < shieldRadius + 0.2) {
                var back = p.owner != null && p.owner.isValid && p.owner.health > 0 ? p.owner.transform.position + Vec3.up - p.transform.position : p.direction * -1
                p.deflect(back, Enemy)
                pulse()
            }
        }
    }

    // Any hit is stopped while the field is up; whoever struck is thrown back.
    blocks(dir) {
        if (!shielded) return false
        pulse()
        var c = chest
        Fx.sparks(c - Vec3.new(dir.x, 0, dir.z).normalized * shieldRadius, Vec3.new(dir.x, 0, dir.z) * -1)
        Sfx.at("block", c, 0.9, 1.4)
        Fx.shake(0.05)
        repel(18)
        return true
    }

    // Throws back every enemy close to the bubble.
    repel(strength) {
        for (e in GameState.enemies) {
            if (e.health > 0) {
                var away = e.transform.position - transform.position
                away.y = 0
                var m = away.magnitude
                if (m < shieldRadius + 1.4 && m > 0.01) e.controller.applyImpulse(away / m * strength)
            }
        }
    }

    despawn() {
        if (_bubble != null) _bubble.destroy()
        super.despawn()
    }

    fire(dir) {
        _casts = _casts + 1
        var big = _casts % 4 == 0
        var spell = GameObject.load("[assets]/GameObjects/Skeletons/Spell.gameobject")
        var origin = muzzle
        spell.transform.position = origin
        spell.transform.scale = spell.transform.scale * (big ? 0.6 : 0.35)
        spell.kind = "arcane"
        spell.target = Enemy
        spell.owner = this
        spell.direction = dir
        spell.speed = big ? 16 : 22
        spell.lifetime = 1.4
        spell.damage = big ? 28 : 12
        spell.burst = big ? 2.6 : 0
        spell.coreColor = Vec4.new(0, 0.03, 0.08, 1)
        spell.rimColor = Vec4.new(0.35, 0.75, 1, 1)
        Online.shot(spell, "[assets]/GameObjects/Skeletons/Spell.gameobject")
        spell.onHit = Fn.new { |enemy, dmg| Shooter.landed(this, enemy, dmg, Vec3.new(0.6, 0.8, 1)) }
        Fx.arcaneCharge(origin)
        Sfx.at("spell_cast", origin, big ? 0.8 : 0.45, big ? 0.8 : 1.3)
        if (big) Fx.shake(0.06)
    }
}
