import "random" for Random
import "core" for Time
import "math" for Math, Vec3, Vec4
import "graphics" for UI, Particles
import "audio" for Audio
import "online" for Online

// Sound effects with variants and a little pitch jitter so repeats don't sound robotic.
class Sfx {
    static init() {
        __rng = Random.new()
        __sounds = {
            "swing": ["Combat/swing_0", "Combat/swing_1", "Combat/swing_2"],
            "whoosh": ["Combat/whoosh_0", "Combat/whoosh_1", "Combat/whoosh_2"],
            "crossbow": ["Combat/crossbow"],
            "hit": ["Combat/hit_0", "Combat/hit_1", "Combat/hit_2"],
            "block": ["Combat/block_0", "Combat/block_1", "Combat/block_2"],
            "bones": ["Combat/bones_0", "Combat/bones_1"],
            "hurt": ["Combat/hurt"],
            "spell_cast": ["Combat/spell_cast"],
            "spell_hit": ["Combat/spell_hit"],
            "step": ["Footsteps/step_0", "Footsteps/step_1", "Footsteps/step_2", "Footsteps/step_3", "Footsteps/step_4"],
            "chest": ["World/chest_open"],
            "coins": ["World/coins"],
            "pickup": ["World/pickup"],
            "gate_open": ["World/gate_open"],
            "gate_close": ["World/gate_close"],
            "lever": ["World/lever"],
            "button": ["World/button"],
            "barrel": ["World/barrel_hit"],
            "select": ["UI/select"],
            "confirm": ["UI/confirm"],
            "denied": ["UI/denied"]
        }
        for (list in __sounds.values) {
            for (name in list) Audio.preload(path(name))
        }
    }

    static path(name) { "[assets]/Audio/" + name + ".ogg" }

    static pick(name) {
        var list = __sounds[name]
        return path(list[__rng.int(0, list.count)])
    }

    static play(name) { play(name, 1) }
    static play(name, volume) { Audio.play(pick(name), volume, __rng.float(0.94, 1.06)) }

    static at(name, position) { at(name, position, 1) }
    static at(name, position, volume) { at(name, position, volume, 1) }
    static at(name, position, volume, pitch) {
        Online.echo("sfx", "at", [name, position, volume, pitch])
        Audio.playAt(pick(name), position, volume, pitch * __rng.float(0.92, 1.08))
    }

    static music(name, volume) { Audio.playMusic(path("Music/" + name), volume, 1.5) }
    static stinger(name) {
        Online.echo("sfx", "stinger", [name])
        Audio.play(path("Music/" + name), 0.8, 1)
    }
}

// Particles, camera shake, hit-stop and floating numbers.
class Fx {
    // How many particles each effect makes, 0.25 to 1 (the Particles setting, settings.wren).
    static particleScale { __particleScale == null ? 1 : __particleScale }
    static particleScale=(v) { __particleScale = v }

    // Particles.emit with the count scaled by particleScale (never below one).
    static emit(pos, vel, spread, count, from, to, size, life, gravity, additive) {
        var n = particleScale >= 1 ? count : Math.max(1, (count * particleScale).round)
        Particles.emit(pos, vel, spread, n, from, to, size, life, gravity, additive)
    }

    static init() {
        __rng = Random.new()
        __shake = 0
        __hitStop = 0
        __numbers = []
    }

    static rng { __rng }

    static color(r, g, b, a) { Vec4.new(r, g, b, a) }

    // Weapon contact: hot sparks along the hit direction.
    static sparks(pos, dir) {
        Online.echo("fx", "sparks", [pos, dir])
        emit(pos, dir * 3, 2.5, 16, color(1, 0.85, 0.45, 1), color(1, 0.25, 0, 0), 0.07, 0.35, -9, true)
        emit(pos, Vec3.zero, 0.2, 1, color(1, 0.8, 0.5, 0.9), color(1, 0.4, 0.1, 0), 0.6, 0.12, 0, true)
    }

