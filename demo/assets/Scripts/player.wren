import "core" for Time
import "device" for Input, Key, MouseButton, Screen
import "math" for Math, Vec2, Vec3, Vec4, Quat, Mat4
import "physics" for Physics, CollisionFlags
import "graphics" for Graphics
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Animator, CharacterController, Attributes
import "character" for Character
import "camera" for ThirdPersonCamera
import "enemy" for Enemy
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "director" for Director
import "bounty" for Bounty
import "render" for Layers
import "online" for Online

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
// hero picked on the start screen (heroes.wren, highlander.wren, necromancer.wren).
class Player is Character {
    construct new(data) {
        super(data)
        // The party member this hero belongs to (GameState.spawnHero sets who is spawning).
        _member = GameState.spawning != null ? GameState.spawning : GameState.lead
    }

    // The PartyMember playing this hero.
    member { _member }

    // Down: knocked out, waiting for another hero to stand by them (or for the run to end).
    isDown { state == PlayerState.dead }

    // How far a revive has come, 0 to 1 (drawn by the HUD).
    reviveProgress { _revive == null ? 0 : _revive / Player.reviveTime }
    static reviveTime { 3 }
    static reviveRadius { 1.9 }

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

    // A heavy crossbow bolt (a skeleton archer's): no blade knocks it back (Projectile.reflectable),
    // but a raised shield, a guard or a field stops it like any blow, and a dodge slips it.
    getHitThrough(dir, dmg) { getHit(dir, dmg) }

    // Online, on the host: a client has just loaded the level; heroes send it what it can't know
    // otherwise (the Archer's bolts).
    catchUp(peer) {}

    // A fall into an open grate (Grate in deep.wren): no shield, guard or dodge stops it.
    fall(dmg) {
        _falling = true
        var hurt = getHit(Vec3.new(0, 0, 0), dmg)
        _falling = false
        return hurt
    }

