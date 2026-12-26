import "core" for Time
import "math" for Math, Vec3, Vec4, Quat, Mat4
import "framework" for GameObject, Light
import "physics" for Physics, CollisionFlags
import "enemy" for Enemy, EnemyState
import "player" for Player, PlayerState
import "gamestate" for GameState
import "online" for Online
import "fx" for Fx, Sfx
import "interactables" for Interactable, Pickup
import "waves" for Waves
import "achievements" for Achievements

// Vesper, the last fight of the game (Vesper's Hoard, VESPERS_HOARD_PLAN.md): two bosses in one.
//
// STAGE ONE, the Merchant: a trickster who keeps her distance, three phases like every boss.
//   I   Her wares. Fans of gold coins (a blade or a shield turns them back at her), and a lunge
//       along a line she marks first that lifts gold from a purse. Out of coin after three fans.
//   II  Lights out. The hall goes dark; a lit brazier lights it for a while and exposes her. She
//       calls her molten grates ring by ring, and steps out of sight to come back behind the
//       richest hero.
//   III Settling the account. The ledger closes: what is on it (GameState.greed) buys her guards
//       and a skin of gold, each wall of gold she sends across the hall spends more of it, and
//       coins nobody takes slide back to her and heal her.
// When the Merchant falls, she doesn't: she burns, and rises as the GILDED SIN.
//
// STAGE TWO, the Gilded Sin: a demon of molten gold, the hard part. Area attacks only (rings of
// fire, a rain of molten gold where the heroes stand or are going, a beam that sweeps the hall,
// a pull into a slam, novas of coin, her grates), and a mind (Mind, below) that learns which of
// them hurt this party: every use is scored by the damage it did against the damage it took
// meanwhile, the better versions of each attack breed, and the attack it picks is weighed by
// what has worked and by what the heroes are doing (bunched up, spread out, standing still,
// keeping away). Its three phases: Awakening, Hunger, Damnation; the last chains attacks and is
// meant to beat most parties more often than not. Dying in the throne room retries from the
// state the heroes walked in with (Director.retry, GameState.markLevelStart), against a mind
// that starts over.
class Vesper is Enemy {
    construct new(data) {
        super(data)
    }

    // Animation slots, in the order of VESPER_ANIMS in levelgen.py. The Demon_ clips are the
    // Gilded Sin's own, made by tools/animgen.py.
    static idle { 0 }
    static walk { 1 }
    static run { 2 }
    static hit { 3 }
    static death { 4 }
    static toss { 5 }
    static slash { 6 }
    static stab { 7 }
    static lunge { 8 }
    static raise { 9 }
    static cast { 10 }
    static count { 11 }
    static cheer { 12 }
    static hop { 13 }
    static interact { 14 }
    static demonHover { 15 }
    static demonSlam { 16 }
    static demonSweep { 17 }
    static demonRoar { 18 }
    static demonRise { 19 }
    static demonCast { 20 }

    // Tunables: set them on Vesper.gameobject or in the inspector.
    #!property(type = "float", default = 1500, min = 100, max = 8000, tip = "Hit points of the Merchant (stage one)")
    merchantHealth { property("merchantHealth") }
    #!property(type = "float", default = 3000, min = 100, max = 12000, tip = "Hit points of the Gilded Sin (stage two)")
    demonHealth { property("demonHealth") }
    #!property(type = "float", default = 12, min = 0, max = 80, tip = "Damage of each thrown coin")
    coinDamage { property("coinDamage") }
    #!property(type = "float", default = 18, min = 0, max = 80, tip = "Damage of her daggers")
    slashDamage { property("slashDamage") }
    #!property(type = "float", default = 14, min = 0, max = 80, tip = "Damage when her lunge runs a hero through")
    lungeDamage { property("lungeDamage") }
    #!property(type = "float", default = 20, min = 0, max = 80, tip = "Damage of a wall of gold")
    tideDamage { property("tideDamage") }
    #!property(type = "float", default = 22, min = 0, max = 80, tip = "Damage of the Gilded Sin's area attacks (before its last phase's fury)")
    demonDamage { property("demonDamage") }
    #!property(type = "float", default = 4.4, min = 1, max = 10, tip = "Running speed (m/s)")
    runSpeed { property("runSpeed") }
    #!property(type = "int", default = 10, min = 0, max = 100, tip = "Gold her lunge lifts from a purse")
    steal { property("steal") }

    maxHealth { ((_stage == 2 ? demonHealth : merchantHealth) * GameState.bossScale).round }

    // Read by the HUD (Director.drawBossBar).
    isBoss { true }
    barHeight { _stage == 2 ? 5.6 : 2.6 }
    title { _stage == 2 ? "THE GILDED SIN" : "VESPER" }
    subtitle { _stage == 2 ? ["AWAKENING", "HUNGER", "DAMNATION"][_phase - 1] : "THE MERCHANT" }
    revealed { _act != "dormant" }
    enraged { _stage == 2 && _phase == 3 }
    warded { armour > 0.05 || _act == "morph" }
    phaseMarks { _stage == 2 ? [0.6, 0.3] : [0.66, 0.33] }

    // What she is doing, and where in the fight (the console, tests).
    act { _act }
    phase { _phase }
    stage { _stage }
    mind { _mind }

    // Share of a blow her skin of gold turns aside, from what is left on the ledger.
    armour {
        if (_stage == 1) return _phase == 3 ? 0.4 * (GameState.greed / 600).clamp(0, 1) : 0
        return 0.3 * (GameState.greed / 600).clamp(0, 1)
    }

    // While a brazier burns (the Merchant's dark) she is exposed: hits land half again as hard.
    exposed { _stage == 1 && _phase >= 2 && Brazier.anyLit }

    // The Gilded Sin's fury in its last phase.
    fury { _stage == 2 && _phase == 3 ? 1.25 : 1 }

    forward { transform.rotation * Vec3.new(0, 0, 1) }

    start() {
        _stage = 1
        super.start()
        GameState.boss = this
        _daggers = [
            GameObject.load("[assets]/GameObjects/Characters/VesperDagger.gameobject"),
            GameObject.load("[assets]/GameObjects/Characters/VesperDagger.gameobject")
        ]
        _yaw = Math.degrees(forward.x.atan(forward.z))
        _baseScale = transform.scale.copy
        _phase = 1
        _pending = 0
        _next = 1.5
        _volleys = 0
        _side = 1
        _minions = []
        _vents = []
        _hazards = []
        _trials = []
        _novas = []
        _seen = {}
        _vel = {}
        _ventCool = 0
        _tideCool = 0
        _litOnce = false
        _fade = 0
        _size = 1
        _clock = 0
        _still = 0
        _hold = 0
        _last = null
        _chain = 0
        animator.blendTime = 0.2
        enter("dormant")
    }

    enter(act) { enter(act, null) }
    enter(act, data) {
        _act = act
        _t = 0
        _done = false
        _struck = false
        if (Online.isHost) rpc("netAct_", [act, _phase, _stage, data])
    }

    // --- Online, on a client: the host runs the fight; this follows its acts and draws its
    // hazards (which only hurt on the host) ---

    #!rpc(replay = true)
    netAct_(act, phase, stage, data) {
        _act = act
        _phase = phase
        _stage = stage
        _t = 0
        _done = false
        _struck = false
        if (act == "vents") callVents(0.45, 1)
        if (act == "attack" && data != null) callVents(data[0], data[1])
    }

    #!rpc
    netHazard_(kind, data) { _hazards.add(Hazard.new(kind, data)) }

    // Online, on a client: she fell, and how (for this player's achievements).
    #!rpc
    netWon_(pauper, dark) { unlockWins(pauper, dark) }

