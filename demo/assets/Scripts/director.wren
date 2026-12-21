import "core" for Time
import "device" for Input, Key, MouseButton, Screen
import "math" for Math, Vec3, Vec4
import "graphics" for UI
import "audio" for Audio
import "framework" for Scene
import "gamestate" for GameState
import "fx" for Fx, Sfx

// Runs the game around the levels: HUD, loading screen between levels, death and victory.
// Everything here is drawn with the engine's UI layer, not ImGui.
class Director {
    static init() {
        // A new run starts on the hero picker.
        __state = GameState.hero == null ? "select" : "fadeIn"
        __pick = 0
        __shown = null
        __mouse = null
        __t = 0
        __card = 0
        __toasts = []
        __hurt = 0
        __shownHealth = 100
        __trailHealth = 100
        __targetLevel = 0
        __loadFrames = 0
        __started = false
        __clock = 0
    }

    static state { __state }
    static playing { __state == "play" || __state == "fadeIn" }
    static choosing { __state == "select" }

    static toast(text) {
        if (__toasts.count >= 3) __toasts.removeAt(0)
        __toasts.add([text, 0])
    }

    static hurtFlash() { __hurt = 1 }

    // --- Flow ---

    static levelStarted() {
        System.print("Level %(GameState.levelIndex + 1): %(GameState.level.title)")
        GameState.markLevelStart()
        __card = 0
        __shownHealth = GameState.health
        __trailHealth = GameState.health
        // The ambience is a SoundSource in each level.
    }

    static completeLevel() {
        if (__state != "play") return

        if (GameState.isLastLevel) {
            System.print("Victory in %(GameState.time.round) s")
            __state = "victory"
            __t = 0
            Time.scale = 0.0
            Audio.stopMusic(1)
            Sfx.stinger("victory")
            return
        }

        if (GameState.player != null) GameState.health = GameState.player.health
        System.print("Level %(GameState.levelIndex + 1) complete")
        Sfx.stinger("level_complete")
        loadLevel(GameState.levelIndex + 1)
    }

    static playerDied() {
        if (__state != "play" && __state != "fadeIn") return
        __state = "dead"
        System.print("The hero fell on level %(GameState.levelIndex + 1)")
        __t = 0
        Audio.stopMusic(2)
        Sfx.stinger("defeat")
    }

    static loadLevel(index) {
        __targetLevel = index
        __state = "fadeOut"
        __t = 0
        Time.scale = 0
    }

    static retry() {
        System.print("Retrying level %(GameState.levelIndex + 1)")
        Sfx.play("confirm")
        GameState.restoreLevelStart()
        loadLevel(GameState.levelIndex)
    }

    static restartRun() {
        Sfx.play("confirm")
        GameState.resetRun()
        GameState.hero = null
        loadLevel(0)
    }

    // --- Frame ---

    static update() {
        var dt = Time.unscaledDeltaTime
        __t = __t + dt
        __clock = __clock + dt
        GameState.time = GameState.time + (__state == "play" ? dt : 0)

        if (!__started) {
            __started = true
            levelStarted()
        }

        Fx.update(dt, __state != "play" && __state != "fadeIn")

        if (__state == "fadeOut") {
            drawWorldHud(dt)
            fullscreen(Vec4.new(0, 0, 0, Math.min(__t / 0.5, 1)))
            if (__t >= 0.5) {
                __state = "loading"
                __t = 0
                __loadFrames = 0
            }

        } else if (__state == "loading") {
            drawLoading()
            __loadFrames = __loadFrames + 1
            // Draw one frame of the loading screen before the (blocking) load starts.
            if (__loadFrames == 2) {
                GameState.clearScene()
                Fx.clear()
                Audio.stopMusic(0.5)
                Scene.load(GameState.levels[__targetLevel].path)
            }
            if (__loadFrames > 2 && __t >= 1.6) {
                __state = GameState.hero == null ? "select" : "fadeIn"
                __shown = null
                __t = 0
                Time.scale = 1
                levelStarted()
            }

        } else if (__state == "fadeIn") {
            drawWorldHud(dt)
            fullscreen(Vec4.new(0, 0, 0, 1 - Math.min(__t / 0.8, 1)))
            if (__t >= 0.8) {
                __state = "play"
                __t = 0
            }

        } else if (__state == "play") {
            drawWorldHud(dt)

        } else if (__state == "select") {
            updateSelect()
            drawSelect()

        } else if (__state == "dead") {
            drawWorldHud(dt)
            drawDeath()
            if (__t > 1.5 && (Input.getKeyOnce(Key.r) || Input.getKeyOnce(Key.enter) || Input.getMouseButtonOnce(MouseButton.left))) retry()

        } else if (__state == "victory") {
            drawVictory()
            if (__t > 2 && (Input.getKeyOnce(Key.r) || Input.getKeyOnce(Key.enter))) restartRun()
        }
    }

