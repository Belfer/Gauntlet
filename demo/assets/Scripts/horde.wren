import "core" for Time
import "math" for Math, Vec3, Vec4
import "graphics" for UI
import "framework" for GameObject, Transform, Light
import "gamestate" for GameState
import "online" for Online
import "network" for Network
import "fx" for Fx, Sfx
import "director" for Director
import "enemy" for EnemyState
import "interactables" for Gate
import "waves" for Waves

// The Bone Pit, the last of the Forgotten Vaults: a challenge instead of a boss. Skeletons pour
// out of the HordeGates around the arena in waves; once the last wave falls the gate named
// "PitGate" opens onto the way out. Run from game.wren every frame, after the Director.
class Horde {
    // What each wave sends, in order (kinds as in Waves.files).
    static waves {
        return [
            ["minion", "minion", "minion", "minion", "minion", "minion"],
            ["minion", "minion", "rogue", "minion", "minion", "rogue", "minion", "minion"],
            ["rogue", "minion", "mage", "rogue", "minion", "minion", "mage", "rogue", "minion"],
            ["warrior", "rogue", "mage", "rogue", "minion", "warrior", "mage", "rogue", "minion", "mage"],
            ["warrior", "minion", "mage", "rogue", "warrior", "minion", "mage", "rogue", "minion",
             "warrior", "rogue", "mage", "minion"]
        ]
    }

    static spawnInterval { 0.7 }   // seconds between skeletons of a wave
    static breather { 6 }          // seconds between waves
    static lead { 5 }              // seconds before the first wave

    static init() {
        __gates = []
        reset()
    }

    static reset() {
        __state = "idle"
        __wave = 0
        __queue = []
        __timer = 0
        __banner = 99
        __fresh = []
        __cleared = false
        __queued = 0
        __syncClock = 0
    }

    static addGate(g) { __gates.add(g) }

    // Whether the loaded level is the pit (it has gates to spawn from).
    static active { __gates.count > 0 && GameState.inVaults }
    static cleared { __cleared }

    static update() {
        if (Online.puppet) return follow()
        var s = Director.state
        if (s == "loading" || s == "fadeOut") {
            if (__state != "idle") reset()
            __gates = __gates.where { |g| g.isValid }.toList
            return
        }
        if (!active) return

        var dt = Time.deltaTime
        if (__state == "idle" && s == "play") {
            __state = "lead"
            __timer = lead
            Director.toast("The pit seals behind you. Survive.")
        }
        if (s == "play" || s == "shop") step(dt)
        hunt()
        __queued = __queue.count
        if (Online.isHost) {
            __syncClock = __syncClock - Time.unscaledDeltaTime
            if (__syncClock <= 0) {
                __syncClock = 0.25
                Network.rpc(Horde, "sync_", [__state, __wave, __timer, __banner, __queued])
            }
        }
        if (s == "play" || s == "fadeIn" || s == "dead") draw(Time.unscaledDeltaTime)
    }

    // --- Online: a client shows the host's waves (the skeletons come as the host spawns them) ---

    static follow() {
        var s = Director.state
        if (s == "loading" || s == "fadeOut") {
            if (__state != "idle") reset()
            __gates = __gates.where { |g| g.isValid }.toList
            return
        }
        if (!active) return
        var dt = Time.deltaTime
        if (s == "play" || s == "shop") {
            __banner = __banner + dt
            if (__state == "lead" || __state == "break") __timer = Math.max(0, __timer - dt)
        }
        if (s == "play" || s == "fadeIn" || s == "dead") draw(Time.unscaledDeltaTime)
    }

    #!rpc(reliability = "unreliable")
    static sync_(state, wave, timer, banner, queued) {
        if (!active) return
        // A new wave's card starts on time even if the message before it was lost.
        if (wave != __wave || state != __state || (banner - __banner).abs > 0.3) __banner = banner
        __state = state
        __wave = wave
        __timer = timer
        __queued = queued
    }

    static step(dt) {
        __banner = __banner + dt
        if (__state == "lead" || __state == "break") {
            __timer = __timer - dt
            if (__timer <= 0) startWave()

        } else if (__state == "spawning") {
            __timer = __timer - dt
            if (__timer <= 0 && __queue.count > 0) {
                spawn(__queue.removeAt(0))
                __timer = spawnInterval
            }
            if (__queue.count == 0) __state = "fighting"

        } else if (__state == "fighting") {
            // Count only once every skeleton of the wave has risen (registered in its start()).
            var risen = __fresh.all { |e| !e.isValid || e.seekDistance != null }
            if (risen && GameState.aliveEnemies == 0) waveCleared()
        }
    }

    static startWave() {
        __wave = __wave + 1
        __queue = waves[__wave - 1].toList
        __state = "spawning"
        __timer = 0
        __banner = 0
        Fx.shake(0.15)
        Sfx.play("confirm", 0.6)
        System.print("Horde wave %(__wave)")
    }

