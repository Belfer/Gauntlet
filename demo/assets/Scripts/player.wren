import "core" for Time
import "device" for Input, Key, MouseButton, Screen
import "math" for Math, Vec3, Vec4, Quat, Mat4
import "physics" for Physics, CollisionFlags
import "graphics" for Graphics
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Animator, CharacterController, Attributes
import "character" for Character
import "camera" for ThirdPersonCamera
import "enemy" for Enemy
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "director" for Director
import "render" for Layers

class PlayerState {
    static idle { 0 }
    static movement { 1 }
    static block { 2 }
    static attack { 3 }
    static hit { 4 }
    static dead { 5 }
    static dodge { 6 }
    // A hero's own ability state (the highlander's whirlwind), run by update_special.
    static special { 7 }
}

// The hero. Placed in a level, a plain Player marks the start point: it turns into the
// hero picked on the start screen (Barbarian, Archer or Wizard, in heroes.wren).
class Player is Character {
    construct new(data) {
        super(data)
    }

    // Animation slots, the order of the Animator's list in each hero's .gameobject.
    idle_anim { 0 }
    running_anim { 2 }
    strafe_left_anim { 3 }
    strafe_right_anim { 4 }
    walking_backwards_anim { 5 }
    hit_anim { 8 }
    death_anim { 9 }
    dodge_forward_anim { 10 }
    dodge_backward_anim { 11 }
    dodge_left_anim { 12 }
    dodge_right_anim { 13 }

    runSpeed { 5 }

    // What the hero carries: [.gameobject, bone it follows, turn about Y in degrees, optional scale].
    gear { [] }

    // The carried object loaded from gear[i].
    gearItem(i) { _gear[i] }

    // Whether the aim stays put during an attack (a melee swing commits to its direction).
    locksAim { false }

    // Right mouse: heroes without a shield roll out of the way. A hero with its own
    // right-click ability returns null and reads altPressed itself.
    altState { PlayerState.dodge }

    // Whether right mouse went down this frame.
    altPressed { _altPressed == true }

    getHit(dir, dmg) {
        if (blocks(dir)) return false
        if (GameState.god && state != PlayerState.dead) {
            flash()
            Fx.number(transform.position, "immune", Vec3.new(1, 0.85, 0.4))
            return true
        }

        if (state != PlayerState.dead && state != PlayerState.hit && _invulnerable <= 0) {
            // Iron Rind from the merchant takes the edge off every hit.
            dmg = Math.max(1, (dmg * GameState.toughness).round)
            super.getHit(dir, dmg)
            _chain = 0
            _chainTimer = 0
            controller.applyImpulse(Vec3.new(dir.x, 0, dir.z) * 10)
            flash()
            Director.hurtFlash()
            Fx.shake(0.18)
            Fx.number(transform.position, "-%(dmg)", Vec3.new(1, 0.3, 0.25))
            Sfx.at("hit", transform.position, 0.9, 0.8)
            Sfx.at("hurt", transform.position)

            if (health > 0) {
                state = PlayerState.hit

            } else if (GameState.secondWinds > 0) {
                // A second wind from the merchant: back up at half health, briefly untouchable.
                GameState.secondWinds = GameState.secondWinds - 1
                health = (maxHealth * 0.5).round
                _invulnerable = 2
                state = PlayerState.hit
                Director.toast("Second wind!")
                Fx.heal(transform.position + Vec3.up * 0.5)
                Fx.bigDust(transform.position, 20)
                Fx.shake(0.3)
                Sfx.play("pickup")

            } else {
                state = PlayerState.dead
                Director.playerDied()
            }

            return true
        }
        return false
    }

    // Whether a hit from this direction is stopped (the barbarian's shield).
    blocks(dir) { false }

    // Heroes with a magazine, for the HUD: [shots left, shots per load, reload progress 0..1
    // (1: loaded)], or null for none.
    ammo { null }

    // Raised by Vigor from the merchant (shop.wren).
    maxHealth { GameState.maxHealth }