    // --- Hero picker ---

    static cardWidth { 300 }
    static cardHeight { 220 }
    static cardGap { 24 }

    // Left edge of card i, centred on screen.
    static cardX(i) {
        var total = cardWidth * 3 + cardGap * 2
        return UI.width * 0.5 - total * 0.5 + i * (cardWidth + cardGap)
    }
    static cardY { UI.height - cardHeight - 70 }

    static updateSelect() {
        var heroes = GameState.heroes
        var count = heroes.count
        var old = __pick

        if (Input.getKeyOnce(Key.a) || Input.getKeyOnce(Key.left)) __pick = (__pick + count - 1) % count
        if (Input.getKeyOnce(Key.d) || Input.getKeyOnce(Key.right)) __pick = (__pick + 1) % count

        // The mouse picks the card under it, once it moves.
        var s = Screen.height > 0 ? UI.height / Screen.height : 1
        var mx = Input.getMouseX() * s
        var my = Input.getMouseY() * s
        var over = null
        for (i in 0...count) {
            if (mx >= cardX(i) && mx <= cardX(i) + cardWidth && my >= cardY - 12 && my <= cardY + cardHeight) over = i
        }
        var moved = __mouse == null || (__mouse[0] - mx).abs + (__mouse[1] - my).abs > 2
        if (__mouse == null) moved = false
        __mouse = [mx, my]
        if (moved && over != null) __pick = over
        if (__pick != old) Sfx.play("swing", 0.35)

        // The highlighted hero stands at the start point.
        if (GameState.spawn != null && __shown != __pick) {
            __shown = __pick
            GameState.spawnHero(heroes[__pick])
            Fx.dust(GameState.spawn[0])
        }

        var clicked = Input.getMouseButtonOnce(MouseButton.left) && over != null
        if (clicked) __pick = over
        if (__t > 0.3 && (clicked || Input.getKeyOnce(Key.enter) || Input.getKeyOnce(Key.space))) {
            if (__shown != __pick) GameState.spawnHero(heroes[__pick])
            GameState.hero = heroes[__pick]
            Sfx.play("confirm")
            Fx.bigDust(GameState.spawn != null ? GameState.spawn[0] : Vec3.zero, 16)
            __state = "play"
            __t = 0
            __card = 0
        }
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

    static drawSelect() {
        var a = Math.min(__t / 0.4, 1)
        var w = UI.width
        // Darken the edges so the cards read over the level.
        UI.rect(0, 0, w, 150, Vec4.new(0, 0, 0, 0.45 * a))
        UI.rect(0, cardY - 60, w, UI.height - cardY + 60, Vec4.new(0, 0, 0, 0.5 * a))

        UI.text(GameState.level.subtitle, w * 0.5, 40, 20, Vec4.new(0.85, 0.6, 1, a), 1)
        UI.text("Choose your hero", w * 0.5, 66, 52, Vec4.new(1, 0.88, 0.65, a), 1)

        var heroes = GameState.heroes
        for (i in 0...heroes.count) {
            var hero = heroes[i]
            var on = i == __pick
            var x = cardX(i)
            var y = cardY - (on ? 12 : 0)
            var c = hero.color
            var edge = on ? Vec4.new(c.x, c.y, c.z, a) : Vec4.new(0.85, 0.65, 0.35, 0.3 * a)
            UI.rect(x - 2, y - 2, cardWidth + 4, cardHeight + 4, edge)
            UI.rect(x, y, cardWidth, cardHeight, Vec4.new(0.03, 0.02, 0.04, (on ? 0.92 : 0.78) * a))
            UI.rect(x, y, cardWidth, 5, Vec4.new(c.x, c.y, c.z, (on ? 1 : 0.5) * a))

            var dim = on ? 1 : 0.6
            UI.text(hero.name, x + 18, y + 18, 34, Vec4.new(1, 0.9, 0.75, a * dim), 0)
            UI.text(hero.title, x + 18, y + 60, 16, Vec4.new(c.x, c.y, c.z, a * dim), 0)
            var ly = y + 88
            for (line in wrap(hero.blurb, 18, cardWidth - 36)) {
                UI.text(line, x + 18, ly, 18, Vec4.new(0.85, 0.82, 0.78, 0.9 * a * dim), 0)
                ly = ly + 24
            }
            UI.rect(x + 18, y + cardHeight - 46, cardWidth - 36, 1, Vec4.new(1, 1, 1, 0.08 * a))
            UI.text(hero.controls, x + 18, y + cardHeight - 36, 18, Vec4.new(0.95, 0.85, 0.7, 0.75 * a * dim), 0)
        }

        var p = 0.6 + (__clock * 3).sin * 0.3
        UI.text("Click a hero, or A / D and Enter", w * 0.5, UI.height - 46, 20, Vec4.new(1, 0.9, 0.8, p * a), 1)
        drawReticle()
    }

    // --- Drawing helpers ---

    static fullscreen(c) { UI.rect(0, 0, UI.width, UI.height, c) }

    static panel(x, y, w, h) {
        UI.rect(x - 2, y - 2, w + 4, h + 4, Vec4.new(0.85, 0.65, 0.35, 0.35))
        UI.rect(x, y, w, h, Vec4.new(0.03, 0.02, 0.04, 0.72))
    }

    static bar(x, y, w, h, t, trail, c) {
        UI.rect(x, y, w, h, Vec4.new(0.08, 0.02, 0.02, 0.9))
        if (trail > t) UI.rect(x + w * t, y, w * (trail - t), h, Vec4.new(1, 0.9, 0.75, 0.85))
        UI.rect(x, y, w * t, h, c)
        UI.rect(x, y, w * t, h * 0.35, Vec4.new(1, 1, 1, 0.18))
    }

    static drawWorldHud(dt) {
        drawEnemyBars()
        Fx.drawNumbers()

        var player = GameState.player
        var health = player != null ? player.health : GameState.health
        __shownHealth = Math.damp(__shownHealth, health, 18, dt)
        __trailHealth = __trailHealth > __shownHealth ? Math.damp(__trailHealth, __shownHealth, 3, dt) : __shownHealth

        // Health
        var x = 28
        var y = 26
        panel(x, y, 320, 74)
        UI.text("HEALTH", x + 14, y + 8, 18, Vec4.new(0.95, 0.85, 0.7, 0.9), 0)
        UI.text("%(health.ceil) / 100", x + 306, y + 8, 18, Vec4.new(0.95, 0.85, 0.7, 0.9), 2)
        var low = health < 30 ? (__clock * 6).sin * 0.15 : 0
        bar(x + 14, y + 32, 292, 18, __shownHealth / 100, __trailHealth / 100, Vec4.new(0.75 + low, 0.1, 0.08, 1))
        UI.rect(x + 14, y + 56, 292, 1, Vec4.new(1, 1, 1, 0.08))

        // Gold and potions
        panel(x, y + 86, 320, 40)
        UI.rect(x + 16, y + 99, 14, 14, Vec4.new(1, 0.78, 0.25, 1))
        UI.text("%(GameState.gold)", x + 40, y + 94, 24, Vec4.new(1, 0.85, 0.45, 1), 0)
        UI.rect(x + 150, y + 97, 12, 18, Vec4.new(0.3, 0.85, 0.4, 1))
        UI.text("x%(GameState.potions)", x + 170, y + 94, 24, Vec4.new(0.6, 1, 0.65, 1), 0)
        UI.text("Q", x + 296, y + 97, 18, Vec4.new(1, 1, 1, GameState.potions > 0 ? 0.6 : 0.2), 2)

        // Level and objective
        var level = GameState.level
        var w = UI.width
        var enemies = GameState.aliveEnemies
        panel(w - 348, 26, 320, 74)
        UI.text(level.title, w - 334, 34, 24, Vec4.new(1, 0.85, 0.6, 1), 0)
        UI.text(level.objective, w - 334, 64, 18, Vec4.new(0.85, 0.82, 0.78, 0.85), 0)
        if (enemies > 0) UI.text("%(enemies) left", w - 42, 34, 18, Vec4.new(0.85, 0.6, 1, 0.9), 2)

        // Combo counter: pops on each hit, fades as the chain runs out.
        if (player != null && player.chain >= 2) {
            if (player.chain != __lastChain) __chainPop = 1
            var fade = Math.min(1, player.chainTimer / 0.4)
            var size = 40 + __chainPop * 14
            var hot = Math.min(1, (player.chain - 2) / 6)
            UI.text("x%(player.chain)", w - 42, 116, size, Vec4.new(1, 0.85 - hot * 0.4, 0.45 - hot * 0.3, fade), 2)
            UI.text("COMBO", w - 42, 120 + size, 18, Vec4.new(0.95, 0.85, 0.7, 0.8 * fade), 2)
        }
        __lastChain = player != null ? player.chain : 0
        __chainPop = Math.max(0, (__chainPop == null ? 0 : __chainPop) - dt * 5)

        // Interaction prompt
        if (player != null && player.focus != null && player.health > 0) {
            var text = player.focus.prompt
            var tw = UI.textWidth(text, 24) + 60
            var px = w * 0.5 - tw * 0.5
            panel(px, UI.height - 120, tw, 40)
            UI.rect(px + 10, UI.height - 113, 26, 26, Vec4.new(0.95, 0.8, 0.45, 1))
            UI.text("E", px + 23, UI.height - 112, 22, Vec4.new(0.08, 0.05, 0.02, 1), 1)
            UI.text(text, px + 46, UI.height - 113, 24, Vec4.new(1, 0.95, 0.85, 1), 0)
        }

        drawToasts(dt)
        drawCard(dt)
        if (player != null && player.health > 0) drawReticle()

        // Red edges when hurt, pulsing when low.
        __hurt = Math.max(0, __hurt - dt * 2.2)
        var edge = Math.max(__hurt * 0.55, health < 30 && health > 0 ? 0.18 + (__clock * 4).sin * 0.08 : 0)
        if (edge > 0.01) {
            var c = Vec4.new(0.6, 0, 0, edge)
            for (i in 0...6) {
                var s = 14 + i * 14
                var a = Vec4.new(0.6, 0, 0, edge * (1 - i / 6))
                UI.rect(0, 0, UI.width, s, a)
                UI.rect(0, UI.height - s, UI.width, s, a)
                UI.rect(0, 0, s, UI.height, a)
                UI.rect(UI.width - s, 0, s, UI.height, a)
            }
        }
    }

    // The system cursor is hidden in play; this marks where attacks are aimed.
    static drawReticle() {
        if (Screen.height <= 0) return
        var s = UI.height / Screen.height
        var x = Input.getMouseX() * s
        var y = Input.getMouseY() * s
        var c = Vec4.new(1, 0.85, 0.55, 0.85)
        var k = Vec4.new(0, 0, 0, 0.5)
        UI.rect(x - 1, y - 1, 3, 3, c)
        for (o in [[-14, -1, 8, 3], [7, -1, 8, 3], [-1, -14, 3, 8], [-1, 7, 3, 8]]) {
            UI.rect(x + o[0] + 1, y + o[1] + 1, o[2], o[3], k)
            UI.rect(x + o[0], y + o[1], o[2], o[3], c)
        }
    }

    static drawEnemyBars() {
        var player = GameState.player
        for (e in GameState.enemies) {
            if (e.health > 0 && e.isValid) {
                var close = player != null && (e.transform.position - player.transform.position).magnitude < 12
                if (close || e.health < e.maxHealth) {
                    var p = UI.worldToScreen(e.transform.position + Vec3.up * e.barHeight)
                    if (p.z > 0) {
                        var w = e.isBoss ? 110 : 70
                        var t = e.health / e.maxHealth
                        UI.rect(p.x - w * 0.5 - 2, p.y - 2, w + 4, 11, Vec4.new(0, 0, 0, 0.7))
                        UI.rect(p.x - w * 0.5, p.y, w * t, 7, e.isBoss ? Vec4.new(0.65, 0.3, 1, 1) : Vec4.new(0.85, 0.15, 0.1, 1))
                    }
                }
            }
        }
    }

    static drawToasts(dt) {
        var i = 0
        var y = 150
        while (i < __toasts.count) {
            var toast = __toasts[i]
            toast[1] = toast[1] + dt
            if (toast[1] > 3) {
                __toasts.removeAt(i)
            } else {
                var a = toast[1] < 0.2 ? toast[1] / 0.2 : (toast[1] > 2.4 ? (3 - toast[1]) / 0.6 : 1)
                UI.text(toast[0], UI.width * 0.5, y, 28, Vec4.new(1, 0.88, 0.6, a), 1)
                y = y + 38
                i = i + 1
            }
        }
    }

    // Level title card shown as a level begins.
    static drawCard(dt) {
        __card = __card + dt
        if (__card > 4) return
        var a = __card < 0.6 ? __card / 0.6 : (__card > 3 ? 1 - (__card - 3) : 1)
        var level = GameState.level
        var cy = UI.height * 0.3
        UI.rect(0, cy - 20, UI.width, 120, Vec4.new(0, 0, 0, 0.45 * a))
        UI.text(level.subtitle, UI.width * 0.5, cy - 8, 20, Vec4.new(0.85, 0.6, 1, a), 1)
        UI.text(level.title, UI.width * 0.5, cy + 16, 64, Vec4.new(1, 0.88, 0.65, a), 1)
    }

    static drawLoading() {
        var level = GameState.levels[__targetLevel]
        var w = UI.width
        var h = UI.height
        fullscreen(Vec4.new(0.02, 0.015, 0.03, 1))
        UI.rect(0, h * 0.5 - 90, w, 1, Vec4.new(0.85, 0.65, 0.35, 0.25))
        UI.rect(0, h * 0.5 + 90, w, 1, Vec4.new(0.85, 0.65, 0.35, 0.25))
        UI.text(level.subtitle, w * 0.5, h * 0.5 - 70, 20, Vec4.new(0.85, 0.6, 1, 1), 1)
        UI.text(level.title, w * 0.5, h * 0.5 - 44, 64, Vec4.new(1, 0.88, 0.65, 1), 1)
        UI.text(level.objective, w * 0.5, h * 0.5 + 40, 24, Vec4.new(0.85, 0.82, 0.78, 0.9), 1)

        var t = Math.min(__t / 1.6, 1)
        t = 1 - (1 - t) * (1 - t)
        UI.rect(w * 0.5 - 200, h - 120, 400, 6, Vec4.new(1, 1, 1, 0.08))
        UI.rect(w * 0.5 - 200, h - 120, 400 * t, 6, Vec4.new(0.85, 0.6, 1, 1))
        UI.text("TIP  " + level.tip, w * 0.5, h - 90, 20, Vec4.new(0.75, 0.72, 0.68, 0.8), 1)
    }

    static drawDeath() {
        var a = Math.min(__t / 1.2, 1)
        fullscreen(Vec4.new(0.08, 0, 0, a * 0.6))
        UI.text("YOU DIED", UI.width * 0.5, UI.height * 0.4, 64, Vec4.new(0.85, 0.1, 0.08, a), 1)
        if (__t > 1.5) {
            var p = 0.6 + (__clock * 3).sin * 0.3
            UI.text("Press R to rise again", UI.width * 0.5, UI.height * 0.4 + 80, 24, Vec4.new(1, 0.9, 0.8, p), 1)
        }
    }

    static drawVictory() {
        var a = Math.min(__t / 1.5, 1)
        fullscreen(Vec4.new(0.02, 0.015, 0.03, a * 0.85))
        var w = UI.width
        var y = UI.height * 0.3
        UI.text("THE BONE SANCTUM IS CLEANSED", w * 0.5, y - 30, 20, Vec4.new(0.85, 0.6, 1, a), 1)
        UI.text("Victory", w * 0.5, y, 64, Vec4.new(1, 0.85, 0.45, a), 1)

        var mins = (GameState.time / 60).floor
        var secs = (GameState.time % 60).floor
        var time = "%(mins):" + (secs < 10 ? "0" : "") + "%(secs)"
        var rows = [["Skeletons destroyed", "%(GameState.kills)"], ["Gold found", "%(GameState.gold)"], ["Time", time]]
        for (i in 0...rows.count) {
            var ry = y + 110 + i * 40
            UI.text(rows[i][0], w * 0.5 - 180, ry, 24, Vec4.new(0.85, 0.82, 0.78, a), 0)
            UI.text(rows[i][1], w * 0.5 + 180, ry, 24, Vec4.new(1, 0.88, 0.6, a), 2)
        }
        if (__t > 2) {
            var p = 0.6 + (__clock * 3).sin * 0.3
            UI.text("Press R to play again", w * 0.5, y + 260, 24, Vec4.new(1, 0.9, 0.8, p), 1)
        }
    }
}