    puppetUpdate() {
        super.puppetUpdate()
        if (_gone) return
        var dt = Time.deltaTime
        _t = _t + dt
        darkness()
        updateVents(dt)
        updateHazards(dt, false)
        updateSize(dt)
        updateFade()
        if (_stage == 2) aura(dt)
        attach()
    }

    netRemove() {
        if (_gone) return
        _gone = true
        GameState.gloomOverride = null
        for (d in _daggers) d.destroy()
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
        animator.current = slot == Vesper.idle ? Vesper.walk : Vesper.idle
        play(slot, speed, false)
    }

    // --- Being hit ---

    getHit(dir, dmg) {
        if (puppet || _act == "dying" || _act == "morph" || state == EnemyState.dead) return false
        // Out of sight mid-step, nothing reaches her.
        if (_act == "vanish") return false
        if (_act == "dormant") wake()

        var share = 1
        if (_act == "recover") share = 1.5
        if (exposed) share = share * 1.5
        share = share * (1 - armour)
        if (!super.getHit(dir, Math.max(1, (dmg * share).round))) return false
        if (armour > 0.05 && Fx.rng.float() < 0.35) Fx.sparks(transform.position + Vec3.up * 1.2, Vec3.new(-dir.x, 0.3, -dir.z))
        if (health <= 0) {
            if (_stage == 1) {
                // The Merchant doesn't fall. Something else gets up.
                health = 1
                morph()
            } else {
                die()
            }
        } else {
            var t = health / maxHealth
            var cuts = phaseMarks
            var phase = t <= cuts[1] ? 3 : (t <= cuts[0] ? 2 : 1)
            if (phase > _phase && phase > _pending) _pending = phase
        }
        return true
    }

    // The Merchant's fall is not a kill.
    onKilled() {
        if (_stage == 1) return
        super.onKilled()
    }

    wake() {
        if (_act != "dormant") return
        enter("wake")
        replay(Vesper.cheer, 1)
        Director.toast("VESPER: \"Ah. My best customers.\"")
        Sfx.at("coins", transform.position, 1, 0.7)
        Fx.gold(transform.position + Vec3.up * 1.5)
        Fx.shake(0.15)
    }

    // The Merchant burns away and the Gilded Sin rises in her place.
    morph() {
        _pending = 0
        _vents = []
        for (m in _minions) {
            if (m[0].isValid && m[0].health > 0) m[0].getHit(Vec3.new(0, 0, 1), 100000)
        }
        _minions = []
        // Her ledger stays closed; the coins still come to the demon.
        GameState.greedFrozen = true
        if (_ledger == null) _ledger = GameState.greed
        Pickup.magnet = this
        enter("morph")
        replay(Vesper.death, 0.6)
        Director.toast("VESPER: \"You think I kept it all in coin?\"")
        Sfx.at("coins", transform.position, 1, 0.4)
        Fx.hitStop(0.3)
        Fx.shake(0.4)
    }

    die() {
        state = EnemyState.dead
        enter("dying")
        replay(Vesper.death, 0.5)
        Pickup.magnet = null
        _hazards = []
        _novas = []
        _vents = []
        Sfx.at("coins", transform.position, 1, 0.5)
        Sfx.at("spell_hit", transform.position, 1, 0.4)
        Fx.hitStop(0.35)
        Fx.shake(0.6)
        var pauper = (_ledger != null ? _ledger : GameState.greed) < 100
        var dark = !_litOnce
        unlockWins(pauper, dark)
        if (Online.isHost) rpc("netWon_", [pauper, dark])
        if (_mind != null) System.print("The Gilded Sin's mind at the end: %(_mind)")
    }

    unlockWins(pauper, dark) {
        if (pauper) Achievements.unlock("ACH_PAUPER")
        if (dark) Achievements.unlock("ACH_IN_THE_DARK")
    }

    // --- Frame ---

    update() {
        if (_gone) return
        if (puppet) return super.update()
        var dt = Time.deltaTime
        _t = _t + dt
        _clock = _clock + dt
        _next = _next - dt
        _ventCool = _ventCool - dt
        _tideCool = _tideCool - dt
        darkness()
        if (exposed) _litOnce = true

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
        watchHeroes(dt)

        if (_act == "dying") {
            dying()
        } else if (_stage == 1) {
            updateMerchant(dt, player, to, dist, playerDown)
        } else {
            updateDemon(dt, player, to, dist, playerDown)
        }
        if (_gone) return

        updateVents(dt)
        updateHazards(dt, true)
        updateNovas(dt)
        updateTrials()
        if (_stage == 2) scorch(dt)
        updateMinions(dt, player)
        super.update()
        updateSize(dt)
        updateFade()
        if (_stage == 2) aura(dt)
        if (!flashing && _act != "dying") glow()
        attach()
    }

    // ===================================================================================
    // Stage one: the Merchant
    // ===================================================================================

