import "core" for Time
import "device" for Input, MouseButton
import "math" for Math, Vec3, Vec4
import "graphics" for UI
import "gamestate" for GameState
import "fx" for Fx, Sfx

// One lesson in a hero's training room: what to do, and the check that says it's done.
class Lesson {
    construct new(text, done) {
        _text = text
        _done = done
    }
    text { _text }
    done(t) { _done.call(t) }
}

// The training room each hero plays before their first run (Scenes/Training/<hero>.scene):
// a short list of lessons in order. Finishing the moves opens the arena gate; clearing the
// arena lets the hero take the stairs into the Great Hall. Tab skips it (see Director).
class Tutorial {
    // The lessons for a hero, by id.
    static lessons(id) {
        var move = Lesson.new("Move with W A S D", Fn.new {|t| t.moved > 4 })
        var attack = {
            "barbarian": Lesson.new("Left click to swing. Keep clicking to chain all four hits", Fn.new {|t| t.clicks >= 4 }),
            "archer": Lesson.new("Aim with the mouse, left click to fire a bolt", Fn.new {|t| t.clicks >= 3 }),
            "wizard": Lesson.new("Aim with the mouse, left click to cast. Every fourth bolt bursts", Fn.new {|t| t.clicks >= 4 }),
            "highlander": Lesson.new("Left click to swing the claymore. The third swing spins all the way round", Fn.new {|t| t.clicks >= 3 }),
            "necromancer": Lesson.new("Left click to swing the staff. Keep clicking to chain all four hits", Fn.new {|t| t.clicks >= 4 })
        }[id]
        var special = {
            "barbarian": Lesson.new("Hold right mouse to raise your shield", Fn.new {|t| t.special > 0.6 }),
            "archer": Lesson.new("Right click while moving to dodge roll", Fn.new {|t| t.special > 0 }),
            "wizard": Lesson.new("Right click for a force field: spells bounce off it", Fn.new {|t| t.special > 0 }),
            "highlander": Lesson.new("Right click to whirlwind. You can walk while you spin", Fn.new {|t| t.special > 1 }),
            "necromancer": Lesson.new("Tap right mouse to turn the nearest skeleton. Hold it to mark all around you", Fn.new {|t| t.special > 1.2 })
        }[id]
        var fight = {
            "barbarian": "Clear the arena. Block a mage's spell to send it back at them",
            "archer": "Clear the arena. Shoot, then back away before they reach you",
            "wizard": "Clear the arena. Keep your distance and let the bursts do the work",
            "highlander": "Clear the arena. Wade into the crowd and whirl",
            "necromancer": "Clear the arena. Mark a crowd, then finish it with the staff: those rise strongest"
        }[id]
        return [move, attack, special,
            Lesson.new(fight, Fn.new {|t| t.gateOpen && GameState.aliveEnemies == 0 }),
            Lesson.new("Take the stairs down to the Great Hall", Fn.new {|t| false })]
    }

    // A new training session for the hero in play.
    static begin() {
        __lessons = lessons(GameState.hero.id)
        __step = 0
        __shown = 0
        __flash = 0
        __moved = 0
        __clicks = 0
        __special = 0
        __last = null
        __held = false
        __gateOpen = false
        __t = 0
    }

    static moved { __moved }
    static clicks { __clicks }
    static special { __special }
    static gateOpen { __gateOpen }

    // Watches the hero while the room is in play.
    static update(dt) {
        if (__lessons == null) return
        __t = __t + dt
        __flash = Math.max(0, __flash - dt)
        __shown = __shown + (__step - __shown) * Math.min(1, dt * 6)
        var p = GameState.player
        if (p == null) return

        var pos = p.transform.position
        if (__last != null) __moved = __moved + (pos - __last).magnitude
        __last = pos.copy

        // Only the current lesson counts, so each one is learned in turn.
        var down = Input.getMouseButton(MouseButton.left)
        if (down && !__held && __step == 1) __clicks = __clicks + 1
        __held = down
        if (__step == 2) __special = __special + specialTime(p, dt)

        while (__step < __lessons.count && __lessons[__step].done(this)) {
            __step = __step + 1
            __flash = 0.6
            Sfx.play("confirm", 0.5)
            // The moves are learned: the arena opens.
            if (__step == 3 && !__gateOpen) {
                __gateOpen = true
                for (gate in GameState.find("TrainingGate")) gate.open()
                Fx.shake(0.12)
            }
        }
    }

    // How long, this frame, the hero spent using their right-click ability. The states are
    // PlayerState's (player.wren, which can't be imported here: it imports the director).
    static specialTime(p, dt) {
        var id = GameState.hero.id
        if (id == "barbarian") return p.state == 2 ? dt : 0   // block
        if (id == "archer") return p.state == 6 ? dt : 0      // dodge
        if (id == "wizard") return p.shielded ? dt : 0
        if (id == "highlander") return p.state == 7 ? dt : 0  // special
        if (id == "necromancer") return p.state == 7 ? dt : 0 // special: raising
        return 0
    }

    // The checklist, its top-left corner at x, y.
    static draw(x, y, w, clock) {
        if (__lessons == null) return
        var a = Math.min(__t / 0.6, 1)
        var lineH = 26
        var rows = []
        for (i in 0...__lessons.count) rows.add(wrap(__lessons[i].text, 18, w - 52))
        var h = 62
        for (r in rows) h = h + r.count * lineH + 6
        UI.rect(x - 2, y - 2, w + 4, h + 4, Vec4.new(0.85, 0.65, 0.35, 0.35 * a))
        UI.rect(x, y, w, h, Vec4.new(0.03, 0.02, 0.04, 0.78 * a))
        var c = GameState.hero.color
        UI.rect(x, y, w, 4, Vec4.new(c.x, c.y, c.z, a))
        UI.text("TRAINING", x + 16, y + 14, 16, Vec4.new(0.85, 0.6, 1, a), 0)
        UI.text(GameState.hero.name, x + w - 16, y + 14, 16, Vec4.new(c.x, c.y, c.z, a), 2)

        var ly = y + 48
        for (i in 0...rows.count) {
            var done = i < __step
            var now = i == __step
            var k = now ? 1 : (done ? 0.55 : 0.3)
            var mark = done ? "+" : (now ? ">" : "-")
            var mc = done ? Vec4.new(0.5, 0.95, 0.5, a) : Vec4.new(1, 0.85, 0.55, a * k)
            if (now && __flash > 0) mc = Vec4.new(1, 1, 1, a)
            UI.text(mark, x + 18, ly, 18, mc, 0)
            for (line in rows[i]) {
                UI.text(line, x + 40, ly, 18, Vec4.new(0.92, 0.88, 0.82, a * k), 0)
                ly = ly + lineH
            }
            ly = ly + 6
        }
        var p = 0.55 + (clock * 3).sin * 0.25
        UI.text("Tab: skip training", x + 16, y + h + 10, 16, Vec4.new(1, 0.9, 0.8, p * a), 0)
    }

    // Splits text into lines no wider than width.
    static wrap(text, size, width) {
        var lines = []
        var line = ""
        for (word in text.split(" ")) {
            var next = line == "" ? word : line + " " + word
            if (line != "" && UI.textWidth(next, size) > width) {
                lines.add(line)
                line = word
            } else {
                line = next
            }
        }
        if (line != "") lines.add(line)
        return lines
    }
}