    start() {
        if (type == Player) {
            // A start point: remember it and put the hero there.
            _marker = true
            GameState.spawn = [transform.position.copy, transform.rotation]
            if (GameState.hero != null) GameState.spawnHero(GameState.hero)
            destroy()
            return
        }

        GameState.player = this
        health = GameState.health
        animator.blendTime = 0.12
        _focus = null
        _aim = null
        _yaw = 0
        _invulnerable = 0
        _stepTimer = 0
        _chain = 0
        _chainTimer = 0
        _dodgeCooldown = 0
        _dodgeDir = Vec3.new(0, 0, 1)

        // The camera outlives a hero swapped on the start screen.
        _cam = GameState.camera
        if (_cam == null || !_cam.isValid) {
            _cam = GameObject.create(ThirdPersonCamera)
            GameState.camera = _cam
        }
        _cam.target = this

        animator.current = idle_anim
        state = PlayerState.idle

        move = Vec3.new(0, 0, 0)
        moveSpeed = runSpeed

        _alt = false
        _dodgeQueued = 0
        _attacked = false
        _attackHeld = false

        _gear = []
        _gearOffsets = []
        for (g in gear) {
            _gear.add(GameObject.load("[assets]/GameObjects/Characters/%(g[0]).gameobject"))
            var s = g.count > 3 ? g[3] : 1
            _gearOffsets.add(Mat4.trs(Vec3.new(0, 0, 0), Quat.euler(0, g.count > 2 ? g[2] : 0, 0), Vec3.new(s, s, s)))
        }
        attachGear()

        // On the hero layer, so the lights they stand under (the lantern they carry, exit
        // portals) throw no shadow of them across the floor: Light.shadowIgnoreLayers.
        meshRenderer.layers = meshRenderer.layers | Layers.hero
        for (g in _gear) g.meshRenderer.layers = g.meshRenderer.layers | Layers.hero
    }

    // Keeps carried objects on their bones.
    attachGear() {
        var list = gear
        for (i in 0..._gear.count) {
            _gear[i].transform.matrix = transform.matrix * animator.getBoneMatrix(list[i][1]) * _gearOffsets[i]
        }
    }

    // Removes the hero and anything it carries.
    despawn() {
        if (GameState.player == this) GameState.player = null
        if (_gear != null) {
            for (g in _gear) g.destroy()
        }
        destroy()
    }

    // The interactable the player is looking at, shown as a prompt by the HUD.
    focus { _focus }

    // Where the cursor points on the floor.
    aim { _aim }
    aim=(v) { _aim = v }

    // Input this frame, read by the hero classes.
    attacked { _attacked }
    attackHeld { _attackHeld }
    altHeld { _alt }

    invulnerable=(v) { _invulnerable = v }

    // Consecutive hits that landed, shown by the HUD.
    chain { _chain }
    chainTimer { _chainTimer }

    // Counts a landed hit toward the combo counter.
    registerHit() {
        _chain = _chain + 1
        _chainTimer = 1.6
    }

    forward { transform.rotation * Vec3.new(0, 0, 1) }

    update_focus() {
        _focus = null
        var best = 1000
        var fwd = forward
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
        System.print("Potion: +%(healed.round) health, %(GameState.potions) left")
        Sfx.play("pickup")
    }

    // A Fury Draught: more might and quicker feet for a while (GameState.might, moveSpeed).
    drinkFury() {
        if (GameState.fury <= 0 || GameState.furious) {
            Sfx.play("denied", 0.6)
            return
        }
        GameState.fury = GameState.fury - 1
        GameState.furyTime = 8
        Fx.glow(transform.position + Vec3.up, Vec4.new(1, 0.3, 0.15, 1), 30)
        Fx.shake(0.12)
        Sfx.play("pickup", 0.8)
        Sfx.at("spell_cast", transform.position, 0.7, 0.6)
        Director.toast("Fury!")
    }