    updateMerchant(dt, player, to, dist, playerDown) {
        var mul = [1, 1.12, 1.25][_phase - 1]

        if (_act == "dormant") {
            play(Vesper.count, 1, true)
            if (dist < 12) wake()

        } else if (_act == "wake") {
            turn(to, 3)
            if (_t > 2.2) {
                Director.toast("VESPER: \"Let's see what you've taken.\"")
                rest()
            }

        } else if (_act == "stalk") {
            if (_pending > _phase) {
                phaseUp()
            } else if (playerDown) {
                play(Vesper.idle, 1, true)
            } else {
                turn(to, 5)
                // She keeps a throw away: closes in from afar, backs off when crowded, circles
                // between.
                if (dist > 9) {
                    move = to
                    moveSpeed = runSpeed * mul
                    play(Vesper.run, 1, true)
                } else if (dist < 3.2) {
                    move = to * -1
                    moveSpeed = runSpeed * 0.8
                    play(Vesper.walk, 1.3, true)
                } else {
                    move = Vec3.new(to.z, 0, -to.x) * _side
                    moveSpeed = 2.4 * mul
                    play(Vesper.walk, 1.1, true)
                }
                if (_next <= 0) chooseMerchant(dist)
            }

        } else if (_act == "volley") {
            // The tell: gold gathering in her hand, then the throw.
            var windup = 0.8 / mul
            turn(to, 6)
            if (_t < windup && (_t * 12).floor % 2 == 0) Fx.glow(hand, Vec4.new(1, 0.85, 0.3, 1), 1)
            if (_t >= windup && !_struck) {
                _struck = true
                fan(player, [5, 7, 9][_phase - 1])
            }
            if (_t > windup + 0.5) {
                _volleys = _volleys + 1
                if (_phase == 1 && _volleys % 3 == 0) {
                    Director.toast("Vesper is out of coin. Now!")
                    open(1.8)
                } else {
                    rest()
                }
            }

        } else if (_act == "slash") {
            var at = transform.position + forward * 1.5
            if (_t < 0.3) turn(to, 6)
            if (_t < 0.6 && (_t * 10).floor % 2 == 0) Fx.glow(at + Vec3.up * 0.1, Vec4.new(1, 0.3, 0.15, 0.9), 2)
            if (_t >= 0.6 && !_struck) {
                _struck = true
                Sfx.at("swing", transform.position, 1, 1.1)
                strikeAround(at, 2.1, slashDamage, 10)
            }
            if (_t > 1.1) rest()

        } else if (_act == "aim") {
            // Marks the line of the lunge, then commits to it.
            if (_t < 0.45) {
                turn(to, 8)
                _dir = forward
            }
            play(Vesper.idle, 1, true)
            if ((_t * 10).floor % 2 == 0) {
                for (i in 1..5) Fx.glow(transform.position + _dir * (i * 1.6) + Vec3.up * 0.1, Vec4.new(1, 0.8, 0.3, 0.9), 1)
            }
            if (_t > 0.75) {
                enter("lunge")
                replay(Vesper.lunge, 1.3)
                Sfx.at("whoosh", transform.position, 1, 1.2)
                _hit = []
            }

        } else if (_act == "lunge") {
            move = _dir
            moveSpeed = 15
            if ((_t * 14).floor % 2 == 0) Fx.glow(transform.position + Vec3.up, Vec4.new(1, 0.85, 0.35, 0.8), 1)
            for (h in GameState.heroObjects) {
                if (h.health > 0 && !_hit.contains(h)) {
                    var d = h.transform.position - transform.position
                    d.y = 0
                    if (d.magnitude < 1.6) {
                        _hit.add(h)
                        rob(h)
                    }
                }
            }
            if (_t > 0.5) open(0.7)

        } else if (_act == "blink") {
            // A step back into a puff of gold, and she is gone.
            play(Vesper.hop, 1.2, false)
            if ((_t * 14).floor % 2 == 0) Fx.gold(transform.position + Vec3.up * Fx.rng.float(0.3, 1.8))
            if (_t > 0.55) {
                enter("vanish")
                Sfx.at("whoosh", transform.position, 0.8, 0.7)
            }

        } else if (_act == "vanish") {
            if (_t > 0.6) {
                // Back behind whoever carries the most.
                var mark = richest
                if (mark == null) mark = player
                if (mark != null) {
                    var behind = mark.transform.position - mark.transform.rotation * Vec3.new(0, 0, 1) * 2.4
                    transform.position = Waves.spotNear(behind)
                    face(mark.transform.position)
                    target = mark
                }
                Fx.gold(transform.position + Vec3.up)
                Sfx.at("coins", transform.position, 0.8, 1.2)
                enter("slash")
                replay(Vesper.stab, 0.9)
            }

        } else if (_act == "vents") {
            play(Vesper.cast, 1, false)
            if (_t > 1.4) rest()

        } else if (_act == "snuff") {
            if (_t > 0.6 && !_done) {
                _done = true
                raise(["rogue", "rogue", "gilded"])
            }
            if (_t > 1.6) rest()

        } else if (_act == "reckoning") {
            if (_t > 0.8 && !_done) {
                _done = true
                // What is on the ledger buys her guards, 150 a head, four at most.
                var guards = Math.min(4, (GameState.greed / 150).floor)
                var kinds = []
                for (i in 0...guards) kinds.add("gilded")
                if (kinds.count > 0) raise(kinds)
                GameState.greed = Math.max(0, GameState.greed - guards * 150)
                if (guards > 0) Director.toast("Vesper spends %(guards * 150) of your greed on her guards")
            }
            if (_t > 2) rest()

        } else if (_act == "tide") {
            turn(to, 2)
            if (_t < 1.0 && (_t * 10).floor % 2 == 0) {
                var side = Vec3.new(forward.z, 0, -forward.x)
                for (i in -4..4) Fx.glow(transform.position + forward * 1.5 + side * (i * 1.5) + Vec3.up * 0.1, Vec4.new(1, 0.75, 0.2, 0.9), 1)
            }
            if (_t >= 1.0 && !_struck) {
                _struck = true
                tide()
            }
            if (_t > 1.6) rest()

        } else if (_act == "recover") {
            play(Vesper.idle, 0.6, true)
            if (_t > _open) rest()

        } else if (_act == "morph") {
            updateMorph(dt)
        }
    }

    // Picks the Merchant's next move.
    chooseMerchant(dist) {
        var roll = Fx.rng.float()
        if (dist < 3) {
            if (roll < 0.6) return startSlash()
            if (_phase >= 2) return startBlink()
            return startAim()
        }
        if (_phase == 1) {
            if (roll < 0.62) return startVolley()
            return startAim()
        }
        if (_phase == 2) {
            if (_ventCool <= 0 && roll < 0.25) return startVents()
            if (roll < 0.6) return startVolley()
            if (roll < 0.8) return startAim()
            return startBlink()
        }
        if (_tideCool <= 0 && roll < 0.3) return startTide()
        if (roll < 0.6) return startVolley()
        if (roll < 0.8) return startBlink()
        return startAim()
    }

    startVolley() {
        enter("volley")
        replay(Vesper.toss, 1)
    }
    startSlash() {
        enter("slash")
        replay(Vesper.slash, 0.9)
    }
    startAim() { enter("aim") }
    startBlink() {
        enter("blink")
        replay(Vesper.hop, 1.2)
        Sfx.at("swing", transform.position, 0.6, 1.3)
    }
    startVents() {
        _ventCool = 8
        enter("vents")
        replay(Vesper.cast, 1)
        Director.toast("The grates glow...")
        callVents(0.45, 1)
    }
    startTide() {
        _tideCool = 9
        enter("tide")
        replay(Vesper.cast, 1)
        Sfx.at("spell_cast", transform.position, 1, 0.6)
    }

    phaseUp() {
        _phase = _pending
        if (_phase == 2) {
            enter("snuff")
            replay(Vesper.raise, 0.9)
            Director.toast("VESPER: \"Let's put out the lights.\" Light the braziers!")
            Sfx.at("whoosh", transform.position, 1, 0.5)
            Fx.shake(0.2)
        } else {
            // The ledger closes: nothing picked up from here on counts, and what is on it is
            // spent against them.
            _ledger = GameState.greed
            GameState.greedFrozen = true
            Pickup.magnet = this
            enter("reckoning")
            replay(Vesper.cheer, 1)
            Director.toast("VESPER: \"Let's settle your account.\" (%(_ledger) greed on the ledger)")
            Sfx.at("coins", transform.position, 1, 0.5)
            Fx.shake(0.3)
        }
    }

    // Back to circling after a pause that shortens as she weakens.
    rest() {
        enter("stalk")
        _next = Fx.rng.float(1.0, 1.8) * [1, 0.85, 0.7][_phase - 1]
        _side = Fx.rng.float() < 0.5 ? -1 : 1
    }

    // Left open after a lunge or an empty purse: hits land harder for a moment.
    open(seconds) {
        enter("recover")
        _open = seconds
        Fx.number(transform.position + Vec3.up * 2.8, "open!", Vec3.new(1, 0.85, 0.4))
    }

    // The lunge runs a hero through and lifts gold from their purse, which spills behind her.
    rob(h) {
        var side = Vec3.new(_dir.z, 0, -_dir.x)
        var d = h.transform.position - transform.position
        if (Vec3.dot(side, d) < 0) side = side * -1
        if (!h.getHit(_dir, lungeDamage)) return
        h.controller.applyImpulse(side * 10 + _dir * 4)
        Sfx.at("hit", h.transform.position, 1, 0.8)
        var m = GameState.memberOf(h)
        if (m == null) return
        GameState.acting = m
        var take = Math.min(steal, GameState.gold)
        GameState.gold = GameState.gold - take
        GameState.acting = null
        if (take <= 0) return
        Fx.number(h.transform.position + Vec3.up * 2.2, "-%(take) gold", Vec3.new(1, 0.75, 0.3))
        Director.toast(GameState.coop ? "Vesper lifts %(take) gold from %(m)" : "Vesper lifts %(take) gold from your purse")
        var coins = (take / 5).floor
        if (coins > 0) Pickup.burst(transform.position - _dir * 1.2 + Vec3.up, transform.position.y, coins, 0)
    }

    // The hero carrying the most gold, standing.
    richest {
        var best = null
        var most = -1
        for (m in GameState.party) {
            if (m.standing && m.gold > most) {
                most = m.gold
                best = m.obj
            }
        }
        return best
    }

    // Where her coins leave from: her throwing hand.
    hand { transform.position + Vec3.up * 1.4 + transform.rotation * Vec3.new(-0.35, 0, 0.45) }