    getHit(dir, dmg) {
        if (puppet) return false
        if (_falling != true && blocks(dir)) return false
        if (GameState.god && state != PlayerState.dead) {
            flash()
            Fx.number(transform.position, "immune", Vec3.new(1, 0.85, 0.4))
            return true
        }

        if (state != PlayerState.dead && (_falling == true || (state != PlayerState.hit && _invulnerable <= 0))) {
            // Iron Rind from the merchant takes the edge off every hit.
            dmg = Math.max(1, (dmg * _member.toughness).round)
            super.getHit(dir, dmg)
            _chain = 0
            _chainTimer = 0
            controller.applyImpulse(Vec3.new(dir.x, 0, dir.z) * 10)
            flash()
            if (!GameState.coop) Director.hurtFlash()
            _member.rumble(0.5, 0.8, 0.25)
            Fx.shake(0.18)
            Fx.number(transform.position, "-%(dmg)", Vec3.new(1, 0.3, 0.25))
            Sfx.at("hit", transform.position, 0.9, 0.8)
            Sfx.at("hurt", transform.position)

            if (health > 0) {
                state = PlayerState.hit

            } else if (_member.secondWinds > 0) {
                // A second wind from the merchant: back up at half health, briefly untouchable.
                _member.secondWinds = _member.secondWinds - 1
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
                _revive = 0
                _member.rumble(1, 1, 0.6)
                Director.heroDown(this)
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
    // What the HUD calls the pips of ammo when it isn't reloading.
    ammoLabel { "BOLTS" }

    // Raised by Vigor from the merchant (shop.wren).
    maxHealth { _member.maxHealth }

    start() {
        if (type == Player) {
            // A start point: remember it and put the hero there.
            _marker = true
            GameState.spawn = [transform.position.copy, transform.rotation]
            GameState.spawnParty()
            destroy()
            return
        }

        _member.obj = this
        health = _member.health
        _revive = 0
        _aimDir = null
        _mouseAim = true
        _lastMouse = null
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
        if (_member.pad != null && GameState.coop) {
            var c = _member.color
            _member.pad.setPadLight(c.x, c.y, c.z)
        }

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
        if (_member.obj == this) _member.obj = null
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
        Bounty.reach("combo", _chain)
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
        if (_member.potions <= 0 || health >= maxHealth) {
            Sfx.play("denied", 0.6)
            return
        }
        _member.potions = _member.potions - 1
        Bounty.drank()
        var healed = Math.min(40, maxHealth - health)
        health = health + healed
        Fx.heal(transform.position + Vec3.up * 0.5)
        Fx.number(transform.position, "+%(healed.round)", Vec3.new(0.4, 1, 0.5))
        System.print("Potion: %(_member) +%(healed.round) health, %(_member.potions) left")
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
        Director.toast(GameState.coop ? "%(_member): Fury!" : "Fury!")
    }

    // A Thunder Flask, smashed at the hero's feet: a blast that hurts every skeleton close by
    // (with the hero's might) and throws them back. A way out when the dead close in.
    static flaskRadius { 4.5 }
    static flaskDamage { 30 }

    smashFlask() {
        if (GameState.flask <= 0) {
            Sfx.play("denied", 0.6)
            return
        }
        GameState.flask = GameState.flask - 1
        var at = transform.position
        Fx.arcaneBurst(at + Vec3.up * 0.5, Player.flaskRadius * 0.7)
        Fx.bigDust(at, 40)
        Fx.glow(at + Vec3.up, Vec4.new(0.45, 0.75, 1, 1), 30)
        Fx.shake(0.25)
        Fx.hitStop(0.05)
        Sfx.at("spell_hit", at, 1, 0.55)
        Sfx.at("whoosh", at, 0.8, 0.7)
        var n = 0
        for (e in GameState.enemies.toList) {
            if (e.isValid && e.health > 0) {
                var away = e.transform.position - at
                away.y = 0
                var dist = away.magnitude
                if (dist < Player.flaskRadius) {
                    var dir = dist > 0.01 ? away / dist : forward
                    if (e.getHit(dir, Player.flaskDamage)) n = n + 1
                    if (!e.isBoss && e.controller != null) e.controller.applyImpulse(dir * Math.lerp(16, 8, dist / Player.flaskRadius))
                }
            }
        }
        Director.toast(GameState.coop ? "%(_member): Thunder Flask!" : "Thunder Flask!")
        System.print("Thunder flask: %(n) hit")
    }

    // Quicker on their feet while a Fury Draught burns.
    moveSpeed { super.moveSpeed * (_member.furious ? 1.2 : 1) }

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
        var m = _member

        // Aim: the mouse cursor on the floor, or the right stick (a pad player, or one playing
        // alone who last aimed with a stick). Only the right stick aims: with it at rest a pad
        // player keeps aiming where they last aimed, whichever way the left stick moves them.
        var stick = m.vector("aim_left", "aim_right", "aim_down", "aim_up")
        var stickHeld = stick.x * stick.x + stick.y * stick.y > 0.04
        if (m.hasMouse) {
            var mouse = [Input.getMouseX(), Input.getMouseY()]
            if (_lastMouse != null && (mouse[0] - _lastMouse[0]).abs + (mouse[1] - _lastMouse[1]).abs > 3) _mouseAim = true
            _lastMouse = mouse
            if (stickHeld && m.device == Input.anyDevice) _mouseAim = false
            if (m.device == Input.keyboardMouse) _mouseAim = true
        } else {
            _mouseAim = false
        }
        var lockAim = state == PlayerState.attack && locksAim
        // Online: a player on another machine who aims with the mouse sends where it points.
        var remoteMouse = m.pad != null && !m.pad.isLocal && m.pad.usesKeyboardMouse
        if (remoteMouse) _mouseAim = true
        if (!lockAim) {
            if (remoteMouse) {
                var a = m.pad.vector("aim")
                if (a != null) _aim = Vec3.new(a.x, transform.position.y, a.z)
            } else if (_mouseAim) {
                _aim = _cam.groundPoint(Input.getMouseX(), Input.getMouseY(), Screen.width, Screen.height, transform.position.y)
            } else {
                if (stickHeld) {
                    _aimDir = Quat.euler(0, ThirdPersonCamera.yaw, 0) * Vec3.new(-stick.x, 0, stick.y)
                    _aimDir = _aimDir.normalized
                } else if (_aimDir == null) {
                    _aimDir = forward
                }
                _aim = transform.position + assist(_aimDir) * 6
            }
        }
        if (m.justPressed("interact") && _focus != null) {
            _focus.interact(this)
        }
        if (m.justPressed("potion")) {
            drinkPotion()
        }
        if (m.justPressed("fury")) drinkFury()
        if (m.justPressed("flask")) smashFlask()

        var v = m.vector("move_left", "move_right", "move_down", "move_up")
        move = Vec3.new(-v.x, 0, v.y)

        _alt = m.pressed("dodge")
        // A dodge press is remembered briefly, so it isn't lost mid-shot.
        _altPressed = m.justPressed("dodge")
        if (_altPressed) _dodgeQueued = 0.25
        _attacked = m.justPressed("attack")
        _attackHeld = m.pressed("attack")
    }

    // Whether this hero aims with the mouse right now (the HUD draws their reticle at it).
    aimsWithMouse { _mouseAim == true }

    // Light aim assist for a stick: bends a direction onto the nearest monster within a narrow
    // cone in front of it.
    assist(dir) {
        var best = null
        var bestScore = 0
        var pos = transform.position
        for (e in GameState.enemies) {
            // Nothing to lock on to in the smoke.
            if (e.isValid && e.health > 0 && !GameState.hidden(e.transform.position)) {
                var d = e.transform.position - pos
                d.y = 0
                var dist = d.magnitude
                if (dist > 0.5 && dist < 14) {
                    var c = Vec3.dot(d / dist, dir)
                    if (c > 0.93) {
                        var score = c * 10 - dist * 0.3
                        if (best == null || score > bestScore) {
                            best = d / dist
                            bestScore = score
                        }
                    }
                }
            }
        }
        return best != null ? best : dir
    }

    // Co-op: one shared screen, so a hero can't walk away from the others. Like a rubber band:
    // past leashSoft of the way to the edge each step outwards is shorter and the hero is drawn
    // back a little, more so further out, until at the edge they get no further.
    leash() {
        if (!GameState.coop || move.sqrMagnitude == 0) return
        var l = ThirdPersonCamera.leashOf(this)
        if (l == null) return
        var k = ThirdPersonCamera.leashPull(l[0])
        if (k <= 0) return
        var d = transform.position - l[1]
        var ax = ThirdPersonCamera.leashX
        var az = ThirdPersonCamera.leashZ
        // Outwards, across the ellipse.
        var n = Vec3.new(d.x / (ax * ax), 0, d.z / (az * az))
        if (n.sqrMagnitude < 0.0000001) return
        n = n.normalized
        var w = state == PlayerState.idle ? screenMove : move
        var out = Vec3.dot(w, n)
        if (out > 0) w = w - n * (out * k)
        move = w - n * (0.35 * k)
    }

    // While down, a standing hero beside them brings them back up (faster with more helpers).
    update_revive(dt) {
        var helpers = 0
        for (h in GameState.heroObjects) {
            if (h != this && h.health > 0 && !h.isDown && (h.transform.position - transform.position).magnitude < Player.reviveRadius) helpers = helpers + 1
        }
        if (helpers > 0) {
            _revive = _revive + dt * (1 + (helpers - 1) * 0.5)
            if (Fx.rng.float() < dt * 10) Fx.heal(transform.position + Vec3.up * 0.3)
        } else {
            _revive = Math.max(0, _revive - dt * 0.5)
        }
        if (_revive >= Player.reviveTime) revive()
    }

    revive() {
        _revive = 0
        health = (maxHealth * 0.35).round
        _invulnerable = 1.5
        state = PlayerState.idle
        Fx.heal(transform.position + Vec3.up * 0.5)
        Fx.bigDust(transform.position, 12)
        Sfx.play("pickup")
        Director.toast("%(_member) is back up!")
        _member.rumble(0.3, 0.3, 0.3)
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

    // Online, on a client: the host moves this hero. One of this machine's own players sends
    // where their mouse points (the player's "aim" vector; the rest of their input goes on its own).
    puppetUpdate() {
        super.puppetUpdate()
        if (Online.isLocal(_member)) {
            var m = _member
            if (m.pad != null && m.hasMouse && _cam != null && _cam.isValid) {
                var a = _cam.groundPoint(Input.getMouseX(), Input.getMouseY(), Screen.width, Screen.height, transform.position.y)
                if (a != null) {
                    m.pad.setVector("aim", a)
                    _aim = a
                }
            }
            update_focus()
        }
        attachGear()
    }

    netStateChanged(oldState, newState) {
        if (newState == PlayerState.dead) _revive = 0
    }

    update() {
        if (_marker) return
        if (puppet) return super.update()
        GameState.acting = _member
        leash()
        super.update()
        // The death plane (Character.deathPlane): a hero who falls off the world is lost at once
        // rather than stuck falling; with god mode on, they are set back at the level's start.
        if (health > 0 && !isDown && transform.position.y < Character.deathPlane) {
            if (GameState.god) {
                transform.position = GameState.spawn[0]
            } else {
                fall(99999)
            }
        }

        if (_member.furious) {
            _member.furyTime = Math.max(0, _member.furyTime - Time.deltaTime)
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
            if (GameState.coop && Director.playing) update_revive(Time.deltaTime)

        } else if (state == PlayerState.special) {
            update_special()
        }
        attachGear()
        GameState.acting = null
    }
}
