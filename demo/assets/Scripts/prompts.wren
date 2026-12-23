import "device" for Input
import "graphics" for UI
import "math" for Math

// Button prompts that match the device being played with: keys for the keyboard and mouse,
// A / B / X / Y on Xbox-style pads, the shapes on PlayStation pads, ZR / ZL on Nintendo pads.
// SDL names Nintendo face buttons by their labels (button:SOUTH is the one marked A), so their
// letters are the Xbox ones.
class Prompts {
    // The pad button (by position) and key behind each action of the input map that has a prompt.
    static pads {
        if (__pads == null) __pads = {
            "interact": "south", "potion": "west", "fury": "north", "smoke": "east",
            "attack": "rt", "dodge": "lt", "pause": "start", "join": "start",
            "ui_accept": "south", "ui_cancel": "east"
        }
        return __pads
    }
    static keys {
        if (__keys == null) __keys = {
            "interact": "E", "potion": "Q", "fury": "F", "smoke": "R",
            "attack": "Left mouse", "dodge": "Right mouse", "pause": "Esc", "join": "Enter",
            "ui_accept": "Enter", "ui_cancel": "Esc"
        }
        return __keys
    }
    static labels(type) {
        if (type == "playstation") return { "south": "Cross", "east": "Circle", "west": "Square", "north": "Triangle", "rt": "R2", "lt": "L2", "start": "Options" }
        if (type == "nintendo") return { "south": "A", "east": "B", "west": "X", "north": "Y", "rt": "ZR", "lt": "ZL", "start": "+" }
        return { "south": "A", "east": "B", "west": "X", "north": "Y", "rt": "RT", "lt": "LT", "start": "Start" }
    }

    // The device last used for anything: the one prompts follow while one player plays with
    // whatever is at hand. Called every frame.
    static update() {
        if (__last == null) __last = Input.keyboardMouse
        for (a in ["move_left", "move_right", "move_up", "move_down", "attack", "dodge", "interact", "potion", "pause", "ui_accept", "ui_cancel", "ui_up", "ui_down"]) {
            var d = Input.deviceThatJustPressed(a)
            if (d != Input.noDevice) {
                __last = d
                return
            }
        }
    }
    static lastDevice { __last != null ? __last : Input.keyboardMouse }

    // The device a member's prompts are for (any device while they play alone: the last used).
    static deviceOf(member) {
        var d = member == null ? Input.anyDevice : member.device
        return d == Input.anyDevice || d == Input.noDevice ? lastDevice : d
    }

    static padType(device) {
        if (device < 0) return "keyboard"
        var t = Input.gamepadType(device)
        return t == "unknown" || t == "other" ? "xbox" : t
    }

    // The action's prompt on a device, as text: "E", "A", "Cross", "ZR".
    static label(action, device) {
        if (device < 0) return keys[action]
        return labels(padType(device))[pads[action]]
    }
    // On the last used device (menus, which any device drives).
    static label(action) { label(action, lastDevice) }
    static onPad { lastDevice >= 0 }

    // The action's button drawn centred on (x, y) at about size pixels: the PlayStation shapes
    // as shapes, everything else as its label.
    static draw(action, device, x, y, size, color) {
        var button = pads[action]
        if (device >= 0 && padType(device) == "playstation" && ["south", "east", "west", "north"].contains(button)) {
            return drawShape(button, x, y, size, color)
        }
        var text = label(action, device)
        var s = text.count > 2 ? size * 0.6 : size
        UI.text(text, x, y - s * 0.55, s, color, 1)
    }

    static drawShape(button, x, y, size, color) {
        var r = size * 0.34
        var t = Math.max(2, (size * 0.11).round)
        if (button == "south") {
            // Two diagonals of short steps (the font has no ×).
            var steps = 9
            for (i in 0...steps) {
                var f = i / (steps - 1) * 2 - 1
                UI.rect(x + f * r - t * 0.5, y + f * r - t * 0.5, t, t, color)
                UI.rect(x + f * r - t * 0.5, y - f * r - t * 0.5, t, t, color)
            }
        } else if (button == "west") {
            UI.rect(x - r, y - r, r * 2, t, color)
            UI.rect(x - r, y + r - t, r * 2, t, color)
            UI.rect(x - r, y - r, t, r * 2, color)
            UI.rect(x + r - t, y - r, t, r * 2, color)
        } else if (button == "east") {
            // A ring of short strokes.
            for (i in 0...24) {
                var a = i / 24 * Num.pi * 2
                UI.rect(x + a.cos * r - t * 0.5, y + a.sin * r - t * 0.5, t, t, color)
            }
        } else {
            // A triangle: two sloped sides of short steps on a base.
            var steps = 8
            var top = y - r
            var h = r * 1.8
            for (i in 0...steps) {
                var f = i / (steps - 1)
                var half = f * r * 1.05
                var yy = top + f * (h - t)
                UI.rect(x - half - t * 0.5, yy, t, t, color)
                UI.rect(x + half - t * 0.5, yy, t, t, color)
            }
            UI.rect(x - r * 1.05, top + h - t, r * 2.1, t, color)
        }
    }
}