    // A fan of gold coins at a hero: a blade or a shield turns them back at her.
    fan(player, n) {
        var origin = transform.position + Vec3.up * 1.3 + forward * 0.6
        var aim = forward
        if (player != null) {
            aim = player.transform.position + Vec3.up * 1.0 - origin
            aim.y = 0
        }
        Sfx.at("coins", origin, 1, 1.3)
        Sfx.at("whoosh", origin, 0.7, 1.4)
        for (i in 0...n) {
            var a = (i - (n - 1) / 2) * 12
            coin(origin, (Quat.euler(0, a, 0) * aim).normalized, 11, coinDamage, 0.65)
        }
    }

    coin(origin, dir, speed, damage, scale) {
        var c = GameObject.load("[assets]/GameObjects/Skeletons/Spell.gameobject")
        c.transform.position = origin
        c.transform.scale = c.transform.scale * scale
        c.target = Player
        c.owner = this
        c.direction = dir
        c.speed = speed
        c.damage = damage
        c.coreColor = Vec4.new(1, 0.85, 0.35, 1)
        c.rimColor = Vec4.new(1, 0.55, 0.1, 1)
        Online.shot(c, "[assets]/GameObjects/Skeletons/Spell.gameobject")
    }

    // A wall of gold across the hall, with one gap in it: no blade turns it back, but a dodge
    // gets through, and so does the gap. Each one spends from the ledger.
    tide() {
        var fwd = forward
        var side = Vec3.new(fwd.z, 0, -fwd.x)
        var origin = transform.position + fwd * 1.5 + Vec3.up * 0.9
        var walls = CollisionFlags.default | CollisionFlags.Static
        var left = 26
        var right = 26
        var hl = Physics.rayCast(origin, side * -1, 26, walls, walls)
        if (hl.hasHit) left = (hl.point - origin).magnitude - 0.6
        var hr = Physics.rayCast(origin, side, 26, walls, walls)
        if (hr.hasHit) right = (hr.point - origin).magnitude - 0.6
        var gap = Fx.rng.float(-left + 2.5, Math.max(-left + 2.6, right - 2.5))
        var x = -left
        var n = 0
        while (x <= right && n < 48) {
            if ((x - gap).abs > 2.2) {
                var wave = GameObject.load("[assets]/GameObjects/Skeletons/Spell.gameobject")
                wave.transform.position = origin + side * x
                wave.transform.scale = wave.transform.scale * 0.9
                wave.target = Player
                wave.owner = this
                wave.direction = fwd
                wave.speed = 6.5
                wave.lifetime = 5
                wave.damage = tideDamage
                wave.reflectable = false
                wave.coreColor = Vec4.new(1, 0.7, 0.15, 1)
                wave.rimColor = Vec4.new(1, 0.9, 0.5, 1)
                Online.shot(wave, "[assets]/GameObjects/Skeletons/Spell.gameobject")
                n = n + 1
            }
            x = x + 1.3
        }
        Fx.shake(0.25)
        Sfx.at("whoosh", origin, 1, 0.5)
        Sfx.at("coins", origin, 1, 0.6)
        GameState.greed = Math.max(0, GameState.greed - 75)
    }

    // ===================================================================================
    // The morph
    // ===================================================================================

    static morphTime { 4.6 }

    updateMorph(dt) {
        // She falls into molten gold, and something three times her size climbs out of it.
        if ((_t * 20).floor % 2 == 0) {
            var a = Fx.rng.float(0, Num.pi * 2)
            var r = Fx.rng.float(0.3, 2.5)
            Fx.flame(transform.position + Vec3.new(a.cos * r, Fx.rng.float(0, 2.5) * _size, a.sin * r))
        }
        if (_t > 1.4 && !_done) {
            _done = true
            replay(Vesper.demonRise, 1)
            Fx.bigDust(transform.position, 50)
            Fx.gold(transform.position + Vec3.up * 2)
            Sfx.at("spell_cast", transform.position, 1, 0.3)
            Sfx.at("bones", transform.position, 1, 0.3)
        }
        Fx.shake(0.04)
        if (_t > Vesper.morphTime && !_struck) {
            _struck = true
            _stage = 2
            _phase = 1
            _pending = 0
            _mind = Mind.new()
            health = maxHealth
            Fx.hitStop(0.2)
            Fx.shake(0.6)
            Sfx.at("spell_hit", transform.position, 1, 0.3)
            Director.toast("THE GILDED SIN AWAKENS")
            // Throws the heroes back from where it rises.
            for (h in GameState.heroObjects) {
                var d = h.transform.position - transform.position
                d.y = 0
                if (h.health > 0 && d.magnitude < 6) h.controller.applyImpulse((d.magnitude > 0.01 ? d.normalized : forward) * 14)
            }
            enter("roar")
            replay(Vesper.demonRoar, 1)
        }
    }

    // ===================================================================================
    // Stage two: the Gilded Sin
    // ===================================================================================

    static demonScale { 2.6 }

    updateDemon(dt, player, to, dist, playerDown) {
        if (_act == "hover") {
            if (_pending > _phase) return demonPhaseUp()
            play(Vesper.demonHover, 1, true)
            turn(to, 1.5)
            // It drifts after the heroes' middle, slowly, and never far.
            var mid = heroesMiddle
            if (mid != null) {
                var d = mid - transform.position
                d.y = 0
                if (d.magnitude > 9) {
                    move = d.normalized
                    moveSpeed = 1.8
                }
            }
            if (_next <= 0 && !playerDown) chooseDemon()

        } else if (_act == "attack") {
            // Channelling the attack it picked; the hazards play out on their own.
            turn(to, 1)
            if (_t > _hold) {
                // In its last phase it chains attacks.
                if (_chain > 0) {
                    _chain = _chain - 1
                    enter("hover")
                    _next = 0.35
                } else {
                    hover()
                }
            }

        } else if (_act == "roar") {
            if (_t > 0.6 && !_done) {
                _done = true
                if (_phase == 2) raise(["gilded", "gilded"])
                if (_phase == 3) raise(["gilded", "rogue", "rogue"])
            }
            if (_t > 1.8) hover()
        }
    }

    hover() {
        enter("hover")
        var pause = [[1.6, 2.4], [1.1, 1.8], [0.6, 1.1]][_phase - 1]
        _next = Fx.rng.float(pause[0], pause[1])
    }

    demonPhaseUp() {
        _phase = _pending
        enter("roar")
        replay(Vesper.demonRoar, 1)
        Fx.shake(0.4)
        Sfx.at("spell_cast", transform.position, 1, 0.3)
        Director.toast(_phase == 2 ? "THE GILDED SIN HUNGERS" : "DAMNATION. It knows you now")
    }

    // The heroes standing, and their middle.
    standing { GameState.heroObjects.where {|h| h.isValid && h.health > 0 && !h.isDown }.toList }
    heroesMiddle {
        var hs = standing
        if (hs.count == 0) return null
        var sum = Vec3.new(0, 0, 0)
        for (h in hs) sum = sum + h.transform.position
        return sum / hs.count
    }

    // A key for a hero in maps (its party slot).
    static key(h) {
        var m = GameState.memberOf(h)
        return m != null ? m.slot : -1
    }

    // Where a hero is going (m/s, flat), as watched from frame to frame.
    velocityOf(h) {
        var v = _vel[Vesper.key(h)]
        return v != null ? v : Vec3.new(0, 0, 0)
    }

    // What the heroes are doing, for the mind: how fast each moves, and how still they stand
    // (0 to 1, smoothed).
    watchHeroes(dt) {
        if (dt <= 0) return
        var hs = standing
        var speed = 0
        for (h in hs) {
            var k = Vesper.key(h)
            var now = h.transform.position
            var was = _seen[k]
            if (was != null) {
                var v = (now - was) / dt
                v.y = 0
                // A teleport (respawn, revive) is not running.
                if (v.magnitude > 30) v = Vec3.new(0, 0, 0)
                var old = _vel[k]
                _vel[k] = old == null ? v : old + (v - old) * Math.min(1, dt * 8)
                speed = speed + _vel[k].magnitude
            }
            _seen[k] = now.copy
        }
        var avg = hs.count > 0 ? speed / hs.count : 0
        var still = avg < 1 ? 1 : 0
        _still = _still + (still - _still) * Math.min(1, dt * 0.8)
    }