    static waveCleared() {
        // Every player in the party is paid.
        var reward = __wave * 25
        for (m in GameState.party) m.gold = m.gold + reward
        if (__wave == waves.count) {
            __state = "done"
            __cleared = true
            __banner = 0
            Sfx.stinger("level_complete")
            Fx.shake(0.3)
            Director.toast("The horde is broken!  +%(reward) gold")
            Gate.openAll(GameState.find("PitGate"))
            return
        }
        Director.toast("Wave %(__wave) cleared  +%(reward) gold")
        // A potion after the second and fourth waves.
        if (__wave % 2 == 0) {
            for (m in GameState.party) m.potions = m.potions + 1
            Director.toast(GameState.coop ? "A potion each rolls out of the dark" : "A potion rolls out of the dark")
        }
        __state = "break"
        __timer = breather
    }

    // A skeleton climbs out of a gate: of two picked, the one farther from its nearest hero.
    static spawn(kind) {
        var a = __gates[Fx.rng.int(0, __gates.count)]
        var b = __gates[Fx.rng.int(0, __gates.count)]
        var gate = a
        var ha = GameState.nearestHero(a.transform.position)
        var hb = GameState.nearestHero(b.transform.position)
        if (ha != null && hb != null) {
            if ((b.transform.position - hb.transform.position).magnitude > (a.transform.position - ha.transform.position).magnitude) gate = b
        }
        var pos = Waves.spotNear(gate.transform.position)
        var obj = GameObject.load("[assets]/GameObjects/Skeletons/%(Waves.files[kind]).gameobject")
        Online.spawned(obj, "[assets]/GameObjects/Skeletons/%(Waves.files[kind]).gameobject")
        obj.transform.position = pos
        gate.flare()
        Fx.bigDust(pos, 8)
        Sfx.at("bones", pos, 0.6)
        __fresh.add(obj)
    }

    // Horde skeletons know where the heroes are from the moment they rise (once their own
    // start() has set them up), and never lose the scent: each goes for the nearest standing hero.
    static hunt() {
        if (!GameState.anyStanding) return
        var i = 0
        while (i < __fresh.count) {
            var e = __fresh[i]
            if (!e.isValid || e.health <= 0 || e.ally) {
                __fresh.removeAt(i)
            } else if (e.seekDistance != null) {
                e.seekDistance = 80
                if (e.target == null) {
                    e.target = GameState.nearestHero(e.transform.position)
                    if (e.state == EnemyState.idle || e.state == EnemyState.roaming) e.state = EnemyState.seeking
                }
                i = i + 1
            } else {
                i = i + 1
            }
        }
    }

    // --- Drawing ---

    static draw(dt) {
        var w = UI.width
        var a = 1
        var gold = Vec4.new(1, 0.85, 0.45, 1)
        var violet = Vec4.new(0.85, 0.6, 1, 1)

        // Wave counter, top centre.
        if (__wave > 0) {
            var text = __state == "done" ? "HORDE BROKEN" : "WAVE %(__wave) / %(waves.count)"
            var tw = UI.textWidth(text, 26) + 40
            UI.rect(w * 0.5 - tw * 0.5 - 2, 22, tw + 4, 44, Vec4.new(0.85, 0.65, 0.35, 0.35))
            UI.rect(w * 0.5 - tw * 0.5, 24, tw, 40, Vec4.new(0.03, 0.02, 0.04, 0.8))
            UI.text(text, w * 0.5, 30, 26, gold, 1)
            if (__state == "spawning" || __state == "fighting") {
                var left = GameState.aliveEnemies + __queued
                UI.text("%(left) left", w * 0.5, 72, 18, violet, 1)
            }
        }

        // Countdown before the next wave.
        if (__state == "lead" || __state == "break") {
            var n = __timer.ceil
            var label = __state == "lead" ? "The horde stirs" : "Next wave"
            UI.text(label, w * 0.5, UI.height * 0.22, 22, violet, 1)
            UI.text("%(n)", w * 0.5, UI.height * 0.22 + 28, 56, gold, 1)
        }

        // A big card as each wave begins, and when the last one falls.
        if (__banner < 2.5) {
            var k = __banner < 0.3 ? __banner / 0.3 : (__banner > 1.8 ? (2.5 - __banner) / 0.7 : 1)
            var text = __state == "done" ? "SURVIVED" : (__wave == waves.count ? "FINAL WAVE" : "WAVE %(__wave)")
            var cy = UI.height * 0.32
            UI.rect(0, cy - 16, w, 96, Vec4.new(0, 0, 0, 0.45 * k))
            UI.text(text, w * 0.5, cy, 64, Vec4.new(1, 0.88, 0.65, k), 1)
            if (__state == "done") UI.text("The way out is open", w * 0.5, cy + 70, 20, Vec4.new(violet.x, violet.y, violet.z, k), 1)
        }
    }
}

// A dark alcove the horde climbs out of; it glows brighter as each skeleton comes through.
#!components(Transform, Light)
class HordeGate is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _light = component(Light)
    }

    transform { _trx }
    light { _light }

    start() {
        _base = _light.intensity
        _glow = 0
        Horde.addGate(this)
    }

    flare() { _glow = 1 }

    update() {
        _glow = Math.max(0, _glow - Time.deltaTime * 1.5)
        _light.intensity = _base * (1 + _glow * 2.5) + (Time.time * 3).sin * 0.3
        if (Fx.rng.float() < Time.deltaTime * (2 + _glow * 20)) {
            var p = transform.position
            Fx.glow(p + Vec3.new(Fx.rng.float(-1, 1), 0.1, Fx.rng.float(-1, 1)), Vec4.new(0.9, 0.3, 0.2, 0.9), 1)
        }
    }
}
