import "core" for Data, DataTarget
import "device" for Screen
import "graphics" for Graphics
import "render" for ForwardPipeline
import "fx" for Fx
import "math" for Math
import "dressing" for Dresser

// Graphics and display settings, chosen in the Settings menu (title screen and pause
// menu, see Director) and kept in the player's save. Each option is a list of choices; the
// preset sets the four quality ones at once, and reads "Custom" once one is changed by hand.
class Settings {
    // [name, save key, choices, default index, what it does]
    static options {
        return [
            ["Quality", null, ["Low", "Medium", "High", "Custom"], 2, "Sets the options below at once."],
            ["Shadows", "Shadow Quality", ["Off", "Low", "Medium", "High"], 3, "Torch shadows: how many lights cast them, and how sharp. The biggest cost."],
            ["Resolution", "Render Scale", ["50\%", "75\%", "100\%"], 2, "Draws the scene smaller and scales it up. Big savings on weak graphics chips."],
            ["Bloom", "Bloom", ["Off", "On"], 1, "The glow around fire, magic and bright lights."],
            ["Particles", "Particles", ["Low", "Medium", "High"], 2, "Embers, sparks, dust and smoke."],
            ["Detail", "Detail", ["Low", "Medium", "High"], 2, "Clutter around the levels: candles, crates, shelves, rubble."],
            ["Occlusion", "Ambient Occlusion", ["Off", "On"], 1, "Soft shade in corners, under ledges and where walls meet the floor."],
            ["VSync", "VSync", ["Off", "On"], 1, "Waits for the screen's refresh: no tearing, but caps the frame rate."],
            ["Fullscreen", "Fullscreen", ["Off", "On"], 0, "Fills the whole screen. In the editor the game stays in its Game panel."]
        ]
    }

    // The quality options each preset picks (Shadows, Resolution, Bloom, Particles, Detail,
    // Occlusion).
    static presets { [[1, 1, 0, 0, 0, 0], [2, 2, 1, 1, 1, 0], [3, 2, 1, 2, 2, 1]] }
    static quality { presets[0].count }

    static count { options.count }
    static name(i) { options[i][0] }
    static tip(i) { options[i][4] }
    static choices(i) { options[i][2] }

    static value(i) {
        if (i == 0) return preset
        var o = options[i]
        return Math.min(Math.max(Data.getInt(o[1], o[3], DataTarget.player), 0), o[2].count - 1)
    }
    static label(i) { choices(i)[value(i)] }

    // Which preset the quality options match, or 3 (Custom).
    static preset {
        var p = presets
        for (k in 0...p.count) {
            var same = true
            for (j in 0...quality) {
                if (value(j + 1) != p[k][j]) same = false
            }
            if (same) return k
        }
        return 3
    }

    // Steps an option to its next (dir 1) or previous (dir -1) choice, saves and applies it.
    static step(i, dir) {
        var n = choices(i).count
        if (i == 0) {
            // Custom is only ever what the options add up to, never a choice of its own.
            var k = (preset == 3 ? (dir > 0 ? 0 : 2) : (preset + dir + 3) % 3)
            for (j in 0...quality) set(j + 1, presets[k][j])
        } else {
            set(i, (value(i) + dir + n) % n)
        }
        apply()
    }

    static set(i, v) { Data.setInt(options[i][1], v, DataTarget.player) }

    // On the first launch, a preset to suit the graphics chip: Low on the integrated and mobile
    // GPUs Chromebooks and small laptops have, and on software renderers; Medium on other Intel.
    static detect() {
        // Saves from before Detail or Occlusion existed: give them what the preset the options
        // before them match would.
        catchUp("Detail", 4)
        catchUp("Ambient Occlusion", 5)
        if (Data.getBool("Graphics Detected", false, DataTarget.player)) return
        Data.setBool("Graphics Detected", true, DataTarget.player)
        var k = suggested(Graphics.deviceName)
        for (j in 0...quality) set(j + 1, presets[k][j])
    }

    // Sets a quality option missing from the save (key, its index in the presets) to the
    // preset the options before it match.
    static catchUp(key, index) {
        if (Data.getInt(key, -1, DataTarget.player) >= 0) return
        var k = 2
        var p = presets
        for (i in 0...p.count) {
            var same = true
            for (j in 0...index) {
                if (value(j + 1) != p[i][j]) same = false
            }
            if (same) k = i
        }
        Data.setInt(key, p[k][index], DataTarget.player)
    }

    static suggested(device) {
        var weak = ["virgl", "llvmpipe", "softpipe", "SwiftShader", "Mali", "PowerVR", "Adreno", "Vivante", "VideoCore", "V3D", "UHD Graphics 6", "HD Graphics 5", "HD Graphics 4", "Bay Trail", "Gemini Lake", "Jasper Lake", "GLK", "JSL", "APL"]
        for (w in weak) {
            if (device.contains(w)) return 0
        }
        if (device.contains("Intel")) return 1
        return 2
    }

    // A one-line summary, for benchmark reports.
    static summary {
        var parts = []
        for (i in 0...count) parts.add("%(name(i)) %(label(i))")
        return parts.join(", ")
    }

    // Puts every setting into effect: at start (game.wren) and after each change.
    static apply() {
        var shadows = [[0, 512, false], [1, 256, false], [2, 512, true], [4, 512, true]][value(1)]
        ForwardPipeline.shadowLights = shadows[0]
        ForwardPipeline.shadowSize = shadows[1]
        ForwardPipeline.shadowSoft = shadows[2]
        ForwardPipeline.renderScale = [0.5, 0.75, 1][value(2)]
        ForwardPipeline.bloom = value(3) == 1
        Fx.particleScale = [0.35, 0.65, 1][value(4)]
        Dresser.detail = value(5)
        ForwardPipeline.occlusion = value(6) == 1
        Screen.vsync = value(7) == 1
        Screen.fullscreen = value(8) == 1
    }
}