    // The situation, as the mind sees it: [mean distance to it, spread of the party, stillness].
    situation {
        var hs = standing
        if (hs.count == 0) return [10, 0, 0]
        var sum = 0
        for (h in hs) {
            var d = h.transform.position - transform.position
            d.y = 0
            sum = sum + d.magnitude
        }
        var spread = 0
        for (a in hs) {
            for (b in hs) {
                var d = a.transform.position - b.transform.position
                d.y = 0
                spread = Math.max(spread, d.magnitude)
            }
        }
        return [sum / hs.count, spread, _still]
    }

    // Which attacks each phase knows.
    moves {
        if (_phase == 1) return ["ring", "rain", "nova"]
        return ["ring", "rain", "nova", "sweep", "pull", "grates"]
    }

    chooseDemon() {
        var move = _mind.choose(moves, situation, _last)
        var gene = _mind.pick(move)
        _last = move
        if (_phase == 3 && _chain == 0) _chain = Fx.rng.float() < 0.55 ? (Fx.rng.float() < 0.35 ? 2 : 1) : 0
        perform(gene)
        startTrial(gene)
    }

    // Uses an attack as one of its versions (a Gene) says.
    perform(gene) {
        var p = gene.params
        var dmg = (demonDamage * fury).round
        var at = transform.position
        if (gene.move == "grates") {
            replay(Vesper.demonCast, 1)
            enter("attack", [p["gap"], p["outward"]])
            callVents(p["gap"], p["outward"])
            _hold = 1.2
            return
        }
        enter("attack")
        if (gene.move == "ring") {
            replay(Vesper.demonSlam, 1)
            var n = p["count"].round
            for (i in 0...n) {
                hazard("ring", [at.x, at.y, at.z, p["speed"], p["width"], p["delay"] + i * p["gap"], dmg])
            }
            _hold = p["delay"] + (n - 1) * p["gap"] + 0.6
            Sfx.at("whoosh", at, 1, 0.4)
        } else if (gene.move == "rain") {
            replay(Vesper.demonCast, 1)
            var n = p["count"].round
            var hs = standing
            for (i in 0...n) {
                var spot = at
                if (hs.count > 0) {
                    var h = hs[i % hs.count]
                    spot = h.transform.position
                    if (i >= hs.count) {
                        var a = Fx.rng.float(0, Num.pi * 2)
                        var r = Fx.rng.float(1, p["spread"] + 1)
                        spot = spot + Vec3.new(a.cos * r, 0, a.sin * r)
                    }
                    // Where they are going, as far ahead as this version leads its aim.
                    spot = spot + velocityOf(h) * p["lead"]
                }
                hazard("rain", [spot.x, at.y, spot.z, p["radius"], p["delay"] + i * 0.12, (dmg * 1.2).round])
            }
            _hold = p["delay"] + 0.4
            Sfx.at("spell_cast", at, 1, 0.5)
        } else if (gene.move == "nova") {
            replay(Vesper.demonSlam, 1.2)
            var waves = p["waves"].round
            for (w in 0...waves) _novas.add([0.75 + w * 0.45, p["count"].round, p["speed"], p["twist"] * w])
            // The tell: gold gathering in it.
            hazard("charge", [at.x, at.y, at.z, 0.75])
            _hold = 0.75 + waves * 0.45
        } else if (gene.move == "sweep") {
            replay(Vesper.demonSweep, 1)
            var mid = heroesMiddle
            var yaw = _yaw
            if (mid != null) {
                var d = mid - at
                yaw = Math.degrees(d.x.atan(d.z))
            }
            // It starts off to one side of them, and sweeps through.
            var dir = Fx.rng.float() < 0.5 ? -1 : 1
            var start = yaw - dir * 50
            hazard("sweep", [at.x, at.y, at.z, start, p["arc"], p["speed"] * dir, p["length"], p["delay"], (dmg * 0.7).round])
            _hold = p["delay"] + p["arc"] / p["speed"]
            Sfx.at("whoosh", at, 1, 0.3)
        } else if (gene.move == "pull") {
            replay(Vesper.demonRoar, 0.8)
            hazard("pull", [at.x, at.y, at.z, p["strength"], p["time"], p["radius"], (dmg * 1.4).round])
            _hold = p["time"] + 0.5
            Sfx.at("spell_cast", at, 1, 0.35)
        }
    }

    // From its Hunger on, its body burns: a hero who stands against it is scorched and thrown
    // back every so often (so it can't just be hacked at from up close).
    static scorchReach { 3.4 }
    scorch(dt) {
        if (_phase < 2 || _act == "dying") return
        _scorchT = (_scorchT == null ? 0 : _scorchT) - dt
        if (_scorchT > 0) return
        _scorchT = _phase == 3 ? 0.6 : 0.8
        for (h in standing) {
            var d = h.transform.position - transform.position
            d.y = 0
            if (d.magnitude < Vesper.scorchReach) hurt(h, _phase == 3 ? 8 : 6, transform.position, 8)
        }
    }

    // A hazard on every machine (it only hurts on the host).
    hazard(kind, data) {
        _hazards.add(Hazard.new(kind, data))
        if (Online.isHost) rpc("netHazard_", [kind, data])
    }

    updateHazards(dt, host) {
        if (_hazards.count == 0) return
        var i = 0
        while (i < _hazards.count) {
            var h = _hazards[i]
            h.update(dt, this, host)
            if (h.done) {
                _hazards.removeAt(i)
            } else {
                i = i + 1
            }
        }
    }

    // A nova: coins out in every direction; a blade turns them back.
    updateNovas(dt) {
        var i = 0
        while (i < _novas.count) {
            var n = _novas[i]
            n[0] = n[0] - dt
            if (n[0] <= 0) {
                var origin = transform.position + Vec3.up * 1.6
                for (k in 0...n[1]) {
                    var a = k * 360 / n[1] + n[3]
                    coin(origin, Quat.euler(0, a, 0) * Vec3.new(0, 0, 1), n[2], (coinDamage * fury).round, 0.7)
                }
                Sfx.at("coins", origin, 1, 0.9)
                Fx.shake(0.1)
                _novas.removeAt(i)
            } else {
                i = i + 1
            }
        }
    }

    // Hurts a hero with one of its hazards (on the host); true if it landed.
    hurt(h, dmg, from, push) {
        if (!h.isValid || h.health <= 0) return false
        var d = h.transform.position - from
        d.y = 0
        var dir = d.magnitude > 0.01 ? d.normalized : forward
        if (!h.getHit(dir, dmg)) return false
        if (push != 0) h.controller.applyImpulse(dir * push)
        Fx.flame(h.transform.position + Vec3.up)
        return true
    }

    // --- Learning: each use of an attack is a trial, scored once it has played out ---

    startTrial(gene) {
        _trials.add([gene, _clock + _hold + 1.5, heroHealth, health])
    }

    heroHealth {
        var sum = 0
        for (h in GameState.heroObjects) sum = sum + Math.max(0, h.health)
        return sum
    }

    updateTrials() {
        if (_mind == null || _act == "dying") return
        var i = 0
        while (i < _trials.count) {
            var tr = _trials[i]
            if (_clock >= tr[1]) {
                // Damage done to the heroes meanwhile, against what it took.
                var dealt = Math.max(0, tr[2] - heroHealth)
                var taken = Math.max(0, tr[3] - health)
                var learnt = _mind.learn(tr[0], dealt - taken * 0.25)
                if (learnt && _clock - (_toldAt == null ? -100 : _toldAt) > 20) {
                    _toldAt = _clock
                    Director.toast("The Gilded Sin learns from you...")
                }
                _trials.removeAt(i)
            } else {
                i = i + 1
            }
        }
    }