    // Skeleton hit: bone chips and dust.
    static boneHit(pos, dir) {
        Online.echo("fx", "boneHit", [pos, dir])
        emit(pos, dir * 2 + Vec3.up, 1.6, 10, color(0.9, 0.88, 0.8, 1), color(0.6, 0.58, 0.52, 0), 0.06, 0.7, -9, false)
        emit(pos, Vec3.up * 0.4, 0.6, 6, color(0.7, 0.66, 0.6, 0.45), color(0.5, 0.48, 0.45, 0), 0.35, 0.8, 0.2, false)
    }

    // Skeleton death: a puff of dust and violet soul wisps rising.
    static death(pos) {
        Online.echo("fx", "death", [pos])
        emit(pos + Vec3.up * 0.5, Vec3.up * 0.6, 1.4, 26, color(0.65, 0.62, 0.58, 0.55), color(0.4, 0.38, 0.36, 0), 0.5, 1.2, 0.3, false)
        emit(pos + Vec3.up, Vec3.up * 2, 0.6, 20, color(0.7, 0.35, 1, 1), color(0.2, 0, 0.5, 0), 0.12, 1.4, 1.2, true)
    }

    // Dark energy ball: a violet glow with a smoky dark tail.
    static spellTrail(pos) {
        emit(pos, Vec3.zero, 0.35, 2, color(0.65, 0.3, 1, 0.9), color(0.15, 0, 0.35, 0), 0.16, 0.35, 0.4, true)
        emit(pos, Vec3.zero, 0.15, 1, color(0.04, 0, 0.07, 0.7), color(0, 0, 0, 0), 0.32, 0.5, 0.3, false)
    }

    static spellCharge(pos) {
        emit(pos, Vec3.zero, 0.8, 2, color(0.75, 0.4, 1, 0.9), color(0.2, 0, 0.5, 0), 0.08, 0.3, 0, true)
    }

    // A deflected spell: the violet core turns to molten gold.
    static reflectTrail(pos) {
        emit(pos, Vec3.zero, 0.35, 2, color(1, 0.75, 0.3, 1), color(1, 0.2, 0, 0), 0.16, 0.35, 0.4, true)
        emit(pos, Vec3.zero, 0.2, 1, color(0.65, 0.3, 1, 0.8), color(0.15, 0, 0.35, 0), 0.22, 0.4, 0.3, true)
    }

    static spellBurst(pos) {
        Online.echo("fx", "spellBurst", [pos])
        emit(pos, Vec3.zero, 3.5, 30, color(0.75, 0.4, 1, 1), color(0.15, 0, 0.4, 0), 0.1, 0.5, -2, true)
        emit(pos, Vec3.zero, 1.2, 10, color(0.05, 0, 0.08, 0.75), color(0, 0, 0, 0), 0.45, 0.6, 0.4, false)
    }

    // The wizard's spells: cold blue instead of the skeletons' violet.
    static arcaneTrail(pos) {
        emit(pos, Vec3.zero, 0.3, 2, color(0.45, 0.8, 1, 0.9), color(0, 0.15, 0.5, 0), 0.14, 0.3, 0.3, true)
    }

    static arcaneCharge(pos) {
        emit(pos, Vec3.zero, 0.8, 2, color(0.5, 0.85, 1, 0.9), color(0, 0.2, 0.6, 0), 0.08, 0.3, 0, true)
    }

    static arcaneBurst(pos, radius) {
        Online.echo("fx", "arcaneBurst", [pos, radius])
        emit(pos, Vec3.zero, 2 + radius * 1.5, 20 + (radius * 10).floor, color(0.5, 0.85, 1, 1), color(0, 0.15, 0.5, 0), 0.1, 0.5, -2, true)
    }

    // A crossbow bolt: a thin streak behind it.
    static boltTrail(pos) {
        emit(pos, Vec3.zero, 0.02, 1, color(1, 0.95, 0.8, 0.5), color(1, 0.9, 0.7, 0), 0.05, 0.12, 0, true)
    }

