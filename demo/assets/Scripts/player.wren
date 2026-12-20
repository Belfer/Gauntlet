import "core" for Time
import "device" for Input, Key, MouseButton, Screen
import "math" for Math, Vec3, Quat, Mat4
import "physics" for Physics, CollisionFlags
import "graphics" for Graphics
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Animator, CharacterController, Attributes
import "character" for Character
import "camera" for ThirdPersonCamera
import "enemy" for Enemy
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "director" for Director

class PlayerState {
    static idle { 0 }
    static movement { 1 }
    static block { 2 }
    static attack { 3 }
    static hit { 4 }
    static dead { 5 }
}

class Player is Character {
    construct new(data) {
        super(data)
    }

    idle_anim { 0 }
    melee_2h_idle_anim { 1 }
    running_anim { 2 }
    strafe_left_anim { 3 }
    strafe_right_anim { 4 }
    walking_backwards_anim { 5 }
    attack_block_anim { 6 }
    attack_chop_anim { 7 }
    attack_slice_dia_anim { 8 }
    attack_slice_hor_anim { 9 }
    attack_stab_anim { 10 }
    blocking_anim { 11 }
    block_hit_anim { 12 }
    hit_anim { 13 }
    death_anim { 14 }

    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)

        if (newState == PlayerState.attack) {
            assistAim()
            // The next click can chain once most of the swing has played; clicks before that are buffered.
            _timer = animator.duration(attack_chop_anim + _combo) / comboSpeed * 0.55
            _queued = false
            _swingHit = false
            _swingTime = 0
            Sfx.at("swing", transform.position, isFinisher ? 1 : 0.7, isFinisher ? 0.8 : 1)
            // Step into each swing, a bigger step on the finisher.
            var fwd = transform.rotation * Vec3.new(0, 0, 1)
            controller.applyImpulse(fwd * (isFinisher ? 4 : 2))
        }
    }

    getHit(dir, dmg) {
        if (state == PlayerState.block) {
            var fwd = transform.rotation * Vec3.new(0, 0, 1)
            var dot = Vec3.dot(dir, fwd)
            if (dot < 0) {
                _blocked = true
                Sfx.at("block", transform.position)
                Fx.sparks(_shield.transform.position, -dir)
                Fx.shake(0.06)
                return false
            }
        }

        if (state != PlayerState.dead && state != PlayerState.hit && _invulnerable <= 0) {
            super.getHit(dir, dmg)
            _chain = 0
            _chainTimer = 0
            controller.applyImpulse(Vec3.new(dir.x, 0, dir.z) * 10)
            flash()
            Director.hurtFlash()
            Fx.shake(0.18)
            Fx.number(transform.position, "-%(dmg)", Vec3.new(1, 0.3, 0.25))
            Sfx.at("hurt", transform.position)

            if (health > 0) {
                state = PlayerState.hit

            } else {
                state = PlayerState.dead
                Director.playerDied()
            }

            return true
        }
        return false
    }

    start() {
        GameState.player = this
        health = GameState.health
        animator.blendTime = 0.12
        _focus = null
        _aim = null
        _yaw = 0
        _invulnerable = 0
        _stepTimer = 0
        _swingHit = false
        _queued = false
        _swingTime = 0
        _chain = 0
        _chainTimer = 0

        _cam = GameObject.create(ThirdPersonCamera)
        _cam.target = this

        _axe1h = GameObject.load("[assets]/GameObjects/Characters/Axe1H.gameobject")
        _shield = GameObject.load("[assets]/GameObjects/Characters/ShieldRound.gameobject")

        animator.current = idle_anim
        state = PlayerState.idle
        
        move = Vec3.new(0, 0, 0)
        moveSpeed = 5

        // Input
        _blocking = false
        _blocked = false
        _attacked = false
        _combo = 0
        _timer = 0
    }

    // The interactable the player is looking at, shown as a prompt by the HUD.
    focus { _focus }

    // Damage rises through the combo.
    attackDamage { [20, 24, 30, 48][_combo] }

    update_focus() {
        _focus = null
        var best = 1000
        var fwd = transform.rotation * Vec3.new(0, 0, 1)
        for (o in GameState.interactables) {
            if (o.canInteract) {
                var d = o.interactPosition - transform.position
                d.y = 0
                var dist = d.magnitude
                // Prefer what's in front of the player.
                var score = dist - (dist > 0.01 ? Vec3.dot(d / dist, fwd) : 1) * 0.5
                if (dist < o.interactRadius && score < best) {
                    best = score
                    _focus = o
                }
            }
        }
    }

    drinkPotion() {
        if (GameState.potions <= 0 || health >= maxHealth) {
            Sfx.play("denied", 0.6)
            return
        }
        GameState.potions = GameState.potions - 1
        var healed = Math.min(40, maxHealth - health)
        health = health + healed
        Fx.heal(transform.position + Vec3.up * 0.5)
        Fx.number(transform.position, "+%(healed.round)", Vec3.new(0.4, 1, 0.5))
        Sfx.play("pickup")
    }

    update_input() {
        if (!Director.playing || state == PlayerState.dead) {
            move = Vec3.new(0, 0, 0)
            _blocking = false
            _attacked = false
            _focus = null
            return
        }

        update_focus()

        // Aim at the point on the floor under the mouse cursor.
        if (state != PlayerState.attack) _aim = _cam.groundPoint(Input.getMouseX(), Input.getMouseY(), Screen.width, Screen.height, transform.position.y)
        if (Input.getKeyOnce(Key.e) && _focus != null) {
            _focus.interact(this)
        }
        if (Input.getKeyOnce(Key.q)) {
            drinkPotion()
        }

        var mz = 0
        var mx = 0
        if (Input.getKey(Key.w)) {
            mz = mz + 1
        } else if (Input.getKey(Key.s)) {
            mz = mz - 1
        }
        if (Input.getKey(Key.a)) {
            mx = mx + 1
        } else if (Input.getKey(Key.d)) {
            mx = mx - 1
        }
        move = Vec3.new(mx, 0, mz)

        _blocking = Input.getMouseButton(MouseButton.right)

        _attacked = false
        if (Input.getMouseButtonOnce(MouseButton.left)) {
            _attacked = true
        }
    }
    
    update_idle() {
        animator.speed = 1
        animator.looping = true
        animator.current = idle_anim
        faceAim()

        if (_blocking) {
            state = PlayerState.block
            
        } else if (_attacked) {
            state = PlayerState.attack

        } else if (move.sqrMagnitude > 0) {
            state = PlayerState.movement
        }
    }

    // Turn smoothly towards a yaw in degrees, taking the short way round.
    turnTo(yaw, rate) {
        var d = Math.mod(yaw - _yaw + 180, 360) - 180
        _yaw = _yaw + d * Math.min(1, rate * Time.deltaTime)
        transform.rotation = Quat.euler(0, _yaw, 0)
    }

    // Melee aim assist: snap to the closest enemy roughly where the player is aiming.
    assistAim() {
        var fwd = transform.rotation * Vec3.new(0, 0, 1)
        if (_aim != null) {
            var a = _aim - transform.position
            a.y = 0
            if (a.sqrMagnitude > 0.04) fwd = a.normalized
        }
        var best = null
        var bestDist = 2.6
        for (e in GameState.enemies) {
            if (e.health > 0) {
                var d = e.transform.position - transform.position
                d.y = 0
                var dist = d.magnitude
                if (dist < bestDist && dist > 0.01 && Vec3.dot(d / dist, fwd) > -0.2) {
                    best = e
                    bestDist = dist
                }
            }
        }
        if (best != null) _aim = best.transform.position.copy
    }

    // A swing knocks incoming spells back: at their caster if it still stands,
    // else at the nearest enemy in front, else wherever the player is aiming.
    deflectSpells() {
        var fwd = transform.rotation * Vec3.new(0, 0, 1)
        var chest = transform.position + Vec3.up * 1.0
        for (p in GameState.projectiles.toList) {
            if (!p.reflected) {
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

    faceAim() {
        if (_aim != null) {
            var d = _aim - transform.position
            if (d.x * d.x + d.z * d.z > 0.04) turnTo(Math.degrees(d.x.atan(d.z)), 25)
        }
    }

    update_movement() {
        if (move.sqrMagnitude > 0) {
            // Top-down: WASD moves in screen directions.
            move = (Quat.euler(0, ThirdPersonCamera.yaw, 0) * move).normalized

            // The body faces the cursor; the legs run, strafe or back off to match.
            if (_aim != null) {
                faceAim()
            } else {
                turnTo(Math.degrees(move.x.atan(move.z)), 14)
            }
            var fwd = transform.rotation * Vec3.new(0, 0, 1)
            var ahead = Vec3.dot(move, fwd)
            var side = Vec3.dot(move, Vec3.new(fwd.z, 0, -fwd.x))
            animator.looping = true
            if (ahead > 0.5) {
                animator.speed = 1.2
                animator.current = running_anim
                moveSpeed = 5
            } else if (ahead < -0.5) {
                animator.speed = 1.3
                animator.current = walking_backwards_anim
                moveSpeed = 3.5
            } else {
                animator.speed = 1.2
                animator.current = side > 0 ? strafe_left_anim : strafe_right_anim
                moveSpeed = 4.2
            }

            _stepTimer = _stepTimer - Time.deltaTime
            if (_stepTimer <= 0) {
                _stepTimer = 0.3
                Sfx.at("step", transform.position, 0.3)
                Fx.dust(transform.position)
            }

        } else {
            state = PlayerState.idle
        }

        if (_blocking) {
            state = PlayerState.block

        } else if (_attacked) {
            state = PlayerState.attack
        }
    }

    update_attack() {
        faceAim()
        move = Vec3.new(0, 0, 0)

        animator.speed = comboSpeed
        animator.looping = false
        animator.current = attack_chop_anim + _combo

        deflectSpells()

        _swingTime = _swingTime + Time.deltaTime
        var enemy = null
        var point = null
        var dir = null
        if (!_swingHit) {
            // The weapon's own sweep...
            var pos = _axe1h.transform.position
            var wfwd = _axe1h.transform.rotation * Vec3.new(0, 1, 0)
            var hit = Physics.sphereCast(pos + wfwd * 0.5, wfwd, isFinisher ? 1.0 : 0.8, 0.2, CollisionFlags.default, CollisionFlags.character)
            if (hit.hasHit && hit.gameObject is Enemy) {
                enemy = hit.gameObject
                point = hit.point
                dir = -hit.normal
            }
            // ...or a reach arc in front during the strike window, so every combo step connects.
            var t = _swingTime * comboSpeed / animator.duration(attack_chop_anim + _combo)
            if (enemy == null && t > 0.25 && t < 0.65) {
                var fwd = transform.rotation * Vec3.new(0, 0, 1)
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
        if (enemy != null) {
            var dmg = attackDamage
            if (enemy.getHit(dir, dmg)) {
                _swingHit = true
                _chain = _chain + 1
                _chainTimer = 1.6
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
        if (_attacked) _queued = true

        _timer = _timer - Time.deltaTime
        if ((_timer <= 0 || animator.hasEnded) && _queued) {
            _combo = (_combo + 1) % 4
            state = PlayerState.attack
        } else if (animator.hasEnded) {
            state = PlayerState.idle
            _combo = 0
        }
    }

    // Combo: chop, diagonal slice, horizontal slice, then a heavy stab finisher.
    isFinisher { _combo == 3 }
    comboSpeed { isFinisher ? 1.6 : 2 }

    // Consecutive hits that landed, shown by the HUD.
    chain { _chain }
    chainTimer { _chainTimer }

    update_block() {
        faceAim()
        move = Vec3.new(0, 0, 0)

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

        if (!_blocking) {
            _blocked = false
            state = PlayerState.idle
        }
    }

    update_hit() {
        move = Vec3.new(0, 0, 0)
        animator.looping = false
        animator.current = hit_anim
        if (animator.hasEnded) {
            // A moment of grace after a hit so groups can't juggle the player.
            _invulnerable = 0.6
            state = PlayerState.idle
        }
    }

    update_dead() {
        move = Vec3.new(0, 0, 0)
        animator.speed = 1
        animator.looping = false
        animator.current = death_anim
    }

    update() {
        super.update()

        GameState.health = health
        _invulnerable = _invulnerable - Time.deltaTime
        _chainTimer = _chainTimer - Time.deltaTime
        if (_chainTimer <= 0) _chain = 0
        update_input()

        if (state == PlayerState.idle) {
            update_idle()

        } else if (state == PlayerState.movement) {
            update_movement()

        } else if (state == PlayerState.attack) {
            update_attack()

        } else if (state == PlayerState.block) {
            update_block()

        } else if (state == PlayerState.hit) {
            update_hit()

        } else if (state == PlayerState.dead) {
            update_dead()
        }

        var offset = Mat4.trs(Vec3.new(0, 0, 0), Quat.euler(0, 180, 0), Vec3.new(1, 1, 1))
        _axe1h.transform.matrix = transform.matrix * animator.getBoneMatrix("1H_Axe") * offset
        _shield.transform.matrix = transform.matrix * animator.getBoneMatrix("Barbarian_Round_Shield")
    }
}