    // ===================================================================================
    // Shared
    // ===================================================================================

    // A coin she drew back to her (Pickup.magnet): it heals her.
    swallow(coin) {
        if (_act == "dying" || _act == "morph" || health <= 0) return
        var heal = Math.min(_stage == 2 ? 20 : 15, maxHealth - health)
        if (heal <= 0) return
        health = health + heal
        Fx.number(transform.position + Vec3.up * (2.4 * _size), "+%(heal)", Vec3.new(1, 0.85, 0.3))
        Fx.gold(transform.position + Vec3.up)
        Sfx.at("coins", transform.position, 0.5, 1.4)
    }

    // Hurts the heroes within reach of a point, and throws them back.
    strikeAround(at, reach, damage, push) {
        for (h in GameState.heroObjects) {
            if (h.health > 0) {
                var d = h.transform.position - at
                d.y = 0
                if (d.magnitude <= reach) {
                    var dir = d.magnitude > 0.01 ? d.normalized : forward
                    if (h.getHit(dir, damage)) {
                        h.controller.applyImpulse(dir * push)
                        Fx.sparks(h.transform.position + Vec3.up, dir)
                    }
                }
            }
        }
    }

    // Her molten grates fire in rings out from where she stands, or in toward her (on every
    // machine, from the same act).
    callVents(gap, outward) {
        _vents = []
        var far = 0
        var list = []
        for (v in GameState.find("MoltenVent")) {
            if (v.isValid && !v.cycling) {
                var d = v.transform.position - transform.position
                d.y = 0
                var ring = (d.magnitude / 6).floor
                far = Math.max(far, ring)
                list.add([v, ring])
            }
        }
        for (e in list) {
            var ring = outward >= 0.5 ? e[1] : far - e[1]
            _vents.add([e[0], 0.1 + ring * gap])
        }
    }

    updateVents(dt) {
        if (_vents == null || _vents.count == 0) return
        var i = 0
        while (i < _vents.count) {
            var v = _vents[i]
            v[1] = v[1] - dt
            if (v[1] <= 0) {
                if (v[0].isValid) v[0].burst()
                _vents.removeAt(i)
            } else {
                i = i + 1
            }
        }
    }

    // How dark her hall is: lit until the Merchant snuffs it, then dark but for a burning
    // brazier; the Gilded Sin lights it red with its own fire. The light comes back when it falls.
    darkness() {
        if (_act == "dying" || _gone || (_stage == 1 && _phase < 2 && _act != "morph")) {
            GameState.gloomOverride = null
            return
        }
        if (_stage == 2 || _act == "morph") {
            GameState.gloomOverride = 0.45
            return
        }
        GameState.gloomOverride = Brazier.anyLit ? 0.15 : (GameState.coop ? 0.72 : 0.86)
    }

    // The Gilded Sin is far bigger than her; it grows out of her during the morph.
    updateSize(dt) {
        var want = _stage == 2 ? Vesper.demonScale : 1
        if (_act == "morph" && _t > 1.4) want = Math.lerp(1, Vesper.demonScale, ((_t - 1.4) / (Vesper.morphTime - 1.6)).clamp(0, 1))
        if ((_size - want).abs > 0.001) {
            _size = want
            transform.scale = _baseScale * _size
        }
    }

    // Flames lick off the Gilded Sin.
    aura(dt) {
        _auraT = (_auraT == null ? 0 : _auraT) - dt
        if (_auraT > 0) return
        _auraT = 0.06 / Fx.particleScale
        var a = Fx.rng.float(0, Num.pi * 2)
        var r = Fx.rng.float(0.3, 1.2) * _size * 0.6
        Fx.flame(transform.position + Vec3.new(a.cos * r, Fx.rng.float(0.5, 2) * _size, a.sin * r))
        // From its Hunger on, the floor it burns (scorch) glows around it.
        if (_phase >= 2 && _act != "dying") {
            var g = Fx.rng.float(0, Num.pi * 2)
            Fx.glow(transform.position + Vec3.new(g.cos * Vesper.scorchReach, 0.15, g.sin * Vesper.scorchReach), Vec4.new(1, 0.35, 0.1, 0.9), 1)
        }
    }

    // Vanished, she fades out and back (and so do her daggers).
    updateFade() {
        var want = _act == "vanish" ? 1 : 0
        if (_act == "dying") want = ((_t - 2.5) / 1.5).clamp(0, 1)
        _fade = _act == "dying" ? want : Math.damp(_fade, want, 14, Time.deltaTime)
        meshRenderer.setFloat("Dissolve", _fade)
        for (d in _daggers) d.meshRenderer.setFloat("Dissolve", _fade)
    }

    // A gold sheen while her skin of gold holds, a white one while a brazier exposes her, and
    // the Gilded Sin burns.
    glow() {
        if (_stage == 2 || (_act == "morph" && _t > 1.4)) {
            meshRenderer.highlight = Vec4.new(1, 0.45, 0.1, 0.3 + (Time.time * 4).sin * 0.08)
        } else if (exposed) {
            meshRenderer.highlight = Vec4.new(1, 0.95, 0.8, 0.18 + (Time.time * 6).sin * 0.06)
        } else if (armour > 0.05) {
            meshRenderer.highlight = Vec4.new(1, 0.78, 0.25, 0.1 + armour * 0.5)
        } else {
            meshRenderer.highlight = Vec4.new(0, 0, 0, 0)
        }
    }

    // Turns towards a flat direction at a rate.
    turn(dir, rate) {
        var want = Math.degrees(dir.x.atan(dir.z))
        _yaw = _yaw + (Math.mod(want - _yaw + 180, 360) - 180) * Math.min(1, rate * Time.deltaTime)
        transform.rotation = Quat.euler(0, _yaw, 0)
    }

    face(pos) {
        var d = pos - transform.position
        d.y = 0
        if (d.magnitude < 0.01) return
        _yaw = Math.degrees(d.x.atan(d.z))
        transform.rotation = Quat.euler(0, _yaw, 0)
    }

    // --- Her guards ---

    raise(kinds) {
        for (k in kinds) {
            var path = "[assets]/GameObjects/Skeletons/%(Waves.files[k]).gameobject"
            var pos = Waves.spotNear(transform.position)
            var obj = GameObject.load(path)
            Online.spawned(obj, path)
            obj.transform.position = pos
            _minions.add([obj, 0])
            Fx.bigDust(pos, 14)
            Fx.gold(pos + Vec3.up)
            Sfx.at("coins", pos, 0.8, 0.8)
        }
    }

    // New guards come up already hunting.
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
            Director.toast("VESPER: \"Name your price.\"")
            for (m in _minions) {
                if (m[0].isValid && m[0].health > 0) m[0].getHit(Vec3.new(0, 0, 1), 100000)
            }
        }
        if (_t > 1.2 && !_paid) {
            _paid = true
            Fx.bigDust(transform.position, 40)
            Fx.shake(0.3)
            Pickup.burst(transform.position + Vec3.up * 1.5, transform.position.y, 40, 2)
        }
        if (_t > 4.2 && !_gone) {
            _gone = true
            GameState.gloomOverride = null
            Director.toast("The ledger is closed. Claim the hoard")
            for (d in _daggers) d.destroy()
            onRemoved()
            destroy()
        }
    }

    // Keeps a dagger in each hand.
    attach() {
        if (_gone) return
        _daggers[0].transform.matrix = transform.matrix * animator.getBoneMatrix("Knife")
        _daggers[1].transform.matrix = transform.matrix * animator.getBoneMatrix("Knife_Offhand")
    }
}