    // A Smoke Bomb: every skeleton close by loses sight of the hero.
    throwSmoke() {
        if (GameState.smoke <= 0) {
            Sfx.play("denied", 0.6)
            return
        }
        GameState.smoke = GameState.smoke - 1
        var at = transform.position
        Fx.bigDust(at, 50)
        Fx.emit(at + Vec3.up * 0.6, Vec3.up * 0.4, 3, 40, Vec4.new(0.2, 0.2, 0.24, 0.7), Vec4.new(0.15, 0.15, 0.18, 0), 0.9, 2.2, 0.1, false)
        Sfx.at("whoosh", at, 1, 0.6)
        var n = 0
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && !e.isBoss && (e.transform.position - at).magnitude < 5) {
                e.blind(3)
                n = n + 1
            }
        }
        System.print("Smoke bomb: %(n) lost sight of the hero")
    }

    // Quicker on their feet while a Fury Draught burns.
    moveSpeed { super.moveSpeed * (GameState.furious ? 1.2 : 1) }

    update_input() {
        if (!Director.playing || state == PlayerState.dead) {
            move = Vec3.new(0, 0, 0)
            _alt = false
            _altPressed = false
            _dodgeQueued = 0
            _attacked = false
            _attackHeld = false
            _focus = null
            return
        }

        update_focus()

        // Aim at the point on the floor under the mouse cursor.
        if (state != PlayerState.attack || !locksAim) _aim = _cam.groundPoint(Input.getMouseX(), Input.getMouseY(), Screen.width, Screen.height, transform.position.y)
        if (Input.getKeyOnce(Key.e) && _focus != null) {
            _focus.interact(this)
        }
        if (Input.getKeyOnce(Key.q)) {
            drinkPotion()
        }
        if (Input.getKeyOnce(Key.f)) drinkFury()
        if (Input.getKeyOnce(Key.r)) throwSmoke()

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

        _alt = Input.getMouseButton(MouseButton.right)
        // A dodge press is remembered briefly, so it isn't lost mid-shot.
        _altPressed = Input.getMouseButtonOnce(MouseButton.right)
        if (_altPressed) _dodgeQueued = 0.25
        _attacked = Input.getMouseButtonOnce(MouseButton.left)
        _attackHeld = Input.getMouseButton(MouseButton.left)
    }

    // Moves to the alternate state if right mouse asks for it; true if it did.
    tryAlt() {
        if (altState == PlayerState.block) {
            if (_alt) {
                state = PlayerState.block
                return true
            }
        } else if (altState == PlayerState.dodge && _dodgeQueued > 0 && _dodgeCooldown <= 0) {
            _dodgeQueued = 0
            state = PlayerState.dodge
            return true
        }
        return false
    }

    // Whether the hero can start an attack now (ranged heroes wait out their reload).
    canAttack { _attacked }

    update_idle() {
        animator.speed = 1
        animator.looping = true
        animator.current = idle_anim
        faceAim()

        if (tryAlt()) return
        if (canAttack) {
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

    faceAim() {
        if (_aim != null) {
            var d = _aim - transform.position
            if (d.x * d.x + d.z * d.z > 0.04) turnTo(Math.degrees(d.x.atan(d.z)) - aimOffset, 25)
        }
    }

    // Degrees the held weapon points away from the body's facing; the body turns by this
    // much less so the weapon, not the chest, lines up with the cursor.
    aimOffset { 0 }

    // The body's facing, in degrees about Y.
    yaw { _yaw }

    // Flat direction from the hero to where it aims.
    aimDirection {
        if (_aim != null) {
            var a = _aim - transform.position
            a.y = 0
            if (a.sqrMagnitude > 0.04) return a.normalized
        }
        return forward
    }

    // Plays the run, strafe or back-step that matches moving while facing the cursor.
    animateMove() {
        var fwd = forward
        var ahead = Vec3.dot(move, fwd)
        var side = Vec3.dot(move, Vec3.new(fwd.z, 0, -fwd.x))
        animator.looping = true
        // Hold on to the current gait near the boundaries, so small turns don't flip the
        // legs between running and strafing every frame.
        var cur = animator.current
        var forwardLimit = cur == running_anim ? 0.35 : 0.65
        var backLimit = cur == walking_backwards_anim ? -0.35 : -0.65
        if (ahead > forwardLimit) {
            animator.speed = 1.2
            animator.current = running_anim
            moveSpeed = runSpeed
        } else if (ahead < backLimit) {
            animator.speed = 1.3
            animator.current = walking_backwards_anim
            moveSpeed = runSpeed * 0.7
        } else {
            animator.speed = 1.2
            var strafe = side > 0 ? strafe_left_anim : strafe_right_anim
            if ((cur == strafe_left_anim || cur == strafe_right_anim) && side.abs < 0.2) strafe = cur
            animator.current = strafe
            moveSpeed = runSpeed * 0.85
        }
    }

    // Top-down: WASD moves in screen directions.
    screenMove { (Quat.euler(0, ThirdPersonCamera.yaw, 0) * move).normalized }

    update_movement() {
        if (move.sqrMagnitude > 0) {
            move = screenMove

            // The body faces the cursor; the legs run, strafe or back off to match.
            if (_aim != null) {
                faceAim()
            } else {
                turnTo(Math.degrees(move.x.atan(move.z)), 14)
            }
            animateMove()

            _stepTimer = _stepTimer - Time.deltaTime
            if (_stepTimer <= 0) {
                _stepTimer = 0.3
                Sfx.at("step", transform.position, 0.3)
                Fx.dust(transform.position)
            }

        } else {
            moveSpeed = runSpeed
            state = PlayerState.idle
        }

        if (tryAlt()) return
        if (canAttack) state = PlayerState.attack
    }

    // Overridden by each hero.
    update_attack() { state = PlayerState.idle }
    update_special() { state = PlayerState.idle }
    update_block() { state = PlayerState.idle }

    // A quick roll in the move direction (or a hop back when standing still), untouchable while it lasts.
    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)
        if (newState == PlayerState.dodge) {
            if (move.sqrMagnitude > 0) {
                // Roll the way you're moving, turning into it.
                _dodgeDir = screenMove
                _yaw = Math.degrees(_dodgeDir.x.atan(_dodgeDir.z))
                transform.rotation = Quat.euler(0, _yaw, 0)
                _dodgeAnim = dodge_forward_anim
            } else {
                _dodgeDir = -forward
                _dodgeAnim = dodge_backward_anim
            }
            _dodgeTime = 0
            _invulnerable = 0.4
            _dodgeCooldown = 0.75
            Sfx.at("whoosh", transform.position, 0.45, 0.6)
            Fx.dust(transform.position)
        }
    }

    update_dodge() {
        _dodgeTime = _dodgeTime + Time.deltaTime
        move = _dodgeDir
        moveSpeed = _dodgeTime < 0.35 ? 10 : 3
        animator.speed = 1.6
        animator.looping = false
        animator.current = _dodgeAnim
        if (_dodgeTime > 0.5 || animator.hasEnded) {
            moveSpeed = runSpeed
            Fx.dust(transform.position)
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
        if (_marker) return
        super.update()

        GameState.health = health
        if (GameState.furious) {
            GameState.furyTime = Math.max(0, GameState.furyTime - Time.deltaTime)
            if (Fx.rng.float() < Time.deltaTime * 14) Fx.ember(transform.position + Vec3.new(Fx.rng.float(-0.4, 0.4), Fx.rng.float(0.3, 1.6), Fx.rng.float(-0.4, 0.4)))
        }
        _invulnerable = _invulnerable - Time.deltaTime
        _dodgeCooldown = _dodgeCooldown - Time.deltaTime
        _dodgeQueued = _dodgeQueued - Time.deltaTime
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

        } else if (state == PlayerState.dodge) {
            update_dodge()

        } else if (state == PlayerState.hit) {
            update_hit()

        } else if (state == PlayerState.dead) {
            update_dead()

        } else if (state == PlayerState.special) {
            update_special()
        }
        attachGear()
    }
}
