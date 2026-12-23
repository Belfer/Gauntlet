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
            "ui_accept": "south", "ui_cancel": "east",
            "updown": "dpad_v", "leftright": "dpad_h", "retry": "south"
        }
        return __pads
    }
    static keys {
        if (__keys == null) __keys = {
            "interact": "E", "potion": "Q", "fury": "F", "smoke": "R",
            "attack": "Left mouse", "dodge": "Right mouse", "pause": "Esc", "join": "Enter",
            "ui_accept": "Enter", "ui_cancel": "Esc",
            "updown": "Up / down", "leftright": "Left / right", "click": "click", "retry": "R"
        }
        return __keys
    }
    static labels(type) {
        var dpad = { "dpad_v": "Up / down", "dpad_h": "Left / right" }
        var l = type == "playstation" ? { "south": "Cross", "east": "Circle", "west": "Square", "north": "Triangle", "rt": "R2", "lt": "L2", "start": "Options" } :
                type == "nintendo" ? { "south": "A", "east": "B", "west": "X", "north": "Y", "rt": "ZR", "lt": "ZL", "start": "+" } :
                { "south": "A", "east": "B", "west": "X", "north": "Y", "rt": "RT", "lt": "LT", "start": "Start" }
        for (k in dpad.keys) l[k] = dpad[k]
        return l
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
        if (device < 0) return keys[action] != null ? keys[action] : action
        var l = labels(padType(device))[pads[action]]
        return l != null ? l : action
    }
    // On the last used device (menus, which any device drives).
    static label(action) { label(action, lastDevice) }
    static onPad { lastDevice >= 0 }

    // --- Icons: Kenney's Input Prompts fonts (CC0, Fonts/Input), one per family ---

    static fontFiles {
        return {
            "keyboard": "[assets]/Fonts/Input/kenney_input_keyboard_mouse.ttf",
            "xbox": "[assets]/Fonts/Input/kenney_input_xbox_series.ttf",
            "playstation": "[assets]/Fonts/Input/kenney_input_playstation_series.ttf",
            "nintendo": "[assets]/Fonts/Input/kenney_input_nintendo_switch.ttf"
        }
    }
    // The glyphs used, by family: pad buttons by position, keys by action (from each font's
    // character map). The fonts are one colour, so a d-pad with one arm lit reads as the plain
    // d-pad: pads show the d-pad for both up / down and left / right, keys two arrow keys.
    static glyphs {
        if (__glyphs == null) __glyphs = {
            "keyboard": {
                "interact": 0xE05A, "potion": 0xE0B3, "fury": 0xE066, "smoke": 0xE0B9,
                "attack": 0xE0EB, "dodge": 0xE0EF, "pause": 0xE062, "join": 0xE05E,
                "ui_accept": 0xE05E, "ui_cancel": 0xE062,
                "updown": [0xE023, 0xE01D], "leftright": [0xE01F, 0xE021], "click": 0xE0EB, "retry": 0xE0B9
            },
            "xbox": { "south": 0xE004, "east": 0xE006, "west": 0xE01E, "north": 0xE020, "rt": 0xE04D, "lt": 0xE047, "start": 0xE014, "dpad_v": 0xE022, "dpad_h": 0xE022 },
            "playstation": { "south": 0xE04B, "east": 0xE041, "west": 0xE051, "north": 0xE053, "rt": 0xE084, "lt": 0xE07C, "start": 0xE024, "dpad_v": 0xE055, "dpad_h": 0xE055 },
            "nintendo": { "south": 0xE004, "east": 0xE006, "west": 0xE018, "north": 0xE01A, "rt": 0xE01E, "lt": 0xE01C, "start": 0xE00E, "dpad_v": 0xE031, "dpad_h": 0xE031 }
        }
        return __glyphs
    }

    // Bakes the icons into the UI atlas: once, at start-up.
    static init() {
        __fonts = {}
        for (family in glyphs.keys) {
            var cps = []
            for (g in glyphs[family].values) {
                if (g is List) {
                    cps.addAll(g)
                } else {
                    cps.add(g)
                }
            }
            var id = UI.iconFont(fontFiles[family], cps)
            if (id >= 0) __fonts[family] = id
        }
    }

    // The icon font and codepoint for the action on a device, or null.
    static icon(action, device) {
        if (__fonts == null) return null
        var family = padType(device)
        var font = __fonts[family]
        if (font == null) return null
        var cp = glyphs[family][device < 0 ? action : (pads[action] != null ? pads[action] : action)]
        return cp == null ? null : [font, cp]
    }

    // A pad to show "on a pad" prompts for: the last used one, else any connected, else an
    // Xbox-style one (pad 0's family when nothing is plugged in).
    static anyPad {
        if (lastDevice >= 0) return lastDevice
        for (i in 0...Input.maxGamepads) {
            if (Input.isGamepadConnected(i)) return i
        }
        return 0
    }

    // A line of text with buttons in it, drawn like UI.text (y is the top, align 0 / 1 / 2):
    // "{ui_accept} to buy" puts the icon of that action on the device (the last used one when
    // device is null); "{pad:join}" and "{key:join}" name a pad's and the keyboard's. Also
    // "{updown}", "{leftright}" (d-pad or arrow keys), "{click}" and "{retry}" (R).
    static hint(text, x, y, size, color, align) { hint(text, x, y, size, color, align, null) }
    static hint(text, x, y, size, color, align, device) {
        var dev = device != null ? device : lastDevice
        var parts = []
        var rest = text
        while (rest.count > 0) {
            var open = rest.indexOf("{")
            var close = open >= 0 ? rest.indexOf("}", open) : -1
            if (open < 0 || close < 0) {
                parts.add(rest)
                break
            }
            if (open > 0) parts.add(rest[0...open])
            var name = rest[(open + 1)...close]
            var d = dev
            if (name.startsWith("pad:")) {
                name = name[4..-1]
                d = anyPad
            } else if (name.startsWith("key:")) {
                name = name[4..-1]
                d = Input.keyboardMouse
            }
            var i = icon(name, d)
            parts.add(i != null ? i : label(name, d))
            rest = close + 1 < rest.count ? rest[(close + 1)..-1] : ""
        }

        var iconSize = size * 1.4
        var pad = size * 0.12
        var width = 0
        for (part in parts) width = width + (part is String ? UI.textWidth(part, size) : glyphCount(part) * iconSize + pad * 2)
        var px = align == 1 ? x - width * 0.5 : (align == 2 ? x - width : x)
        for (part in parts) {
            if (part is String) {
                UI.text(part, px, y, size, color, 0)
                px = px + UI.textWidth(part, size)
            } else {
                var cps = part[1] is List ? part[1] : [part[1]]
                var cx = px + pad + iconSize * 0.5
                for (cp in cps) {
                    UI.icon(part[0], cp, cx, y + size * 0.55, iconSize, color)
                    cx = cx + iconSize
                }
                px = px + cps.count * iconSize + pad * 2
            }
        }
    }

    static glyphCount(part) { part[1] is List ? part[1].count : 1 }

    // A prompt on its own: the button's icon centred on (x, y), size tall, in color.
    static drawIcon(action, device, x, y, size, color) {
        var i = icon(action, device)
        if (i != null && !(i[1] is List)) return UI.icon(i[0], i[1], x, y, size * 1.25, color)
        draw(action, device, x, y, size, color)
    }

    // A prompt as a key cap: the icon in the cap's colour, or (without icons) a cap of that
    // colour with the label on it.
    static drawCap(action, device, x, y, size, capColor, inkColor) {
        var i = icon(action, device)
        if (i != null && !(i[1] is List)) return UI.icon(i[0], i[1], x, y, size * 1.45, capColor)
        UI.rect(x - size * 0.5, y - size * 0.5, size, size, capColor)
        draw(action, device, x, y, size * 0.85, inkColor)
    }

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