// One of the Gilded Sin's area attacks while it plays out. Made on every machine from the same
// data, so each draws it the same; only the host's hurts.
class Hazard {
    construct new(kind, data) {
        _kind = kind
        _d = data
        _t = 0
        _fx = 0
        _done = false
        _hit = {}
        _center = Vec3.new(data[0], data[1], data[2])
    }

    done { _done }

    update(dt, boss, host) {
        _t = _t + dt
        _fx = _fx - dt
        var draw = _fx <= 0
        if (draw) _fx = 0.045 / Fx.particleScale
        if (_kind == "ring") return ring(boss, host, draw)
        if (_kind == "rain") return rain(boss, host, draw)
        if (_kind == "sweep") return sweep(boss, host, draw)
        if (_kind == "pull") return pull(boss, host, draw, dt)
        if (_kind == "charge") return charge(draw)
        _done = true
    }

    // A circle of glows on the floor.
    circle(r, n, c) {
        for (i in 0...n) {
            var a = i * Num.pi * 2 / n + _t
            Fx.glow(_center + Vec3.new(a.cos * r, 0.15, a.sin * r), c, 1)
        }
    }

    // A ring of fire out from the Gilded Sin: dodge through it, or be out of its reach.
    ring(boss, host, draw) {
        var speed = _d[3]
        var width = _d[4]
        var delay = _d[5]
        if (_t < delay) {
            if (draw) circle(1.2 + (_t * 8).sin * 0.3, 10, Vec4.new(1, 0.4, 0.1, 1))
            return
        }
        var r = (_t - delay) * speed
        if (r > 34) {
            _done = true
            return
        }
        if (draw) circle(r, Math.min(48, (r * 1.6).floor + 10), Vec4.new(1, 0.55, 0.15, 1))
        if (draw && Fx.rng.float() < 0.5) {
            var a = Fx.rng.float(0, Num.pi * 2)
            Fx.flame(_center + Vec3.new(a.cos * r, 0.3, a.sin * r))
        }
        if (!host) return
        for (h in GameState.heroObjects) {
            var k = Vesper.key(h)
            if (!_hit.containsKey(k)) {
                var d = h.transform.position - _center
                var y = d.y
                d.y = 0
                if ((d.magnitude - r).abs < width * 0.5 && y.abs < 2) {
                    _hit[k] = true
                    boss.hurt(h, _d[6], _center, 9)
                }
            }
        }
    }

    // Molten gold falls where a circle marks: out of it before it lands.
    rain(boss, host, draw) {
        var radius = _d[3]
        var delay = _d[4]
        if (_t < delay) {
            if (draw) {
                circle(radius, 14, Vec4.new(1, 0.35, 0.1, 1))
                circle(radius * (1 - _t / delay), 8, Vec4.new(1, 0.8, 0.3, 1))
            }
            return
        }
        _done = true
        for (i in 0...6) Fx.flame(_center + Vec3.new(Fx.rng.float(-radius, radius) * 0.6, Fx.rng.float(0.2, 1.4), Fx.rng.float(-radius, radius) * 0.6))
        Fx.gold(_center + Vec3.up)
        Fx.bigDust(_center, 10)
        Sfx.at("spell_hit", _center, 0.9, 0.6)
        Fx.shake(0.08)
        if (!host) return
        for (h in GameState.heroObjects) {
            var d = h.transform.position - _center
            var y = d.y
            d.y = 0
            if (d.magnitude <= radius && y.abs < 2.5) boss.hurt(h, _d[5], _center, 7)
        }
    }

    // A beam of fire that sweeps round the Gilded Sin: through it with a dodge, or stay ahead.
    sweep(boss, host, draw) {
        var start = _d[3]
        var arc = _d[4]
        var speed = _d[5]
        var length = _d[6]
        var delay = _d[7]
        var yaw = start
        if (_t >= delay) yaw = start + speed * (_t - delay)
        if ((yaw - start).abs > arc) {
            _done = true
            return
        }
        var dir = Quat.euler(0, yaw, 0) * Vec3.new(0, 0, 1)
        if (draw) {
            var n = (length / 1.4).floor
            for (i in 1..n) {
                var p = _center + dir * (i * 1.4) + Vec3.up * 0.2
                if (_t < delay) {
                    Fx.glow(p, Vec4.new(1, 0.35, 0.1, 1), 1)
                } else {
                    Fx.flame(p)
                }
            }
        }
        if (!host || _t < delay) return
        for (h in GameState.heroObjects) {
            var d = h.transform.position - _center
            d.y = 0
            var along = Vec3.dot(d, dir)
            var side = (d - dir * along).magnitude
            var k = Vesper.key(h)
            if (along > 0.5 && along < length && side < 1.1 && (!_hit.containsKey(k) || _t - _hit[k] > 0.6)) {
                _hit[k] = _t
                boss.hurt(h, _d[8], _center, 6)
            }
        }
    }

    // Everything is dragged in toward it, then it slams the floor.
    pull(boss, host, draw, dt) {
        var strength = _d[3]
        var time = _d[4]
        var radius = _d[5]
        if (_t < time) {
            if (draw) {
                circle(radius, 16, Vec4.new(1, 0.3, 0.1, 1))
                circle(radius + 6 * (1 - _t / time), 12, Vec4.new(0.9, 0.6, 0.2, 0.7))
            }
            if (host) {
                for (h in GameState.heroObjects) {
                    var d = _center - h.transform.position
                    d.y = 0
                    var m = d.magnitude
                    if (h.health > 0 && m > 1 && m < 20) h.controller.applyImpulse(d / m * strength * dt * 4)
                }
            }
            return
        }
        _done = true
        Fx.bigDust(_center, 50)
        Fx.shake(0.5)
        Sfx.at("block", _center, 1, 0.4)
        Sfx.at("spell_hit", _center, 1, 0.4)
        for (i in 0...10) {
            var a = i * Num.pi / 5
            Fx.flame(_center + Vec3.new(a.cos * radius * 0.7, 0.4, a.sin * radius * 0.7))
        }
        if (!host) return
        for (h in GameState.heroObjects) {
            var d = h.transform.position - _center
            d.y = 0
            if (d.magnitude <= radius) boss.hurt(h, _d[6], _center, 16)
        }
    }

    // Gold gathering before a nova.
    charge(draw) {
        if (_t > _d[3]) {
            _done = true
            return
        }
        if (draw) {
            var a = Fx.rng.float(0, Num.pi * 2)
            Fx.glow(_center + Vec3.new(a.cos * 2.5, Fx.rng.float(1, 4), a.sin * 2.5), Vec4.new(1, 0.85, 0.3, 1), 2)
        }
    }
}

// One version of one of the Gilded Sin's attacks: its numbers, and how well it has done.
class Gene {
    construct new(move, params) {
        _move = move
        _params = params
        _fit = 0
        _uses = 0
    }

    move { _move }
    params { _params }
    fit { _fit }
    uses { _uses }

    // Scored after a use: a running average that leans on what happened lately.
    score(v) {
        _fit = _uses == 0 ? v : _fit * 0.6 + v * 0.4
        _uses = _uses + 1
    }

    toString { "%(_move) fit %((_fit * 10).round / 10) x%(_uses)" }
}