    // Torch flames throw the odd ember.
    static ember(pos) {
        emit(pos, Vec3.up * 0.8, 0.3, 1, color(1, 0.65, 0.25, 1), color(1, 0.2, 0, 0), 0.04, 1.4, 0.6, true)
    }

    static flame(pos) {
        emit(pos, Vec3.up * 1.2, 0.15, 2, color(1, 0.55, 0.15, 0.9), color(0.8, 0.1, 0, 0), 0.22, 0.45, 0.5, true)
    }

    // A smashed barrel: wood chips flung along the blow and a puff of dust.
    static splinters(pos, dir) {
        Online.echo("fx", "splinters", [pos, dir])
        emit(pos, dir * 2.5 + Vec3.up * 2, 2.2, 18, color(0.55, 0.36, 0.2, 1), color(0.35, 0.22, 0.12, 0), 0.08, 0.8, -12, false)
        emit(pos, Vec3.up * 0.3, 0.8, 6, color(0.5, 0.42, 0.34, 0.4), color(0.4, 0.34, 0.28, 0), 0.4, 0.7, 0.1, false)
    }

    // A smashed bottle or plate: pale clay and glass chips, no splinters.
    static shards(pos, dir) {
        Online.echo("fx", "shards", [pos, dir])
        emit(pos, dir * 1.5 + Vec3.up * 2.2, 1.6, 16, color(0.75, 0.62, 0.45, 1), color(0.45, 0.35, 0.25, 0), 0.05, 0.6, -12, false)
        emit(pos, Vec3.up * 0.2, 0.5, 4, color(0.6, 0.55, 0.5, 0.35), color(0.5, 0.45, 0.4, 0), 0.25, 0.5, 0, false)
    }

    static dust(pos) {
        Online.echo("fx", "dust", [pos])
        emit(pos, Vec3.up * 0.3, 0.6, 3, color(0.5, 0.45, 0.4, 0.3), color(0.4, 0.36, 0.32, 0), 0.25, 0.6, 0, false)
    }

    static bigDust(pos, count) {
        Online.echo("fx", "bigDust", [pos, count])
        emit(pos, Vec3.up * 0.6, 2, count, color(0.5, 0.46, 0.42, 0.45), color(0.4, 0.36, 0.32, 0), 0.6, 1.4, 0, false)
    }

    static gold(pos) {
        Online.echo("fx", "gold", [pos])
        emit(pos, Vec3.up * 1.5, 1.2, 14, color(1, 0.85, 0.3, 1), color(1, 0.6, 0.1, 0), 0.07, 0.6, -3, true)
    }

    static heal(pos) {
        Online.echo("fx", "heal", [pos])
        emit(pos, Vec3.up * 1.5, 0.8, 30, color(0.35, 1, 0.45, 1), color(0.1, 0.6, 0.2, 0), 0.1, 1, 0.5, true)
    }

    // A necromancer's magic: sickly green wisps rising, with a little dark smoke.
    static necro(pos, count) {
        Online.echo("fx", "necro", [pos, count])
        emit(pos, Vec3.up * 1.2, 0.5, count, color(0.65, 1, 0.35, 1), color(0.1, 0.35, 0.05, 0), 0.12, 1.1, 0.8, true)
        emit(pos, Vec3.up * 0.3, 0.4, Math.max(1, (count / 3).floor), color(0.04, 0.06, 0.03, 0.7), color(0, 0, 0, 0), 0.4, 0.9, 0.3, false)
    }

    // A thread of green from a necromancer's staff to the one she turns.
    static soulBeam(from, to) {
        Online.echo("fx", "soulBeam", [from, to])
        var d = to - from
        var n = Math.max(6, (d.magnitude * 3).floor)
        for (i in 0..n) {
            var p = from + d * (i / n)
            emit(p, Vec3.up * 0.3, 0.08, 2, color(0.7, 1, 0.4, 1), color(0.1, 0.4, 0.05, 0), 0.1, 0.5, 0, true)
        }
    }