// The Gilded Sin's mind: a small population of versions of each attack, bred in the fight.
//
// Each attack has five versions (Genes): its plain one and four at random within its bounds.
// A version not tried yet is tried first; after that the best is used most of the time. Once
// every version of an attack has been scored, the worst is replaced by a child of the best two,
// each number taken from one parent and nudged a little (mutation). Which attack it uses is a
// weighted draw: what its versions have scored (damage dealt to the heroes, less a quarter of
// what it took meanwhile), times how well it suits what the heroes are doing now, and less of the
// one it just used. All its numbers stay inside bounds that keep every attack readable: no
// warning shorter than 0.6 s.
class Mind {
    static bounds {
        if (__bounds == null) __bounds = {
            "ring": {"count": [1, 3], "speed": [6, 13], "width": [1.2, 2.4], "delay": [0.6, 1.2], "gap": [0.6, 1.4]},
            "rain": {"count": [3, 8], "radius": [2, 3.4], "delay": [0.8, 1.5], "lead": [0, 1.2], "spread": [0, 4]},
            "nova": {"count": [12, 26], "speed": [7, 12], "waves": [1, 3], "twist": [0, 15]},
            "sweep": {"arc": [120, 330], "speed": [70, 140], "length": [9, 16], "delay": [0.7, 1.3]},
            "pull": {"strength": [3, 9], "time": [1.0, 1.8], "radius": [3.5, 6]},
            "grates": {"gap": [0.25, 0.55], "outward": [0, 1]}
        }
        return __bounds
    }

    construct new() {
        _pops = {}
        _best = {}
        for (move in Mind.bounds.keys) {
            var pop = [Gene.new(move, middle(move))]
            for (i in 0...4) pop.add(Gene.new(move, random(move)))
            _pops[move] = pop
        }
    }

    middle(move) {
        var p = {}
        var b = Mind.bounds[move]
        for (k in b.keys) p[k] = (b[k][0] + b[k][1]) / 2
        return p
    }

    random(move) {
        var p = {}
        var b = Mind.bounds[move]
        for (k in b.keys) p[k] = Fx.rng.float(b[k][0], b[k][1])
        return p
    }

    // The versions of an attack (tests, the console).
    versions(move) { _pops[move] }

    // How well an attack has done so far (its tried versions' average; 10 if none is).
    value(move) {
        var sum = 0
        var n = 0
        for (g in _pops[move]) {
            if (g.uses > 0) {
                sum = sum + g.fit
                n = n + 1
            }
        }
        return n > 0 ? sum / n : 10
    }

    // How well an attack suits the heroes now: situation is [mean distance, party spread,
    // stillness 0..1].
    suits(move, situation) {
        var d = situation[0]
        var spread = situation[1]
        var still = situation[2]
        if (move == "ring") return d < 7 ? 1.6 : 0.7
        if (move == "pull") return d > 8 ? 1.8 : 0.6
        if (move == "rain") return 0.8 + still
        if (move == "nova") return d > 4 && d < 14 ? 1.2 : 0.8
        if (move == "sweep") return spread > 7 ? 1.5 : 0.9
        return 1
    }

    // Which attack, of those the phase knows.
    choose(moves, situation, last) {
        var weights = []
        var total = 0
        for (m in moves) {
            var w = (6 + Math.max(0, value(m))) * suits(m, situation) * (m == last ? 0.3 : 1)
            weights.add(w)
            total = total + w
        }
        var roll = Fx.rng.float(0, total)
        for (i in 0...moves.count) {
            roll = roll - weights[i]
            if (roll <= 0) return moves[i]
        }
        return moves[moves.count - 1]
    }

    // Which version of it.
    pick(move) {
        var pop = _pops[move]
        for (g in pop) {
            if (g.uses == 0) return g
        }
        if (Fx.rng.float() < 0.2) return pop[Fx.rng.int(0, pop.count)]
        return bestOf(pop)
    }

    bestOf(pop) {
        var best = pop[0]
        for (g in pop) {
            if (g.fit > best.fit) best = g
        }
        return best
    }

    // Scores a use, and breeds once every version has been tried. True when the attack's best
    // version has clearly improved.
    learn(gene, v) {
        gene.score(v)
        var pop = _pops[gene.move]
        // A version bred out meanwhile is no longer in the population; its score is moot.
        if (!pop.contains(gene)) return false
        if (pop.any {|g| g.uses == 0 }) return false
        var sorted = pop.toList
        // Worst first (five elements: a simple sort).
        for (i in 0...sorted.count) {
            for (j in i + 1...sorted.count) {
                if (sorted[j].fit < sorted[i].fit) {
                    var t = sorted[i]
                    sorted[i] = sorted[j]
                    sorted[j] = t
                }
            }
        }
        var worst = sorted[0]
        var a = sorted[sorted.count - 1]
        var b = sorted[sorted.count - 2]
        pop[pop.indexOf(worst)] = Gene.new(gene.move, breed(gene.move, a.params, b.params))
        var was = _best[gene.move]
        _best[gene.move] = a.fit
        System.print("The Gilded Sin bred a %(gene.move): best %(a), replaced %(worst)")
        return was != null && a.fit > was + 2 && a.fit > 8
    }

    breed(move, a, b) {
        var p = {}
        var bounds = Mind.bounds[move]
        for (k in bounds.keys) {
            var lo = bounds[k][0]
            var hi = bounds[k][1]
            var v = Fx.rng.float() < 0.5 ? a[k] : b[k]
            v = v + (hi - lo) * Fx.rng.float(-0.15, 0.15)
            p[k] = v.clamp(lo, hi)
        }
        return p
    }

    toString {
        var parts = []
        for (move in _pops.keys) parts.add("%(move) %((value(move) * 10).round / 10)")
        return parts.join(", ")
    }
}

// A brazier in Vesper's hall. Once the Merchant snuffs the light, a hero can light one: it burns
// for a few seconds, lighting the hall and exposing her, then needs a while before it lights
// again. The Gilded Sin's own fire leaves the hall too bright for them to matter.
#!components(Light)
class Brazier is Interactable {
    construct new(data) {
        super(data)
        _light = component(Light)
    }

    static burnTime { 8 }
    static coolTime { 14 }

    // Whether any brazier in the level burns.
    static anyLit { GameState.find("Brazier").any {|b| b.lit } }

    lit { _lit > 0 }
    // Only in the dark: before Vesper snuffs the hall there is nothing to light.
    canInteract { !lit && _cool <= 0 && GameState.gloomOverride != null && GameState.gloomOverride > 0.5 }
    prompt { "Light the brazier" }
    interactRadius { 2.4 }

    start() {
        super.start()
        _lit = 0
        _cool = 0
        _flicker = 0
        if (_light != null) _light.intensity = 0
    }

    interact(player) {
        light_()
        if (Online.isHost) rpc("netLit_", [])
        Director.toast("The brazier flares. Vesper is exposed!")
    }

    // Online, on a client: a hero lit it on the host.
    #!rpc
    netLit_() { light_() }

    light_() {
        _lit = Brazier.burnTime
        _cool = Brazier.coolTime
        Sfx.at("whoosh", transform.position, 1, 0.6)
        Sfx.at("spell_hit", transform.position, 0.6, 0.6)
        Fx.flame(transform.position + Vec3.up * 1.6)
        Fx.shake(0.06)
    }

    update() {
        super.update()
        var dt = Time.deltaTime
        _cool = _cool - dt
        if (_lit > 0) {
            _lit = _lit - dt
            _flicker = _flicker - dt
            if (_flicker <= 0) {
                _flicker = 0.05 / Fx.particleScale
                Fx.flame(transform.position + Vec3.new(Fx.rng.float(-0.2, 0.2), 1.7, Fx.rng.float(-0.2, 0.2)))
            }
            // Gutters out over its last second.
            var k = Math.min(_lit, 1)
            if (_light != null) _light.intensity = (9 + (Time.time * 17).sin * 0.8) * k
        } else if (_light != null && _light.intensity > 0) {
            _light.intensity = 0
        }
        if (canInteract && !focused) meshRenderer.highlight = Vec4.new(1, 0.6, 0.2, 0.08 + (Time.time * 3).sin * 0.05)
    }
}

import "director" for Director