    // A ring of green on the floor, r metres across from its middle.
    static markRing(center, r, count) {
        Online.echo("fx", "markRing", [center, r, count])
        for (i in 0...count) {
            var a = i / count * Num.pi * 2
            var p = center + Vec3.new(a.cos * r, 0.15, a.sin * r)
            emit(p, Vec3.up * 0.9, 0.1, 1, color(0.6, 1, 0.3, 1), color(0.1, 0.4, 0.05, 0), 0.13, 0.7, 0.2, true)
        }
    }

    // Poison seeping from a marked one.
    static poison(pos) {
        Online.echo("fx", "poison", [pos])
        emit(pos + Vec3.up * 1.1, Vec3.up * 0.5, 0.5, 4, color(0.55, 0.95, 0.25, 0.9), color(0.15, 0.3, 0.05, 0), 0.1, 0.8, 0.3, true)
    }

    static glow(pos, c, count) {
        emit(pos, Vec3.up * 0.5, 0.4, count, c, color(c.x, c.y, c.z, 0), 0.12, 0.9, 0.4, true)
    }

    // Camera shake strength in metres; the camera reads shakeOffset each frame.
    static shake(amount) {
        Online.echo("fx", "shake", [amount])
        __shake = Math.max(__shake, amount)
    }

    static shakeOffset {
        if (__shake <= 0.001) return Vec3.zero
        return Vec3.new(__rng.float(-1, 1), __rng.float(-1, 1), __rng.float(-1, 1)) * __shake
    }

    // Freeze time for a few frames on a heavy hit.
    static hitStop(seconds) {
        __hitStop = Math.max(__hitStop, seconds)
        Time.scale = 0.05
    }

    static number(pos, text, c) {
        // A word ("blocked", "smashed", "immune"...) shows once per burst: the same word near
        // the same spot is dropped while the last one is fresh. Damage numbers always show.
        if (isWord(text)) {
            for (n in __numbers) {
                if (n[3] < Fx.wordGap && n[1] == text && (n[0] - pos).magnitude < 2) return
            }
        }
        Online.echo("fx", "number", [pos, text, c])
        __numbers.add([pos + Vec3.new(__rng.float(-0.3, 0.3), 0, __rng.float(-0.3, 0.3)), text, c, 0])
    }

    // How long a word label holds off the same word near it (seconds).
    static wordGap { 0.4 }

    // Whether a label is a word rather than a number ("-12", "+5", "34!", "-10 gold" are numbers).
    static isWord(text) {
        if (!(text is String) || text.count == 0) return false
        var c = text[0]
        return c != "-" && c != "+" && !"0123456789".contains(c)
    }

    static clear() {
        __numbers = []
        __shake = 0
        __hitStop = 0
    }

    static update(dt, paused) {
        __shake = Math.max(0, __shake - dt * 2.5)

        if (__hitStop > 0) {
            __hitStop = __hitStop - dt
            if (__hitStop <= 0 && !paused) Time.scale = 1
        }

        var i = 0
        while (i < __numbers.count) {
            var n = __numbers[i]
            n[3] = n[3] + dt
            if (n[3] > 0.9) {
                __numbers.removeAt(i)
            } else {
                i = i + 1
            }
        }
    }

    static drawNumbers() {
        for (n in __numbers) {
            var t = n[3] / 0.9
            var p = UI.worldToScreen(n[0] + Vec3.up * (1.9 + t * 0.8))
            if (p.z > 0) {
                var a = t < 0.7 ? 1 : 1 - (t - 0.7) / 0.3
                var size = 26 + (1 - t) * 8
                UI.text(n[1], p.x, p.y, size, Vec4.new(n[2].x, n[2].y, n[2].z, a), 1)
            }
        }
    }
}

// The host's effects and sounds play on its clients too (online.wren).
Online.effects(Fx, Sfx)
