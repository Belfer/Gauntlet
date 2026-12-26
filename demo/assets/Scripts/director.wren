import "core" for Time, Data, DataTarget, Benchmark
import "device" for Input, Key, MouseButton, Screen, Players
import "math" for Math, Vec3, Vec4
import "graphics" for UI
import "audio" for Audio
import "framework" for Scene
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "render" for ForwardPipeline
import "shop" for Shop
import "waves" for Waves
import "tutorial" for Tutorial
import "settings" for Settings
import "dressing" for Dresser
import "dares" for Dares
import "achievements" for Achievements
import "prompts" for Prompts
import "bounty" for Bounty
import "network" for Network
import "online" for Online
import "camera" for ThirdPersonCamera

// Runs the game around the levels: HUD, loading screen between levels, death and victory.
// Everything here is drawn with the engine's UI layer, not ImGui.
class Director {
    static init() {
        Screen.cursor = "hidden" // the game draws its own reticle and menu pointer
        // The game opens on the title screen; later runs start on the hero picker.
        __state = GameState.hero == null ? "title" : "fadeIn"
        __menu = "title"
        __menuPick = 0
        __trainOnly = false
        // During the first runs the picker starts on a hero that hasn't won yet, so each gets a turn.
        var next = GameState.untriedHero
        __pick = next != null && !GameState.ascends ? GameState.heroes.indexOf(next) : 0
        __shown = null
        __reinforced = false
        __mouse = null
        __t = 0
        __card = 0
        __toasts = []
        __hurt = 0
        __shownHealth = 100
        __trailHealth = 100
        __targetLevel = null
        __loadFrames = 0
        __started = false
        __clock = 0
        __trueEnd = false
        // The next run is Vesper's Hoard rather than the story (picked on the title or the hero
        // picker once the true ending has opened it).
        __hoard = false
        __bossShown = 0
        __bossTrail = 1
        __gloom = 0
        __shopPick = 0
        __merchant = null
        __shopper = null
        __picks = {}
        __ready = {}
        __shownBy = {}
        __line = ""
        __address = Data.getString("Join Address", "127.0.0.1", DataTarget.player)
        // A saved address that can't have been typed (an older build saved "the host" in it).
        for (c in __address) {
            if (!"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.:-".contains(c)) __address = ""
        }
        __onlineKey = "host"
        __loaded = {}
        hookNetwork()
    }

    static state { __state }
    // Whether the run being picked (or played) is Vesper's Hoard.
    static hoard { __hoard == true }
    // False while the console is open, so the hero ignores the keys typed into it.
    static playing { (__state == "play" || __state == "fadeIn") && !GameState.consoleOpen }
    static shopping { __state == "shop" }
    static choosing { __state == "select" || __state == "title" || __state == "dares" || __state == "achievements" }

    static toast(text) {
        if (Online.isHost) Network.rpc(Director, "toast_", [text])
        // A client hears of some things twice (its own copy of a seal, and the host's word).
        if (Online.puppet && __toasts.any {|t| t[0] == text }) return
        if (__toasts.count >= 3) __toasts.removeAt(0)
        __toasts.add([text, 0])
    }

    static hurtFlash() { __hurt = 1 }

    // Menu input: the ui_* actions of the input map, from any device (keys, pads).
    static ui(action) { Input.isActionJustPressed(action) }
    // The buttons that start again after death or victory (a Prompts.hint token line).
    static again { Prompts.onPad ? "{ui_accept}" : "{ui_accept} or {retry}" }

    // A hero fell. With someone still standing they wait to be revived; the run ends when
    // the last one goes down.
    static heroDown(hero) {
        if (Online.puppet) return
        if (GameState.anyStanding) {
            toast("%(hero.member) is down! Stand by them to help them up")
            Sfx.play("hurt", 0.6)
            return
        }
        playerDied()
    }

    // Keeps each hero's health for the next level; a hero who is down gets up with a little.
    static keepHealth() {
        for (m in GameState.party) {
            if (m.obj != null) m.health = m.obj.health
            if (m.health <= 0 && GameState.coop) m.health = (m.maxHealth * 0.35).round
        }
    }

    // --- Flow ---

    static levelStarted() {
        System.print("Level %(GameState.levelIndex + 1): %(GameState.level.title)")
        GameState.markLevelStart()
        Bounty.markLevelStart()
        __reinforced = false
        __card = 0
        if (GameState.hero != null && GameState.inTraining) Tutorial.begin()
        __shownHealth = GameState.health
        __trailHealth = GameState.health
        // The ambience is a SoundSource in each level.
    }

    static completeLevel() {
        if (Online.puppet) return
        if (__state != "play") return
        if (GameState.inTraining) return finishTraining()
        Bounty.levelDone()
        if (GameState.inVaults && GameState.isLastLevel) return leaveVaults()

        if (GameState.isLastLevel) {
            System.print("Victory in %(GameState.time.round) s")
            var id = GameState.campaign.id
            if (id == "main" || id == "deep" || id == "hoard") {
                GameState.runsFinished = GameState.runsFinished + 1
                for (m in GameState.party) {
                    if (m.hero != null) GameState.markHeroWon(m.hero)
                }
                if (id == "hoard") {
                    __necroOpened = !GameState.vesperSlain
                    GameState.vesperSlain = true
                    Achievements.unlock("ACH_HOARD")
                } else {
                    Achievements.unlock(id == "deep" ? "ACH_TRUE_END" : "ACH_FIRST_VICTORY")
                }
                if (GameState.heroes.all {|h| GameState.heroWon(h) }) Achievements.unlock("ACH_ALL_HEROES")
                Dares.won()
            }
            // The true ending opens the last campaign: Vesper has been keeping count.
            __hoardOpened = id == "deep" && !GameState.hoardOpen
            if (id == "deep") GameState.hoardOpen = true
            // The bottom of the Deep is the true end of the story.
            __trueEnd = id == "deep"
            __state = "victory"
            __t = 0
            Time.scale = 0.0
            Audio.stopMusic(1)
            Sfx.stinger("victory")
            return
        }

        keepHealth()
        if (GameState.bloodMoon) Achievements.unlock("ACH_BLOOD_MOON")
        System.print("Level %(GameState.levelIndex + 1) complete")
        Sfx.stinger("level_complete")
        loadLevel(GameState.levelIndex + 1)
    }

    // Loads a level of any campaign (a Level from GameState.campaigns), e.g. a cheat warp.
    static warpTo(level) {
        if (Online.puppet) return
        if (__state == "fadeOut" || __state == "loading") return
        if (GameState.campaignById("vaults").levels.contains(level)) GameState.leaveForVaults()
        keepHealth()
        Time.scale = 0
        __targetLevel = level
        __state = "fadeOut"
        __t = 0
    }

    // The captive is rising (boss.wren): the hero stands and watches until he warps the level
    // away to the aerie.
    static beginAscension() {
        if (Online.puppet) return
        if (__state != "play") return
        __state = "ascend"
        __t = 0
        Audio.stopMusic(2)
    }

    // The demigod fell: the aerie gives way and the hero drops into the Deep.
    static descend() {
        if (Online.puppet) return
        if (__state != "play") return
        var first = !GameState.demigodSlain
        GameState.demigodSlain = true
        Achievements.unlock("ACH_UNCHAINED")
        toast("The aerie floor gives way...")
        if (first) toast("A new hero answers the call: the Highlander")
        Fx.shake(0.5)
        warpTo(GameState.campaignById("deep").levels[0])
    }

    // --- The merchant's shop ---

    // Opens the shop of a merchant (deep.wren); false if it can't open now.
    static openShop(merchant) {
        if (Online.puppet) return false
        if (__state != "play" || GameState.consoleOpen) return false
        __state = "shop"
        __t = 0
        __merchant = merchant
        __line = [
            "Gold spends the same down here.",
            "Don't ask where I got these.",
            "Still breathing? Good for business.",
            "Everything's for sale. Almost everything."
        ][Fx.rng.int(0, 4)]
        // The shop serves whoever opened it, with their gold.
        __shopper = GameState.acting
        Time.scale = 0
        Sfx.play("coins", 0.5)
        return true
    }

    // --- Pause ---

    static pauseItems {
        if (Online.isClient) return ["Resume", "Settings", "Leave the game", "Quit"]
        if (Online.isHost) return ["Resume", "Restart level", "Settings", "End the game", "Quit"]
        return pauseItemsAlone
    }
    static pauseItemsAlone { GameState.coop && !GameState.inTraining ? ["Resume", "Restart level", "Settings", "Leave the run", "Title screen", "Quit"] : ["Resume", "Restart level", "Settings", "Title screen", "Quit"] }
    static pauseWidth { 360 }
    static pauseY(i) { UI.height * 0.4 + i * 60 }

    static openPause() {
        __state = "pause"
        __t = 0
        __pausePick = 0
        __mouse = null
        if (!Online.active) Time.scale = 0
        Sfx.play("swing", 0.35)
    }

    static closePause() {
        __state = "play"
        __t = 0
        Time.scale = 1
        Sfx.play("swing", 0.3)
    }

    static updatePause() {
        if (GameState.consoleOpen) return
        var items = pauseItems
        var old = __pausePick
        if (ui("ui_up")) __pausePick = (__pausePick + items.count - 1) % items.count
        if (ui("ui_down")) __pausePick = (__pausePick + 1) % items.count

        var s = Screen.height > 0 ? UI.height / Screen.height : 1
        var mx = Input.getMouseX() * s
        var my = Input.getMouseY() * s
        var over = null
        var x = UI.width * 0.5 - pauseWidth * 0.5
        for (i in 0...items.count) {
            if (mx >= x && mx <= x + pauseWidth && my >= pauseY(i) && my <= pauseY(i) + 48) over = i
        }
        var moved = __mouse != null && (__mouse[0] - mx).abs + (__mouse[1] - my).abs > 2
        __mouse = [mx, my]
        if (moved && over != null) __pausePick = over
        if (__pausePick != old) Sfx.play("swing", 0.35)

        // A player whose pad was unplugged: the game waits for it (or another device) to come back.
        if (lostPlayers.count > 0) return
        if (__t > 0.15 && (ui("ui_cancel") || ui("pause"))) return closePause()
        var clicked = Input.getMouseButtonOnce(MouseButton.left) && over != null
        if (clicked) __pausePick = over
        if (__t < 0.15 || !(clicked || ui("ui_accept"))) return

        var item = items[__pausePick]
        if (item == "Resume") return closePause()
        if (item == "Restart level") {
            keepHealth()
            return retry()
        }
        if (item == "Settings") return openSettings("pause")
        if (item == "Leave the run") return leaveRun(clicked ? Input.keyboardMouse : Input.deviceThatJustPressed("ui_accept"))
        if (item == "Title screen") return restartRun("title")
        if (item == "Leave the game" || item == "End the game") return offline(item == "Leave the game" ? "You left the game" : "You ended the game")
        if (item == "Quit") Screen.quit()
    }

    // --- Benchmark: started with --bench (see Benchmark in core.wren) ---
    // The Barbarian, deathless, stands in each of these levels while the dead come for him;
    // each is measured for Benchmark.seconds once it has played for two seconds.

    static benchStops { [["Great Hall", "main", 0], ["Crypt", "main", 1], ["Bone Sanctum", "main", 2], ["The Breach", "deep", 0]] }

    static updateBenchmark(dt) {
        if (__bench == null) {
            __bench = 0
            __benchT = 0
            __benchOn = false
            __benchWarped = 0
            GameState.god = true
            Screen.vsync = false // measure the frame, not the display's refresh
            Benchmark.note("Settings: %(Settings.summary) (VSync off while measuring)")
        }
        if (__state == "title" || __state == "select") {
            // Once the title has the hero standing in the hall, start the run with them.
            __pick = 0
            if (__t > 1 && __shown == 0) startRun()
            return
        }
        if (__state != "play") {
            __benchT = 0
            return
        }
        __benchT = __benchT + dt
        var stop = benchStops[__bench]
        if (!__benchOn) {
            // The first stop is the hall the title shows; the others are warped to.
            if (__benchWarped != __bench) {
                __benchWarped = __bench
                warpTo(GameState.campaignById(stop[1]).levels[stop[2]])
                return
            }
            if (__benchT > 2) {
                Benchmark.begin(stop[0])
                __benchOn = true
                __benchT = 0
            }
        } else if (__benchT > Benchmark.seconds) {
            Benchmark.end()
            __benchOn = false
            __benchT = 0
            __bench = __bench + 1
            if (__bench >= benchStops.count) {
                __bench = benchStops.count - 1
                Benchmark.finish()
            }
        }
    }

    // --- Settings (graphics options for slower machines, see settings.wren) ---

    static settingsWidth { 640 }
    static settingsY(i) { UI.height * 0.2 + i * 46 }

    static openSettings(back) {
        __settingsBack = back
        __state = "settings"
        __t = back == "title" ? 1 : 0 // the title's backdrop is already dark: no fade
        __setPick = 0
        __mouse = null
        __fps = 0
        Sfx.play("swing", 0.35)
    }

    static closeSettings() {
        __state = __settingsBack
        __t = 1
        Sfx.play("swing", 0.3)
    }

    static updateSettings() {
        if (GameState.consoleOpen) return
        var rows = Settings.count + 1 // the options, then Back
        var old = __setPick
        if (ui("ui_up")) __setPick = (__setPick + rows - 1) % rows
        if (ui("ui_down")) __setPick = (__setPick + 1) % rows

        var s = Screen.height > 0 ? UI.height / Screen.height : 1
        var mx = Input.getMouseX() * s
        var my = Input.getMouseY() * s
        var x = UI.width * 0.5 - settingsWidth * 0.5
        var over = null
        for (i in 0...rows) {
            if (mx >= x && mx <= x + settingsWidth && my >= settingsY(i) && my <= settingsY(i) + 40) over = i
        }
        var moved = __mouse != null && (__mouse[0] - mx).abs + (__mouse[1] - my).abs > 2
        __mouse = [mx, my]
        if (moved && over != null) __setPick = over
        if (__setPick != old) Sfx.play("swing", 0.35)

        if (__t > 0.15 && ui("ui_cancel")) return closeSettings()
        if (__t < 0.15) return
        var back = __setPick == rows - 1
        var dir = 0
        if (ui("ui_left")) dir = -1
        if (ui("ui_right")) dir = 1
        var clicked = Input.getMouseButtonOnce(MouseButton.left) && over != null
        if (clicked) {
            __setPick = over
            back = over == rows - 1
            // The left third of a row steps back, the rest forward.
            dir = mx < x + settingsWidth * 0.62 ? -1 : 1
        }
        if (ui("ui_accept")) dir = 1
        if (dir == 0) return
        if (back) return closeSettings()
        Settings.step(__setPick, dir)
        Sfx.play("confirm", 0.5)
    }

    static drawSettings(dt) {
        var a = Math.min(__t / 0.2, 1)
        var w = UI.width
        fullscreen(Vec4.new(0.02, 0.012, 0.03, (__settingsBack == "title" ? 0.82 : 0.75) * a))
        UI.text("Settings", w * 0.5, settingsY(0) - 84, 56, Vec4.new(1, 0.88, 0.65, a), 1)
        UI.text("Lower these if the game runs slowly", w * 0.5, settingsY(0) - 26, 18, Vec4.new(0.85, 0.6, 1, 0.8 * a), 1)

        var x = w * 0.5 - settingsWidth * 0.5
        var rows = Settings.count + 1
        for (i in 0...rows) {
            var on = i == __setPick
            var y = settingsY(i) + (i == rows - 1 ? 14 : 0)
            UI.rect(x - 2, y - 2, settingsWidth + 4, 44, on ? Vec4.new(1, 0.75, 0.4, a) : Vec4.new(0.85, 0.65, 0.35, 0.25 * a))
            UI.rect(x, y, settingsWidth, 40, Vec4.new(0.03, 0.02, 0.04, (on ? 0.95 : 0.8) * a))
            var c = Vec4.new(1, 0.9, 0.75, a * (on ? 1 : 0.65))
            if (i == rows - 1) {
                UI.text("Back", w * 0.5, y + 7, 24, c, 1)
            } else {
                UI.text(Settings.name(i), x + 22, y + 7, 24, c, 0)
                var v = Settings.label(i)
                UI.text(on ? "<  %(v)  >" : v, x + settingsWidth - 22, y + 7, 24, on ? Vec4.new(1, 0.8, 0.45, a) : c, 2)
            }
        }

        // What the picked option does, and (beside the subtitle) how fast the game is running.
        var tipY = settingsY(rows) + 26
        if (__setPick < Settings.count) UI.text(Settings.tip(__setPick), w * 0.5, tipY, 20, Vec4.new(0.9, 0.85, 0.8, 0.85 * a), 1)
        if (dt > 0) __fps = __fps == 0 ? 1 / dt : __fps + (1 / dt - __fps) * Math.min(dt * 2, 1)
        UI.text("%((__fps).round) fps", x + settingsWidth, settingsY(0) - 26, 18, Vec4.new(0.7, 0.9, 0.7, 0.7 * a), 2)
        var p = 0.6 + (__clock * 3).sin * 0.3
        Prompts.hint(Prompts.onPad ? "{updown} pick   {leftright} change   {ui_cancel} back" : "{updown} pick   {leftright} or {click} change   {ui_cancel} back", w * 0.5, UI.height - 46, 20, Vec4.new(1, 0.9, 0.8, p * a), 1)
        drawReticle()
    }

    static drawPause() {
        var a = Math.min(__t / 0.2, 1)
        var w = UI.width
        fullscreen(Vec4.new(0.02, 0.012, 0.03, 0.7 * a))
        var title = GameState.onAerie ? GameState.aerie.title : GameState.level.title
        UI.text(title, w * 0.5, UI.height * 0.4 - 120, 20, Vec4.new(0.85, 0.6, 1, a), 1)
        UI.text("Paused", w * 0.5, UI.height * 0.4 - 94, 56, Vec4.new(1, 0.88, 0.65, a), 1)
        var x = w * 0.5 - pauseWidth * 0.5
        for (i in 0...pauseItems.count) {
            var on = i == __pausePick
            var y = pauseY(i)
            UI.rect(x - 2, y - 2, pauseWidth + 4, 52, on ? Vec4.new(1, 0.75, 0.4, a) : Vec4.new(0.85, 0.65, 0.35, 0.25 * a))
            UI.rect(x, y, pauseWidth, 48, Vec4.new(0.03, 0.02, 0.04, (on ? 0.95 : 0.8) * a))
            UI.text(pauseItems[i], w * 0.5, y + 10, 28, Vec4.new(1, 0.9, 0.75, a * (on ? 1 : 0.6)), 1)
        }
        var p = 0.6 + (__clock * 3).sin * 0.3
        var lost = lostPlayers
        if (lost.count > 0) {
            var names = lost.map {|m| m.name }.join(", ")
            UI.text("%(names): the pad was unplugged", w * 0.5, pauseY(pauseItems.count) + 14, 26, Vec4.new(1, 0.55, 0.45, a), 1)
            Prompts.hint("Plug it back in, or press {pad:ui_accept} / {key:ui_accept} on another device to take over", w * 0.5, pauseY(pauseItems.count) + 50, 20, Vec4.new(1, 0.9, 0.8, p * a), 1)
        } else {
            Prompts.hint(Prompts.onPad ? "{updown} and {ui_accept}   {ui_cancel} resume" : "{updown} and {ui_accept}, or {click}   {ui_cancel} resume", w * 0.5, pauseY(pauseItems.count) + 20, 20, Vec4.new(1, 0.9, 0.8, p * a), 1)
            if (Players.max > 1 && GameState.party.count < Players.max && !GameState.inTraining) {
                Prompts.hint("Another player? While playing, press {pad:join} on a pad (or {key:join}) to join", w * 0.5, pauseY(pauseItems.count) + 56, 18, Vec4.new(0.8, 0.6, 1, 0.8 * a), 1)
            }
        }
        drawReticle()
    }

    // Party members whose pad is unplugged and not yet taken over.
    static lostPlayers { GameState.party.where {|m| m.isDeviceLost }.toList }

    static closeShop() {
        __state = "play"
        __t = 0
        Time.scale = 1
        Sfx.play("swing", 0.3)
    }

    static playerDied() {
        if (Online.puppet) return
        if (__state != "play" && __state != "fadeIn") return
        __state = "dead"
        System.print(GameState.coop ? "The party fell on level %(GameState.levelIndex + 1)" : "The hero fell on level %(GameState.levelIndex + 1)")
        __t = 0
        Audio.stopMusic(2)
        Sfx.stinger("defeat")
    }

    // Loads a level of the campaign being played, by index.
    static loadLevel(index) { load(GameState.levels[index]) }

    static load(level) {
        if (Online.puppet) return
        __targetLevel = level
        __state = "fadeOut"
        __t = 0
        Time.scale = 0
    }

    // The level again, from its start; this works on the aerie too, which is in no campaign.
    static retry() {
        if (Online.puppet) return
        System.print("Retrying level %(GameState.levelIndex + 1)")
        Sfx.play("confirm")
        GameState.restoreLevelStart()
        Bounty.restoreLevelStart()
        load(GameState.level)
    }

    // A new run from the hero picker (or the title, with menu "title"): the story's first level.
    static restartRun() { restartRun("select") }
    static restartRun(menu) {
        if (Online.puppet) return
        // The host back on the title ends the online game.
        if (menu == "title" && Network.isActive) Network.leave()
        Sfx.play("confirm")
        Bounty.clear()
        __trueEnd = false
        __trainOnly = false
        __menu = menu
        __menuPick = 0
        // The title starts over with one player; the hero picker keeps who has joined.
        if (menu == "title") leaveParty()
        GameState.resetRun()
        Dares.clear()
        for (m in GameState.party) m.hero = null
        __ready = {}
        var next = GameState.untriedHero
        __pick = next != null && !GameState.ascends ? GameState.heroes.indexOf(next) : 0
        load(GameState.campaignById("main").levels[0])
    }

    // The last vault is won: the hero climbs back out to the story, keeping what they found.
    static leaveVaults() {
        if (Online.puppet) return
        var back = GameState.vaultReturn
        GameState.vaultReturn = null
        System.print("Vaults complete, back to %(back.title)")
        keepHealth()
        Sfx.stinger("level_complete")
        toast("You climb out of the Forgotten Vaults")
        load(back)
    }

    // --- Training ---

    // The hero leaves their training room (the stairs, or Tab): it's marked done, and the run
    // starts in the Great Hall. Training picked from the title goes back to the title.
    static finishTraining() {
        if (Online.puppet) return
        if (GameState.hero != null) GameState.markTrained(GameState.hero)
        Sfx.stinger("level_complete")
        if (__trainOnly) return restartRun("title")
        GameState.resetRun()
        load(GameState.campaignById("main").levels[0])
    }

    // --- Frame ---

    static update() {
        Dresser.update()
        var dt = Time.unscaledDeltaTime
        __t = __t + dt
        __clock = __clock + dt
        GameState.time = GameState.time + (__state == "play" ? dt : 0)
        // What players looking for a game see of ours.
        if (Network.isServer) Network.advertise(choosing ? "Picking heroes" : GameState.level.title)
        // Vesper's board: its news, once the level is in play.
        if (__state == "play" && Bounty.notices.count > 0) {
            for (line in Bounty.notices) toast(line)
            Bounty.notices.clear()
        }
        // Whether the console was open last frame: its closing Esc must not also pause.
        __consoleWas = __consoleNow == true
        __consoleNow = GameState.consoleOpen

        if (!__started) {
            __started = true
            levelStarted()
        }
        if (Online.puppet) updateClientParty()

        // Other players join on the hero picker with A / Enter, and during a run with Start / Enter
        // on a device nobody plays with (not for training, which is one hero's room).
        var midRun = __state == "play" && !GameState.inTraining && !GameState.consoleOpen
        Players.joining = Players.max > 1 && ((__state == "select" && !__trainOnly && !__askTrain) || midRun)
        Players.joinAction = midRun ? "join" : "ui_accept"
        Prompts.update()

        Fx.update(dt, (__state != "play" && __state != "fadeIn") || GameState.consoleOpen)
        updateGloom(dt)
        if (Benchmark.requested) updateBenchmark(dt)

        if (__state == "fadeOut") {
            drawWorldHud(dt)
            // Into the aerie the world burns away to violet light instead of black.
            var to = __targetLevel == GameState.aerie ? Vec4.new(0.75, 0.55, 1, 1) : Vec4.new(0, 0, 0, 1)
            fullscreen(Vec4.new(to.x, to.y, to.z, Math.min(__t / 0.5, 1)))
            if (__t >= 0.5) {
                __state = "loading"
                __t = 0
                __loadFrames = 0
            }

        } else if (__state == "loading") {
            drawLoading()
            __loadFrames = __loadFrames + 1
            // A warp out of death (the console) starts the heroes whole. Done here, once the
            // fallen heroes are gone: until then they keep writing their 0 back to the party.
            if (__loadFrames > 2) {
                for (m in GameState.party) {
                    if (m.health <= 0) {
                        m.health = m.maxHealth
                        if (m.obj != null) m.obj.health = m.maxHealth
                    }
                }
            }
            // Draw one frame of the loading screen before the (blocking) load starts.
            if (__loadFrames == 2) {
                GameState.clearScene()
                Fx.clear()
                Audio.stopMusic(0.5)
                Scene.load(__targetLevel.path)
            }
            if (__loadFrames > 2 && __t >= 1.6 && Online.puppet) {
                // A client tells the host it has the level, then shows what the host shows.
                if (!__sentLoaded) {
                    __sentLoaded = true
                    Network.rpc(Director, "loaded_", [__targetLevel.path])
                    levelStarted()
                }
                if (__clientState != null && __clientState != "fadeOut" && __clientState != "loading") {
                    __sentLoaded = false
                    __shown = null
                    __shownBy = {}
                    __state = "loading_done"
                    followTo(__clientState)
                }
            } else if (__loadFrames > 2 && __t >= 1.6 && clientsLoaded) {
                __loaded = {}
                __state = GameState.hero == null ? __menu : "fadeIn"
                __shown = null
                __shownBy = {}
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
                beginPlay()
            }

        } else if (__state == "play") {
            drawWorldHud(dt)
            if (GameState.inTraining) {
                var shut = !Tutorial.gateOpen
                Tutorial.update(dt)
                if (shut && Tutorial.gateOpen) toast("Well done. The arena gate rumbles open")
                Tutorial.draw(28, 180, 320, __clock)
                if (!GameState.consoleOpen && Input.getKeyOnce(Key.tab)) finishTraining()
            }
            // Esc or Start pauses (not on the frame the console closed with it), and so does a
            // pad coming unplugged.
            // A device pressing Start to join this frame doesn't pause.
            var joined = __state == "play" && !GameState.inTraining && !Online.puppet && updatePlayJoins()
            if (__state == "play" && !joined && !GameState.consoleOpen && !__consoleWas && ui("pause")) openPause()
            if (__state == "play" && lostPlayers.count > 0) openPause()

        } else if (__state == "pause") {
            drawWorldHud(dt)
            updatePause()
            if (__state == "pause") drawPause()

        } else if (__state == "settings") {
            if (__settingsBack == "pause") drawWorldHud(dt)
            updateSettings()
            if (__state == "settings") drawSettings(dt)

        } else if (__state == "shop") {
            drawWorldHud(dt)
            GameState.acting = __shopper
            updateShop()
            // Online, the shop shows on its shopper's screen; the others wait while they trade.
            if (Online.isLocal(shopperOrLead)) {
                drawShop()
            } else {
                drawShopWait()
            }
            GameState.acting = null

        } else if (__state == "ascend") {
            drawWorldHud(dt)
            // The edges darken while violet light gathers in the middle.
            var k = Math.min(__t / 4, 1)
            for (i in 0...6) {
                var s = 30 + i * 30
                var a = Vec4.new(0.08, 0, 0.15, k * 0.5 * (1 - i / 6))
                UI.rect(0, 0, UI.width, s, a)
                UI.rect(0, UI.height - s, UI.width, s, a)
                UI.rect(0, 0, s, UI.height, a)
                UI.rect(UI.width - s, 0, s, UI.height, a)
            }
            fullscreen(Vec4.new(0.6, 0.35, 1, k * k * 0.25))

        } else if (__state == "title") {
            if (!adoptSession()) {
                updateTitle()
                drawTitle()
            }

        } else if (__state == "select") {
            if (Online.puppet) {
                updateClientSelect()
            } else {
                updateSelect()
            }
            if (__state == "select") drawSelect()

        } else if (__state == "online") {
            updateOnline()
            if (__state == "online") drawOnline()

        } else if (__state == "joining") {
            updateJoining()
            if (__state == "joining") drawJoining()

        } else if (__state == "dares") {
            updateDares()
            if (__state == "dares") drawDares()

        } else if (__state == "achievements") {
            updateAchievements()
            if (__state == "achievements") drawAchievements()

        } else if (__state == "dead") {
            drawWorldHud(dt)
            drawDeath()
            if (__t > 1.5 && !Online.puppet && !GameState.consoleOpen && (Input.getKeyOnce(Key.r) || ui("ui_accept") || Input.getMouseButtonOnce(MouseButton.left))) retry()

        } else if (__state == "victory") {
            drawVictory()
            if (__t > 2 && !Online.puppet && !GameState.consoleOpen && (Input.getKeyOnce(Key.r) || ui("ui_accept"))) {
                // The true end carries the party on into Vesper's Hoard.
                if (__trueEnd && GameState.hoardOpen) {
                    enterHoard()
                } else {
                    restartRun()
                }
            }
            if (__t > 2 && !Online.puppet && !GameState.consoleOpen && ui("ui_cancel")) restartRun("title")
        }
        drawAchievementPopups(dt)
        if (Online.isHost) syncFollowers(dt)
    }

    // The Deep is dark beyond the hero's light; tells the render pipeline where they are.
    static updateGloom(dt) {
        // The Torchless dare brings the dark to every level of the run.
        var dark = Dares.on("torchless") && !GameState.inTraining ? Math.max(GameState.gloom, 0.8) : GameState.gloom
        var want = __state == "loading" || choosing ? 0 : dark
        __gloom = Math.damp(__gloom, want, 3, dt)
        ForwardPipeline.gloom = __gloom
        // A blood moon reddens everything.
        __moon = Math.damp(__moon == null ? 0 : __moon, GameState.bloodMoon && __state == "play" ? 1 : 0, 2, dt)
        ForwardPipeline.tint = Vec4.new(1.25, 0.6, 0.55, 0.55 * __moon)
        // Lit around the heroes: the middle of the party.
        var heroes = GameState.heroObjects
        if (heroes.count > 0 && UI.width > 0) {
            var c = Vec3.new(0, 0, 0)
            for (h in heroes) c = c + h.transform.position
            var s = UI.worldToScreen(c / heroes.count + Vec3.up)
            if (s.z > 0) ForwardPipeline.focus = Vec4.new(s.x / UI.width, 1 - s.y / UI.height, UI.width / UI.height, 0)
        }
    }

    // --- Shop ---

    static shopRow { Shop.items.count > 6 ? 54 : 66 }
    static shopWidth { 620 }
    static shopTop { UI.height * 0.5 - (Shop.items.count * shopRow + 150) * 0.5 }

    // Whoever is trading (the lead when nobody in particular opened it).
    static shopperOrLead { __shopper != null ? __shopper : GameState.lead }

    static updateShop() {
        if (GameState.consoleOpen) return
        var who = shopperOrLead
        // Online, a client only shows the host's shop; its shopper's mouse goes there as picks
        // (their keys and pad reach the host with the rest of their input).
        if (Online.puppet) return updateClientShop(who)
        // The shopper left the game mid-trade.
        if (Online.isHost && !GameState.party.contains(who)) return closeShop()
        var items = Shop.items
        var old = __shopPick
        if (who.justPressed("ui_up")) __shopPick = (__shopPick + items.count - 1) % items.count
        if (who.justPressed("ui_down")) __shopPick = (__shopPick + 1) % items.count

        // The mouse picks the row under it (this machine's mouse: only for a shopper here).
        var mouse = Online.isLocal(who)
        var over = null
        if (mouse) {
            var m = shopMouse()
            over = m[0]
            if (m[1] && over != null) __shopPick = over
        }
        if (__shopPick != old) Sfx.play("swing", 0.25)

        var clicked = mouse && who.hasMouse && Input.getMouseButtonOnce(MouseButton.left) && over != null
        if (clicked) __shopPick = over
        // The interact press that opened it waits a moment, so the same press doesn't buy or close.
        // (On a pad the same button interacts and accepts: there it buys, and B leaves.)
        var accept = who.justPressed("ui_accept")
        if (clicked || (__t > 0.25 && accept)) shopBuy()
        if (__t > 0.25 && ((who.justPressed("interact") && !accept) || who.justPressed("ui_cancel") || who.justPressed("potion"))) closeShop()
    }

    // The shop row under the mouse (or null), and whether the mouse moved since last frame.
    static shopMouse() {
        var s = Screen.height > 0 ? UI.height / Screen.height : 1
        var mx = Input.getMouseX() * s
        var my = Input.getMouseY() * s
        var x = UI.width * 0.5 - shopWidth * 0.5
        var over = null
        for (i in 0...Shop.items.count) {
            var y = shopTop + 96 + i * shopRow
            if (mx >= x && mx <= x + shopWidth && my >= y && my < y + shopRow - 6) over = i
        }
        var moved = __mouse != null && (__mouse[0] - mx).abs + (__mouse[1] - my).abs > 2
        __mouse = [mx, my]
        return [over, moved]
    }

    // Host: buys the picked item for the shopper.
    static shopBuy() {
        // With the shopper's purse (an RPC from their machine runs outside the shop's frame).
        var was = GameState.acting
        GameState.acting = __shopper
        var ok = Shop.buy(Shop.items[__shopPick])
        GameState.acting = was
        if (ok && __merchant != null && __merchant.isValid) __merchant.sold()
        // A shopper on another machine hears it there.
        if (Online.isHost && !Online.isLocal(shopperOrLead)) Network.rpc(Director, "shopSound_", [ok])
    }

    // --- The shop online ---

    // Client: the shopper here picks rows with the mouse and buys with a click.
    static updateClientShop(who) {
        if (!Online.isLocal(who)) return
        var m = shopMouse()
        if (m[1] && m[0] != null && m[0] != __shopPick) {
            __shopPick = m[0]
            Sfx.play("swing", 0.25)
            Network.rpcId(1, Director, "shopInput_", [__shopPick, false])
        }
        if (who.hasMouse && Input.getMouseButtonOnce(MouseButton.left) && m[0] != null) {
            __shopPick = m[0]
            Network.rpcId(1, Director, "shopInput_", [__shopPick, true])
        }
    }

    // Host: a client's shopper pointed at a row (buy: and clicked it).
    #!rpc(mode = "any")
    static shopInput_(pick, buy) {
        if (!Online.isHost || __state != "shop" || pick < 0 || pick >= Shop.items.count) return
        var who = shopperOrLead
        if (who.pad == null || who.pad.peer != Network.remoteSender) return
        __shopPick = pick
        if (buy) shopBuy()
    }

    // Client: the host sold the shopper here something (or couldn't).
    #!rpc
    static shopSound_(bought) {
        if (__state != "shop" || !Online.isLocal(shopperOrLead)) return
        if (bought) {
            Sfx.play("coins")
            Sfx.play("confirm", 0.6)
        } else {
            Sfx.play("denied")
        }
    }

    // While another player trades: who it is, over the frozen world.
    static drawShopWait() {
        var a = Math.min(__t / 0.2, 1)
        var who = shopperOrLead
        var c = who.color
        var cy = UI.height * 0.2
        UI.rect(0, cy - 14, UI.width, 70, Vec4.new(0, 0, 0, 0.5 * a))
        UI.text("%(who) is trading with Vesper", UI.width * 0.5, cy, 30, Vec4.new(c.x, c.y, c.z, a), 1)
    }

    static drawShop() {
        var a = Math.min(__t / 0.2, 1)
        var items = Shop.items
        var w = shopWidth
        var h = items.count * shopRow + 150
        var x = UI.width * 0.5 - w * 0.5
        var y = shopTop
        fullscreen(Vec4.new(0, 0, 0, 0.45 * a))
        UI.rect(x - 2, y - 2, w + 4, h + 4, Vec4.new(0.85, 0.65, 0.35, 0.45 * a))
        UI.rect(x, y, w, h, Vec4.new(0.03, 0.02, 0.04, 0.94 * a))
        UI.text("VESPER'S WARES", x + 24, y + 18, 30, Vec4.new(1, 0.85, 0.6, a), 0)
        if (GameState.coop) {
            var c = GameState.acting.color
            UI.text("%(GameState.acting)", x + w - 170, y + 22, 22, Vec4.new(c.x, c.y, c.z, a), 2)
        }
        if (Bounty.spec != null) {
            // The board instead of his patter while a bounty is up.
            var line = Bounty.done ? "Bounty paid: %(Bounty.text)" : "Bounty: %(Bounty.text)  %(Bounty.count)/%(Bounty.goal)  (+%(Bounty.reward) gold)"
            UI.text(line, x + 24, y + 56, 18, Bounty.done ? Vec4.new(0.6, 0.85, 0.5, 0.9 * a) : Vec4.new(1, 0.75, 0.4, 0.95 * a), 0)
        } else {
            UI.text("\"" + __line + "\"", x + 24, y + 56, 18, Vec4.new(0.8, 0.6, 1, 0.9 * a), 0)
        }
        UI.rect(x + w - 150, y + 25, 14, 14, Vec4.new(1, 0.78, 0.25, a))
        UI.text("%(GameState.gold)", x + w - 24, y + 18, 28, Vec4.new(1, 0.85, 0.45, a), 2)

        for (i in 0...items.count) {
            var item = items[i]
            var ry = y + 96 + i * shopRow
            var on = i == __shopPick
            var price = Shop.price(item)
            var why = Shop.reason(item)
            var afford = price != null && GameState.gold >= price
            var ok = why == null && afford
            if (on) UI.rect(x + 12, ry - 4, w - 24, shopRow - 6, Vec4.new(0.85, 0.65, 0.35, 0.16 * a))
            if (on) UI.rect(x + 12, ry - 4, 4, shopRow - 6, Vec4.new(1, 0.8, 0.45, a))
            var dim = ok ? 1 : 0.5
            UI.text(Shop.name(item), x + 30, ry, 24, Vec4.new(1, 0.9, 0.75, a * dim), 0)
            Prompts.hint(Shop.blurb(item), x + 30, ry + 30, 16, Vec4.new(0.85, 0.82, 0.78, 0.85 * a * dim), 0, Prompts.deviceOf(GameState.acting))
            if (why != null) {
                UI.text(why, x + w - 30, ry + 6, 18, Vec4.new(0.7, 0.66, 0.6, 0.8 * a), 2)
            } else {
                var c = afford ? Vec4.new(1, 0.85, 0.45, a) : Vec4.new(1, 0.4, 0.35, a)
                UI.text("%(price)", x + w - 30, ry + 2, 26, c, 2)
                UI.rect(x + w - 30 - UI.textWidth("%(price)", 26) - 22, ry + 10, 12, 12, Vec4.new(1, 0.78, 0.25, a * (afford ? 1 : 0.5)))
            }
        }
        var sd = Prompts.deviceOf(GameState.acting)
        var hint = sd < 0 ? "{updown} choose     {ui_accept} or {click} buy     {interact} leave" : "{updown} choose     {ui_accept} buy     {ui_cancel} leave"
        Prompts.hint(hint, UI.width * 0.5, y + h - 38, 18, Vec4.new(0.95, 0.85, 0.7, 0.75 * a), 1, sd)
        drawReticle()
    }

    // --- Hero picker ---

    // The cards shrink to fit the screen as heroes are added.
    static cardWidth {
        var n = GameState.heroes.count
        return Math.min(300, ((UI.width - 48 - cardGap * (n - 1)) / n).floor)
    }
    static cardHeight { 220 }
    static cardGap { GameState.heroes.count > 4 ? 16 : 24 }

    // Left edge of card i, centred on screen.
    static cardX(i) {
        var n = GameState.heroes.count
        var total = cardWidth * n + cardGap * (n - 1)
        return UI.width * 0.5 - total * 0.5 + i * (cardWidth + cardGap)
    }
    static cardY { UI.height - cardHeight - 70 }

    static updateSelect() {
        if (GameState.consoleOpen) return
        if (__askTrain) return updateAskTrain()
        if (updateJoins()) return
        if (GameState.coop) return updateCoopSelect()
        var heroes = GameState.heroes
        var count = heroes.count
        var old = __pick

        if (ui("ui_left")) __pick = (__pick + count - 1) % count
        if (ui("ui_right")) __pick = (__pick + 1) % count
        if (ui("ui_up") || ui("ui_down")) toggleHoard()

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

        // The highlighted hero stands at the start point (a locked one isn't shown).
        if (GameState.spawn != null && __shown != __pick && heroes[__pick].unlocked) {
            __shown = __pick
            GameState.spawnHero(heroes[__pick])
            Fx.dust(GameState.spawn[0])
        }

        var clicked = Input.getMouseButtonOnce(MouseButton.left) && over != null
        if (clicked) __pick = over
        var confirm = __t > 0.3 && (clicked || ui("ui_accept"))
        if (confirm && !heroes[__pick].unlocked) {
            Sfx.play("block", 0.5)
            Fx.shake(0.05)
            confirm = false
        }
        // Back to the title.
        if (!confirm && ui("ui_cancel")) return backToTitle()
        // From Training, any pick goes to their training room. A hero's first pick in a run
        // asks whether to train first or go straight in.
        if (confirm && __trainOnly) return startTraining()
        if (confirm && !Online.active && !__hoard && !GameState.trained(heroes[__pick])) {
            Sfx.play("confirm")
            __askTrain = true
            __askPick = 0
            __askT = 0
            return
        }
        if (confirm) beginRun()
    }

    static backToTitle() {
        if (Network.isActive) Network.leave()
        __state = "title"
        __t = 0
        __trainOnly = false
        leaveParty()
        Sfx.play("swing", 0.35)
    }

    // --- Local co-op on the hero picker ---
    // The device that chose New Run is the first player. While the picker is up, any other
    // device pressing A / Enter (ui_accept) joins, up to the Max Players setting (Players does
    // the joining); each player picks a hero and readies up, and the run starts once all are ready.

    // A new party of one: the player on this device.
    static startParty(device) {
        Players.leaveAll()
        Players.join(device)
        var pads = Players.list
        if (pads.count > 0) {
            GameState.setParty(pads)
        } else {
            GameState.soloParty()
        }
        __picks = {}
        __ready = {}
        __shownBy = {}
    }

    // Back to one player on any device.
    static leaveParty() {
        Players.leaveAll()
        GameState.soloParty()
        __picks = {}
        __ready = {}
        __shownBy = {}
    }

    // Takes in players who joined or left this frame. True when someone did: that frame's
    // presses were theirs, not picks.
    static updateJoins() {
        var changed = false
        for (i in 0...Players.max) {
            if (Players.joined(i) || Players.left(i)) changed = true
        }
        if (!changed) return false
        var wasCoop = GameState.coop
        var before = GameState.party.toList
        GameState.setParty(Players.list)
        if (__picks == null) __picks = {}
        if (__ready == null) __ready = {}
        if (__shownBy == null) __shownBy = {}
        if (!wasCoop && GameState.coop) {
            // The first player's highlighted hero is already standing.
            __picks[0] = __pick
            __shownBy[0] = __shown
        }
        for (m in GameState.party) {
            if (!before.contains(m)) {
                __picks[m.slot] = freePick
                __ready[m.slot] = false
                __shownBy[m.slot] = null
                toast("%(m) joined")
                Sfx.play("confirm", 0.7)
                m.rumble(0.4, 0.4, 0.25)
                if (m.pad != null) m.pad.setPadLight(m.color.x, m.color.y, m.color.z)
            }
        }
        for (m in before) {
            if (!GameState.party.contains(m)) {
                toast("%(m) left")
                __ready[m.slot] = false
                __shownBy[m.slot] = null
            }
        }
        if (wasCoop && !GameState.coop) {
            __pick = __picks[0] != null ? __picks[0] : __pick
            __shown = __shownBy[0]
        }
        return true
    }

    // The player on this device leaves the run (from the pause menu): their hero, purse and
    // lantern go with them. The first player stays; they can end the run from the title instead.
    static leaveRun(device) {
        var m = GameState.party.where {|o| o.device == device }.toList
        m = m.count > 0 ? m[0] : null
        if (m == null) return
        if (m == GameState.lead) {
            Sfx.play("block", 0.5)
            toast("%(m) leads the party: choose Title screen to end the run")
            return
        }
        if (m.pad != null) Players.leave(m.pad.index)
        GameState.setParty(Players.list)
        if (__picks != null) __picks.remove(m.slot)
        if (__ready != null) __ready.remove(m.slot)
        if (__shownBy != null) __shownBy.remove(m.slot)
        toast("%(m) left the run")
        System.print("%(m) left the run")
        __pausePick = 0
        closePause()
    }

    // --- Joining during a run ---
    // Start / Enter on a device no player uses joins the run (Players' join action is "join" while
    // playing; a player's own Start still pauses). Playing alone, the one player is whoever touches the controls: their seat in
    // Players moves to the device they last played with, so only another device joins.
    static playActions { ["move_left", "move_right", "move_up", "move_down", "attack", "dodge", "interact", "potion"] }

    // True when a player joined or left this frame.
    static updatePlayJoins() {
        if (Players.max < 2) return false
        if (!GameState.coop) {
            var seat = Players.list
            for (a in playActions) {
                var d = Input.deviceThatJustPressed(a)
                if (d != Input.noDevice && (seat.count == 0 || seat[0].device != d)) {
                    Players.leaveAll()
                    Players.join(d)
                    GameState.lead.pad = Players.list[0]
                    break
                }
            }
        }
        var changed = false
        for (i in 0...Players.max) {
            if (Players.joined(i) || Players.left(i)) changed = true
        }
        // Someone came or went while the run stood still (paused, trading): the roster and the
        // party differ.
        if (!changed && Players.list.count > 1) changed = !partyMatches
        if (!changed) return false
        var before = GameState.party.toList
        var list = Players.list
        // A seat change of the one player is not someone new.
        if (before.count == 1 && list.count == 1) {
            GameState.lead.pad = list[0]
            return false
        }
        // The first to join a lone player's run: the lone player keeps their seat.
        if (before.count == 1 && before[0].pad == null && list.count > 0) before[0].pad = list[0]
        GameState.setParty(list)
        for (m in GameState.party) {
            if (!before.contains(m)) joinRun(m)
        }
        for (m in before) {
            if (!GameState.party.contains(m)) toast("%(m) left")
        }
        return true
    }

    // Whether the party is the players in Players, seat for seat.
    static partyMatches {
        var list = Players.list
        var party = GameState.party
        if (list.count != party.count) return false
        for (i in 0...list.count) {
            if (party[i].pad == null || party[i].pad.index != list[i].index) return false
        }
        return true
    }

    // A player joins the run under way: a hero nobody else plays, a fresh purse and belt (and
    // the run's dares), beside the nearest standing hero.
    static joinRun(m) {
        var heroes = GameState.heroes
        var used = GameState.party.where {|o| o != m && o.hero != null }.map {|o| heroes.indexOf(o.hero) }.toList
        var pick = -1
        for (i in 0...heroes.count) {
            if (pick < 0 && heroes[i].unlocked && !used.contains(i)) pick = i
        }
        if (pick < 0) pick = used.count > 0 ? used[0] : 0
        m.hero = heroes[pick]
        if (__picks == null) __picks = {}
        if (__ready == null) __ready = {}
        if (__shownBy == null) __shownBy = {}
        __picks[m.slot] = pick
        __ready[m.slot] = false
        __shownBy[m.slot] = null
        Dares.apply(m)
        m.markLevelStart()

        var near = null
        for (o in GameState.party) {
            if (near == null && o != m && o.standing) near = o.obj
        }
        var obj = GameState.spawnHero(m, m.hero)
        if (obj != null && near != null) {
            obj.transform.position = near.transform.position + near.transform.rotation * Vec3.new(0.9, 0, -0.5)
            obj.transform.rotation = near.transform.rotation
        }
        if (obj != null) Fx.bigDust(obj.transform.position, 10)
        toast("%(m) joins as the %(m.hero.name)")
        Sfx.play("confirm", 0.7)
        m.rumble(0.4, 0.4, 0.25)
        if (m.pad != null) m.pad.setPadLight(m.color.x, m.color.y, m.color.z)
        System.print("%(m) joined the run as the %(m.hero.name)")
    }

    // The member other than slot k who is ready with hero i, or null.
    static takenBy(i, k) {
        for (m in GameState.party) {
            if (m.slot != k && __ready[m.slot] == true && __picks[m.slot] == i) return m
        }
        return null
    }

    // Whether slot k may ready with hero i: it is open, and nobody else is ready with it (unless
    // every open hero is taken, when two may play the same one).
    static canTake(i, k) {
        var heroes = GameState.heroes
        if (!heroes[i].unlocked) return false
        if (takenBy(i, k) == null) return true
        for (j in 0...heroes.count) {
            if (heroes[j].unlocked && takenBy(j, k) == null) return false
        }
        return true
    }

    // The next hero from `from` in direction dir that slot k could take (locked ones show too).
    static stepPick(k, from, dir) {
        var count = GameState.heroes.count
        var i = from
        for (n in 0...count) {
            i = (i + dir + count) % count
            if (takenBy(i, k) == null || canTake(i, k)) return i
        }
        return from
    }

    // The first open hero nobody has picked yet (or the first open one).
    static freePick {
        var heroes = GameState.heroes
        for (i in 0...heroes.count) {
            if (heroes[i].unlocked && !__picks.values.contains(i)) return i
        }
        for (i in 0...heroes.count) {
            if (heroes[i].unlocked) return i
        }
        return 0
    }

    static updateCoopSelect() {
        var heroes = GameState.heroes
        var count = heroes.count
        var s = Screen.height > 0 ? UI.height / Screen.height : 1
        var mx = Input.getMouseX() * s
        var my = Input.getMouseY() * s
        var over = null
        for (i in 0...count) {
            if (mx >= cardX(i) && mx <= cardX(i) + cardWidth && my >= cardY - 12 && my <= cardY + cardHeight) over = i
        }
        var moved = __mouse != null && (__mouse[0] - mx).abs + (__mouse[1] - my).abs > 2
        __mouse = [mx, my]

        var lead = GameState.lead
        if (lead != null && Online.isLocal(lead) && (lead.justPressed("ui_up") || lead.justPressed("ui_down"))) toggleHoard()

        var leaving = []
        for (m in GameState.party) {
            var k = m.slot
            if (__picks[k] == null) __picks[k] = freePick
            if (__ready[k] == true) {
                if (m.justPressed("ui_cancel")) {
                    __ready[k] = false
                    Sfx.play("swing", 0.35)
                }
            } else {
                var old = __picks[k]
                // Left / right pass over heroes someone else is ready with.
                if (m.justPressed("ui_left")) __picks[k] = stepPick(k, old, -1)
                if (m.justPressed("ui_right")) __picks[k] = stepPick(k, old, 1)
                var clicked = false
                if (m.hasMouse) {
                    if (moved && over != null && takenBy(over, k) == null) __picks[k] = over
                    clicked = Input.getMouseButtonOnce(MouseButton.left) && over != null
                    if (clicked) __picks[k] = over
                }
                if (__picks[k] != old) Sfx.play("swing", 0.35)
                if (__t > 0.3 && (clicked || m.justPressed("ui_accept"))) {
                    if (canTake(__picks[k], k)) {
                        __ready[k] = true
                        Sfx.play("confirm", 0.7)
                        m.rumble(0.3, 0.2, 0.15)
                    } else {
                        Sfx.play("block", 0.5)
                    }
                } else if (m.justPressed("ui_cancel")) {
                    // Anyone but the first player leaves; the first goes back to the title.
                    if (m == GameState.lead) return backToTitle()
                    leaving.add(m)
                }
            }
            // Their highlighted hero stands beside the others.
            var pick = __picks[k]
            if (GameState.spawn != null && __shownBy[k] != pick && heroes[pick].unlocked) {
                __shownBy[k] = pick
                GameState.spawnHero(m, heroes[pick])
                Fx.dust(GameState.spawn[0] + GameState.spawnOffset(k))
            }
        }
        // Someone readied on the hero another player has highlighted: that player moves on.
        for (m in GameState.party) {
            var k = m.slot
            if (__ready[k] != true && !canTake(__picks[k], k) && heroes[__picks[k]].unlocked) {
                __picks[k] = stepPick(k, __picks[k], 1)
            }
        }
        for (m in leaving) {
            if (m.pad != null) Players.leave(m.pad.index)
        }
        if (leaving.count > 0) return

        var all = true
        for (m in GameState.party) {
            if (__ready[m.slot] != true) all = false
        }
        if (all) beginRun()
    }

    static startTraining() {
        GameState.hero = GameState.heroes[__pick]
        Sfx.play("confirm")
        load(GameState.hero.training)
    }

    static startRun() {
        var heroes = GameState.heroes
        if (GameState.coop) {
            for (m in GameState.party) {
                var pick = __picks[m.slot]
                m.hero = heroes[pick]
                if (__shownBy[m.slot] != pick || m.obj == null) GameState.spawnHero(m, m.hero)
            }
            System.print("Co-op run: " + GameState.party.map {|m| "%(m) %(m.hero.name)" }.join(", "))
        } else {
            if (__shown != __pick) GameState.spawnHero(heroes[__pick])
            GameState.hero = heroes[__pick]
        }
        __ready = {}
        Dares.begin()
        Bounty.post()
        Sfx.play("confirm")
        Fx.bigDust(GameState.spawn != null ? GameState.spawn[0] : Vec3.zero, 16)
        if (__hoard) return startHoard()
        __state = "play"
        __t = 0
        __card = 0
        beginPlay()
    }

    // Vesper's Hoard starts in the Counting House, not the hall the heroes were picked in. Each
    // hero is staked for it, the way a merchant extends credit: gold, potions, and one thing off
    // the shelf.
    static startHoard() {
        System.print("Vesper's Hoard: " + GameState.party.map {|m| m.hero.name }.join(", "))
        for (m in GameState.party) {
            GameState.acting = m
            GameState.gold = GameState.gold + 40
            if (!Dares.on("dry")) GameState.potions = GameState.potions + 2
            Shop.give(Shop.strongboxItem)
            GameState.acting = null
        }
        __card = 0
        load(GameState.campaignById("hoard").levels[0])
    }

    // From the true victory straight into Vesper's Hoard: the same party and heroes, on a fresh
    // run staked the way the hero picker stakes it (startHoard).
    static enterHoard() {
        if (Online.puppet) return
        Sfx.play("confirm")
        Bounty.clear()
        __trueEnd = false
        __hoardOpened = false
        __hoard = true
        __ready = {}
        GameState.resetRun()
        Dares.clear()
        Bounty.post()
        startHoard()
    }

    // Up / down on the hero picker switch the run between the story and Vesper's Hoard, once
    // it is open.
    static toggleHoard() {
        if (!GameState.hoardOpen || __trainOnly || __askTrain || Online.puppet) return
        __hoard = !__hoard
        Sfx.play("swing", 0.5)
        Fx.shake(0.04)
    }

    // --- Dares (dares.wren): handicaps for the run, offered once the story has been won ---

    static dareWidth { 680 }
    static dareY(i) { UI.height * 0.2 + i * 58 + (i == Dares.all.count ? 16 : 0) }

    // The hero is picked: the dares first, once there are any to offer, then the run.
    static beginRun() {
        if (!Dares.unlocked || Online.active) return startRun()
        Sfx.play("confirm")
        __state = "dares"
        __t = 0
        __darePick = Dares.all.count // on "Begin the run"
        __mouse = null
    }

    static updateDares() {
        if (GameState.consoleOpen) return
        var rows = Dares.all.count + 1
        var old = __darePick
        if (ui("ui_up")) __darePick = (__darePick + rows - 1) % rows
        if (ui("ui_down")) __darePick = (__darePick + 1) % rows

        var s = Screen.height > 0 ? UI.height / Screen.height : 1
        var mx = Input.getMouseX() * s
        var my = Input.getMouseY() * s
        var x = UI.width * 0.5 - dareWidth * 0.5
        var over = null
        for (i in 0...rows) {
            if (mx >= x && mx <= x + dareWidth && my >= dareY(i) && my <= dareY(i) + 50) over = i
        }
        var moved = __mouse != null && (__mouse[0] - mx).abs + (__mouse[1] - my).abs > 2
        __mouse = [mx, my]
        if (moved && over != null) __darePick = over
        if (__darePick != old) Sfx.play("swing", 0.35)

        // Esc / B: back to the heroes (in co-op everyone readies up again).
        if (__t > 0.15 && ui("ui_cancel")) {
            __state = "select"
            __ready = {}
            __t = 1
            Sfx.play("swing", 0.35)
            return
        }
        var clicked = Input.getMouseButtonOnce(MouseButton.left) && over != null
        if (clicked) __darePick = over
        if (__t < 0.25 || !(clicked || ui("ui_accept"))) return
        if (__darePick == rows - 1) return startRun()
        var id = Dares.all[__darePick]
        Dares.toggle(id)
        Sfx.play(Dares.on(id) ? "confirm" : "swing", Dares.on(id) ? 0.6 : 0.35)
        if (Dares.on(id)) Fx.shake(0.04)
    }

    static drawDares() {
        var a = Math.min(__t / 0.25, 1)
        var w = UI.width
        fullscreen(Vec4.new(0.02, 0.012, 0.03, 0.72 * a))
        UI.text("Dares", w * 0.5, dareY(0) - 100, 56, Vec4.new(1, 0.88, 0.65, a), 1)
        UI.text("Make the run harder for gold up front. They say a dared run finds things others don't.", w * 0.5, dareY(0) - 36, 18, Vec4.new(0.85, 0.6, 1, 0.85 * a), 1)
        var x = w * 0.5 - dareWidth * 0.5
        var ids = Dares.all
        for (i in 0..ids.count) {
            var on = i == __darePick
            var y = dareY(i)
            var picked = i < ids.count && Dares.on(ids[i])
            var edge = on ? Vec4.new(1, 0.75, 0.4, a) : (picked ? Vec4.new(1, 0.6, 0.25, 0.6 * a) : Vec4.new(0.85, 0.65, 0.35, 0.25 * a))
            UI.rect(x - 2, y - 2, dareWidth + 4, 54, edge)
            UI.rect(x, y, dareWidth, 50, Vec4.new(picked ? 0.1 : 0.03, picked ? 0.05 : 0.02, 0.04, (on ? 0.95 : 0.82) * a))
            var c = Vec4.new(1, 0.9, 0.75, a * (on || picked ? 1 : 0.65))
            if (i == ids.count) {
                var purse = Dares.purse
                var label = Dares.any ? (purse > 0 ? "Begin the run  (+%(purse) gold)" : "Begin the run") : "Begin without a dare"
                UI.text(label, w * 0.5, y + 11, 28, c, 1)
                continue
            }
            var id = ids[i]
            // A box, ticked when picked.
            UI.rect(x + 18, y + 15, 20, 20, Vec4.new(1, 0.85, 0.55, 0.6 * a))
            UI.rect(x + 20, y + 17, 16, 16, Vec4.new(0.03, 0.02, 0.04, a))
            if (picked) UI.rect(x + 23, y + 20, 10, 10, Vec4.new(1, 0.7, 0.3, a))
            UI.text(Dares.name(id), x + 52, y + 4, 24, c, 0)
            UI.text(Dares.blurb(id), x + 52, y + 30, 15, Vec4.new(0.85, 0.82, 0.78, 0.8 * a), 0)
            var g = Dares.gold(id)
            UI.text(g > 0 ? "+%(g)" : "-", x + dareWidth - 22, y + 12, 24, Vec4.new(1, 0.85, 0.45, a * (on || picked ? 1 : 0.7)), 2)
            if (Dares.beaten(id)) UI.text("BEATEN", x + dareWidth - 90, y + 17, 13, Vec4.new(0.8, 0.6, 1, 0.8 * a), 2)
        }
        var p = 0.6 + (__clock * 3).sin * 0.3
        UI.text("Up / Down and Enter (A), or click, to pick.   Esc (B): back to the heroes", w * 0.5, UI.height - 46, 20, Vec4.new(1, 0.9, 0.8, p * a), 1)
        drawReticle()
    }

    // --- Achievements (achievements.wren) ---

    static openAchievements() {
        __state = "achievements"
        __t = 1 // the title's backdrop is already dark: no fade
        __mouse = null
    }

    static updateAchievements() {
        if (GameState.consoleOpen) return
        if (__t > 1.15 && (ui("ui_cancel") || ui("ui_accept") || Input.getMouseButtonOnce(MouseButton.left))) {
            __state = "title"
            __t = 1
            Sfx.play("swing", 0.3)
        }
    }

    static drawAchievements() {
        var w = UI.width
        fullscreen(Vec4.new(0.02, 0.012, 0.03, 0.82))
        var list = Achievements.list
        var top = UI.height * 0.16
        UI.text("Achievements", w * 0.5, top - 84, 56, Vec4.new(1, 0.88, 0.65, 1), 1)
        UI.text("%(Achievements.unlockedCount) of %(list.count)", w * 0.5, top - 24, 20, Vec4.new(0.85, 0.6, 1, 0.85), 1)
        // Two columns of cards.
        var cw = 420
        var half = (list.count / 2).ceil
        // Rows shrink a little as the list grows, to stay clear of the hint at the bottom.
        var step = Math.min(60, ((UI.height - 80 - top - 8) / half).floor)
        var ch = step - 8
        for (i in 0...list.count) {
            var col = i < half ? 0 : 1
            var row = i < half ? i : i - half
            var x = w * 0.5 + (col == 0 ? -cw - 12 : 12)
            var y = top + 8 + row * step
            var got = Achievements.unlocked(list[i][0])
            UI.rect(x - 2, y - 2, cw + 4, ch + 4, got ? Vec4.new(1, 0.75, 0.35, 0.8) : Vec4.new(0.85, 0.65, 0.35, 0.2))
            UI.rect(x, y, cw, ch, Vec4.new(0.03, 0.02, 0.04, got ? 0.95 : 0.8))
            UI.rect(x, y, 5, ch, got ? Vec4.new(1, 0.75, 0.35, 1) : Vec4.new(0.4, 0.35, 0.3, 0.6))
            UI.text(list[i][1], x + 20, y + 5, 22, got ? Vec4.new(1, 0.9, 0.7, 1) : Vec4.new(0.75, 0.7, 0.65, 0.7), 0)
            UI.text(list[i][2], x + 20, y + 31, 15, Vec4.new(0.85, 0.82, 0.78, got ? 0.85 : 0.55), 0)
        }
        var p = 0.6 + (__clock * 3).sin * 0.3
        Prompts.hint(Prompts.onPad ? "{ui_cancel} back" : "{ui_cancel}, {ui_accept} or {click} back", w * 0.5, UI.height - 46, 20, Vec4.new(1, 0.9, 0.8, p), 1)
        drawReticle()
    }

    // A banner in the top right for each achievement as it unlocks, one after another.
    static drawAchievementPopups(dt) {
        var popups = Achievements.popups
        if (popups.count == 0 || __state == "loading") return
        var pop = popups[0]
        if (pop[1] == 0) Sfx.play("pickup", 0.7)
        pop[1] = pop[1] + dt
        var t = pop[1]
        if (t > 4) {
            popups.removeAt(0)
            return
        }
        var slide = t < 0.3 ? 1 - t / 0.3 : (t > 3.6 ? (t - 3.6) / 0.4 : 0)
        var a = 1 - slide
        var bw = 360
        var x = UI.width - bw - 24 + slide * (bw + 30)
        var y = 24
        var entry = Achievements.list[pop[0]]
        UI.rect(x - 2, y - 2, bw + 4, 68, Vec4.new(1, 0.75, 0.35, a))
        UI.rect(x, y, bw, 64, Vec4.new(0.05, 0.03, 0.04, 0.95 * a))
        UI.text("ACHIEVEMENT", x + 18, y + 8, 13, Vec4.new(0.85, 0.6, 1, a), 0)
        UI.text(entry[1], x + 18, y + 26, 24, Vec4.new(1, 0.88, 0.6, a), 0)
    }

    // --- Train first? ---
    // Asked on a hero's first pick: their training room, or straight into the run. Skipping
    // counts as trained, so it isn't asked again (Training on the title still has the room).

    static askItems { ["Train first", "Start the run"] }
    static askWidth { 300 }
    static askX(i) { UI.width * 0.5 - askWidth - 12 + i * (askWidth + 24) }
    static askY { UI.height * 0.34 }

    static updateAskTrain() {
        __askT = __askT + Time.unscaledDeltaTime
        var old = __askPick
        if (ui("ui_left")) __askPick = 0
        if (ui("ui_right")) __askPick = 1

        var s = Screen.height > 0 ? UI.height / Screen.height : 1
        var mx = Input.getMouseX() * s
        var my = Input.getMouseY() * s
        var over = null
        for (i in 0..1) {
            if (mx >= askX(i) && mx <= askX(i) + askWidth && my >= askY && my <= askY + 84) over = i
        }
        var moved = (__mouse[0] - mx).abs + (__mouse[1] - my).abs > 2
        __mouse = [mx, my]
        if (moved && over != null) __askPick = over
        if (__askPick != old) Sfx.play("swing", 0.35)

        if (ui("ui_cancel")) {
            __askTrain = false
            Sfx.play("swing", 0.35)
            return
        }
        var clicked = Input.getMouseButtonOnce(MouseButton.left) && over != null
        if (clicked) __askPick = over
        if (__askT < 0.25 || !(clicked || ui("ui_accept"))) return

        __askTrain = false
        if (__askPick == 0) return startTraining()
        GameState.markTrained(GameState.heroes[__pick])
        beginRun()
    }

    static drawAskTrain() {
        var a = Math.min(__askT / 0.25, 1)
        var w = UI.width
        var hero = GameState.heroes[__pick]
        fullscreen(Vec4.new(0, 0, 0, 0.55 * a))
        UI.text("First time as the %(hero.name)", w * 0.5, askY - 96, 40, Vec4.new(1, 0.88, 0.65, a), 1)
        UI.text("Learn their moves in %(hero.training.title) first, or go straight into the run?", w * 0.5, askY - 44, 20, Vec4.new(0.9, 0.85, 0.78, 0.85 * a), 1)
        var subs = [hero.training.title, GameState.campaignById("main").levels[0].title]
        for (i in 0..1) {
            var on = i == __askPick
            var x = askX(i)
            var c = hero.color
            UI.rect(x - 2, askY - 2, askWidth + 4, 88, on ? Vec4.new(c.x, c.y, c.z, a) : Vec4.new(0.85, 0.65, 0.35, 0.3 * a))
            UI.rect(x, askY, askWidth, 84, Vec4.new(0.03, 0.02, 0.04, (on ? 0.92 : 0.78) * a))
            UI.text(askItems[i], x + askWidth * 0.5, askY + 14, 30, Vec4.new(1, 0.9, 0.75, a * (on ? 1 : 0.6)), 1)
            UI.text(subs[i], x + askWidth * 0.5, askY + 52, 17, Vec4.new(c.x, c.y, c.z, a * (on ? 0.9 : 0.5)), 1)
        }
        var p = 0.6 + (__clock * 3).sin * 0.3
        Prompts.hint(Prompts.onPad ? "{leftright} and {ui_accept}   {ui_cancel} back" : "{leftright} and {ui_accept}, or {click}   {ui_cancel} back", w * 0.5, askY + 130, 20, Vec4.new(1, 0.9, 0.8, p * a), 1)
        drawReticle()
    }

    // A level is in play: on the first runs through the story the dead come back in force.
    static beginPlay() {
        if (Online.puppet) return
        if (__reinforced) return
        __reinforced = true
        Waves.variants()
        var line = Waves.reinforce()
        if (line != null) toast(line)
        if (Waves.keys() != null) toast("A gold chest stands somewhere here. One of the dead has its key")
        var boxes = Waves.hoardKeys()
        if (boxes > 0) toast(boxes == 1 ? "Vesper's strongbox is locked. One of her guards has the key" : "%(boxes) strongboxes, %(boxes) keys. Her guards carry them")
        var moon = Waves.bloodMoon()
        if (moon != null) toast(moon)
        Waves.curseChest()
        Waves.gilded()
        var elite = Waves.elites()
        if (elite != null) toast(elite)
    }

    // --- Online (online.wren, MULTIPLAYER_PLAN.md) ---
    // Title > Online hosts a game or joins one by address. The host runs the game; its
    // screens (hero picker, loading, play, death, victory) are followed by its clients, whose
    // players pick their heroes and play with their input sent to the host. A level starts once
    // every client has loaded it.

    // The menu's rows, as [key, label]: the network (when the build has more than one), hosting,
    // the games a search found (joined straight from the list), then for the local network an
    // address to type and join. The highlight follows a row's key, so rows coming and going as
    // games are found don't move it. The address row is a text field, typed into while it is
    // highlighted.
    static onlineRows {
        var rows = []
        if (Network.transports.count > 1) rows.add(["network", "Network: " + transportName(Network.transport)])
        rows.add(["host", "Host a game"])
        var games = Network.games
        for (i in 0...Math.min(games.count, 4)) rows.add(["game:" + games[i]["address"], games[i]])
        if (Network.transport == "lan") {
            rows.add(["address", "Address"])
            rows.add(["join", "Join"])
        }
        rows.add(["back", "Back"])
        return rows
    }

    static transportName(name) { name == "steam" ? "Steam" : (name == "lan" ? "Local network" : name) }

    static onlineY(i) { UI.height * 0.4 + i * 54 }

    static openOnline(device) {
        __state = "online"
        __t = 0
        __onlineKey = "host"
        __onlineDevice = device
        __mouse = null
        var chosen = Data.getString("Online Network", "", DataTarget.player)
        if (Network.transports.contains(chosen)) Network.transport = chosen
        Network.searching = true
    }

    // Back to the title, or on to a game: the search stops.
    static closeOnline(to) {
        Network.searching = false
        __state = to
        __t = 0
    }

    static updateOnline() {
        var rows = onlineRows
        var pick = 0
        for (i in 0...rows.count) {
            if (rows[i][0] == __onlineKey) pick = i
        }
        var old = pick
        if (ui("ui_up")) pick = (pick + rows.count - 1) % rows.count
        if (ui("ui_down")) pick = (pick + 1) % rows.count
        if (pick != old) Sfx.play("swing", 0.35)
        __onlineKey = rows[pick][0]

        // The network row turns with left and right too.
        if (__onlineKey == "network" && (ui("ui_left") || ui("ui_right"))) return nextTransport()

        // The address field, while it is highlighted: what is typed (an IP or a host name, and
        // :port), and Backspace rubs out, so there it doesn't go back.
        var editing = __onlineKey == "address"
        var erased = false
        if (editing) {
            for (c in Input.text) {
                if ("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.:-".contains(c) && __address.count < 64) __address = __address + c
            }
            if (Input.getKeyOnce(Key.backspace) && __address.count > 0) __address = __address[0...-1]
            // Backspace is also ui_cancel, which can see the press a frame later: in the field it
            // only ever rubs out (Esc or B go back).
            erased = Input.getKey(Key.backspace) || Input.getKeyOnce(Key.backspace)
        }

        var s = Screen.height > 0 ? UI.height / Screen.height : 1
        var mx = Input.getMouseX() * s
        var my = Input.getMouseY() * s
        var over = null
        for (i in 0...rows.count) {
            if ((mx - UI.width * 0.5).abs < 300 && my >= onlineY(i) - 6 && my <= onlineY(i) + 46) over = i
        }
        var moved = __mouse != null && (__mouse[0] - mx).abs + (__mouse[1] - my).abs > 2
        __mouse = [mx, my]
        if (moved && over != null) __onlineKey = rows[over][0]
        var clicked = Input.getMouseButtonOnce(MouseButton.left) && over != null
        if (clicked) __onlineKey = rows[over][0]

        if (__t > 0.2 && ui("ui_cancel") && !erased) return closeOnline("title")
        if (__t < 0.3 || !(clicked || ui("ui_accept"))) return
        // Whoever confirms plays: the keyboard and mouse, or the pad that pressed A.
        var device = Input.deviceThatJustPressed("ui_accept")
        if (device != Input.noDevice) __onlineDevice = device
        var key = __onlineKey
        Sfx.play("confirm")
        if (key == "network") {
            nextTransport()
        } else if (key == "address") {
            // Enter in the field moves on to Join.
            __onlineKey = "join"
        } else if (key == "back") {
            closeOnline("title")
        } else if (key == "host") {
            if (!Network.host()) {
                toast("Couldn't host: %(Network.lastError)")
                return
            }
            System.print("Hosting an online game over %(transportName(Network.transport))")
            Network.searching = false
            startParty(__onlineDevice)
            __askTrain = false
            __trainOnly = false
            closeOnline("select")
        } else if (key.startsWith("game:")) {
            var game = null
            for (r in rows) {
                if (r[0] == key) game = r[1]
            }
            if (game["version"] != Data.getString("Game Version", "", DataTarget.game)) {
                toast("%(game["name"]) has another version of the game (%(game["version"]))")
                return
            }
            if (game["players"] >= game["maxPlayers"]) {
                toast("%(game["name"])'s game is full")
                return
            }
            joinOnline(game["address"], game["name"])
        } else if (__address.count == 0) {
            __onlineKey = "address"
            toast("Type the host's address first")
        } else {
            Data.setString("Join Address", __address, DataTarget.player)
            joinOnline(__address, null)
        }
    }

    // Local network <-> Steam, kept for next time; the search starts over on the new one.
    static nextTransport() {
        var all = Network.transports
        if (all.count < 2) return
        var i = all.indexOf(Network.transport)
        Network.searching = false
        Network.transport = all[(i + 1) % all.count]
        Network.searching = true
        Data.setString("Online Network", Network.transport, DataTarget.player)
        if (__onlineKey == "address" || __onlineKey == "join") __onlineKey = "network"
    }

    static joinOnline(address, name) {
        startParty(__onlineDevice)
        if (!Network.join(address)) {
            toast("Couldn't join: %(Network.lastError)")
            leaveParty()
            return
        }
        __joiningTo = name
        closeOnline("joining")
    }

    static digitKeys { [Key.digit0, Key.digit1, Key.digit2, Key.digit3, Key.digit4, Key.digit5, Key.digit6, Key.digit7, Key.digit8, Key.digit9] }

    static drawOnline() {
        var a = Math.min(__t / 0.4, 1)
        var w = UI.width
        var steam = Network.transport == "steam"
        fullscreen(Vec4.new(0.02, 0.012, 0.03, 0.7 * a))
        UI.text("Play online", w * 0.5, UI.height * 0.16, 64, Vec4.new(1, 0.85, 0.55, a), 1)
        var sub = steam ? "One player hosts; friends find the game below, through Steam." : "One player hosts; the others find the game below, or join by its address."
        UI.text(sub, w * 0.5, UI.height * 0.16 + 84, 20, Vec4.new(0.85, 0.6, 1, 0.8 * a), 1)
        var rows = onlineRows
        var games = 0
        for (i in 0...rows.count) {
            var key = rows[i][0]
            var on = key == __onlineKey
            var y = onlineY(i)
            if (on) {
                UI.rect(w * 0.5 - 300, y - 6, 600, 52, Vec4.new(0.85, 0.6, 1, 0.12 * a))
                UI.rect(w * 0.5 - 300, y - 6, 4, 52, Vec4.new(0.85, 0.6, 1, a))
            }
            var c = on ? Vec4.new(1, 0.9, 0.7, a) : Vec4.new(0.8, 0.74, 0.66, 0.65 * a)
            if (key == "address") {
                // A field: a box with the address in it, and a caret while it is being typed in.
                UI.rect(w * 0.5 - 190, y - 2, 380, 44, Vec4.new(0, 0, 0, 0.45 * a))
                UI.rect(w * 0.5 - 190, y + 40, 380, 2, on ? Vec4.new(1, 0.85, 0.55, a) : Vec4.new(0.8, 0.74, 0.66, 0.4 * a))
                var text = __address.count > 0 ? __address : (on ? "" : "host address")
                var caret = on && (__clock * 2).floor % 2 == 0 ? "_" : ""
                var tc = __address.count > 0 ? c : Vec4.new(0.6, 0.55, 0.5, 0.6 * a)
                UI.text(text + caret, w * 0.5, y + 2, 28, tc, 1)
            } else if (key.startsWith("game:")) {
                // A game found: who hosts it and how full it is, left; what it is doing, right.
                games = games + 1
                var g = rows[i][1]
                var other = g["version"] != Data.getString("Game Version", "", DataTarget.game)
                var gc = other ? Vec4.new(0.6, 0.55, 0.5, 0.6 * a) : c
                UI.text("%(g["name"])'s game", w * 0.5 - 280, y + 2, on ? 30 : 28, gc, 0)
                var right = other ? "another version" : "%(g["detail"])   %(g["players"])/%(g["maxPlayers"])"
                UI.text(right, w * 0.5 + 280, y + 8, 20, gc, 2)
            } else {
                UI.text(rows[i][1], w * 0.5, y, on ? 34 : 30, c, 1)
            }
        }
        // While nothing is found: a line where the games would be.
        if (games == 0) {
            var dots = "..."[0...((__clock * 2).floor % 3) + 1]
            UI.text("Looking for games" + dots, w * 0.5, UI.height * 0.16 + 124, 18, Vec4.new(0.85, 0.6, 1, 0.5 * a), 1)
        }
        var p = 0.6 + (__clock * 3).sin * 0.3
        var hint = "Hosting? The others will see your game here (on the local network, or by your IP with the port forwarded)"
        if (__onlineKey == "address") hint = "Type the host's IP or name, and :port if it isn't the Network Port setting"
        if (__onlineKey == "network") hint = "{ui_accept}: play over the local network or Steam"
        if (steam && __onlineKey != "network") hint = "Hosting? Your game shows here for other Steam players of this build"
        Prompts.hint(hint, w * 0.5, onlineY(rows.count) + 20, 18, Vec4.new(1, 0.9, 0.8, p * a), 1)
        drawReticle()
    }

    static updateJoining() {
        if (__t > 0.3 && ui("ui_cancel")) {
            Network.leave()
            leaveParty()
            __state = "online"
            Network.searching = true
            __t = 0
        }
    }

    static drawJoining() {
        fullscreen(Vec4.new(0.02, 0.012, 0.03, 0.75))
        var dots = "..."[0...((__clock * 3).floor % 3) + 1]
        UI.text("Joining %(__joiningTo != null ? __joiningTo : __address)%(dots)", UI.width * 0.5, UI.height * 0.42, 40, Vec4.new(1, 0.88, 0.65, 1), 1)
        Prompts.hint("{ui_cancel} cancel", UI.width * 0.5, UI.height * 0.42 + 70, 20, Vec4.new(1, 0.9, 0.8, 0.7), 1)
    }

    // The network's events (Network.onJoined...), hooked once.
    static hookNetwork() {
        if (__netHooked) return
        __netHooked = true
        Network.onJoined {|peer, reason|
            System.print("Joined the game as peer %(Network.localPeer)")
            __state = "select"
            __t = 0
            __clientState = null
            // Until the host's first word: if its run is under way, this machine loads its level.
            __fresh = true
            __hadLocal = false
        }
        Network.onJoinFailed {|peer, reason|
            System.print("Couldn't join: %(reason)")
            leaveParty()
            __state = "online"
            Network.searching = true
            __t = 0
            toast("Couldn't join: %(reason)")
        }
        Network.onDisconnected {|peer, reason|
            System.print("Left the game: %(reason)")
            offline("The game ended: %(reason)")
        }
        Network.onPeerLeft {|peer, reason|
            if (Network.isServer) toast("A player left (%(reason))")
        }
    }

    // A game hosted or joined from the command line (--host, --join), or by the editor's Play
    // with more than one window: the title goes straight to it, as Online > Host or Join would.
    static adoptSession() {
        if (Network.isActive && Network.isServer) {
            // Whoever presses A or Enter first hosts with that device (keyboard and mouse, or a pad).
            fullscreen(Vec4.new(0.02, 0.012, 0.03, 0.75))
            Prompts.hint("Hosting a game: {ui_accept} to start", UI.width * 0.5, UI.height * 0.5, 30, Vec4.new(1, 0.88, 0.65, 1), 1)
            var device = Input.deviceThatJustPressed("ui_accept")
            if (device == Input.noDevice && Input.getMouseButtonOnce(MouseButton.left)) device = Input.keyboardMouse
            if (device == Input.noDevice) return true
            System.print("Hosting an online game (started outside the menu)")
            Sfx.play("confirm")
            startParty(device)
            __askTrain = false
            __trainOnly = false
            __state = "select"
            __t = 0
            return true
        }
        if (Network.isJoining) {
            __joiningTo = "the host"
            __state = "joining"
            __t = 0
            return true
        }
        return false
    }

    // Back to playing alone, on the title screen.
    static offline(why) {
        if (Network.isActive) Network.leave()
        toast(why)
        restartRun("title")
    }

    // A level, from its path.
    static levelByPath(path) {
        if (GameState.aerie.path == path) return GameState.aerie
        for (c in GameState.campaigns) {
            for (l in c.levels) {
                if (l.path == path) return l
            }
        }
        return null
    }

    // Host: what its clients follow, sent when it changes and every second.
    static syncFollowers(dt) {
        var party = GameState.party
        var heroes = party.map {|m| m.hero == null ? -1 : GameState.heroes.indexOf(m.hero) }.toList
        var picks = party.map {|m| __picks != null && __picks[m.slot] != null ? __picks[m.slot] : (m.slot == 0 ? __pick : -1) }.toList
        var ready = party.map {|m| __ready != null && __ready[m.slot] == true }.toList
        var path = __targetLevel != null ? __targetLevel.path : null
        // Between loads, the level being played: a client joining mid-run loads it (a run can
        // start in the scene the game opened in, which no load named).
        if (__state != "fadeOut" && __state != "loading" && !GameState.inTraining && GameState.spawn != null) path = GameState.level.path
        var shop = __state == "shop" ? [shopperOrLead.slot, __shopPick, __line] : null
        var msg = [__state, path, picks, ready, heroes, __trueEnd == true, shop, __hoard == true]
        var key = msg.toString
        __syncClock = (__syncClock == null ? 0 : __syncClock) + dt
        if (key == __sentKey && __syncClock < 1) return
        __sentKey = key
        __syncClock = 0
        Network.rpc(Director, "follow_", msg)
    }

    #!rpc
    static follow_(state, path, picks, ready, heroes, trueEnd, shop, hoard) {
        var party = GameState.party
        for (i in 0...party.count) {
            var m = party[i]
            if (i < heroes.count) m.hero = heroes[i] >= 0 ? GameState.heroes[heroes[i]] : null
            if (i < picks.count && picks[i] >= 0) __picks[m.slot] = picks[i]
            if (i < ready.count) __ready[m.slot] = ready[i]
        }
        __trueEnd = trueEnd
        __hoard = hoard
        // The host's win counts in this player's save too: the true end opens the hoard here,
        // and the hoard's end closes Vesper's ledger.
        if (state == "victory" && __state != "victory") {
            if (trueEnd && !GameState.hoardOpen) {
                __hoardOpened = true
                GameState.hoardOpen = true
            }
            if (GameState.campaign.id == "hoard") {
                __necroOpened = !GameState.vesperSlain
                GameState.vesperSlain = true
            }
        }
        var to = state
        if (to == "pause" || to == "settings") to = "play"
        if (to == "shop") {
            // Who is trading, and the row they are on.
            var who = null
            if (shop != null) {
                for (m in party) {
                    if (m.slot == shop[0]) who = m
                }
            }
            if (who == null) {
                to = "play"
            } else {
                if (__state == "shop" && __shopPick != shop[1] && Online.isLocal(who)) Sfx.play("swing", 0.25)
                __shopper = who
                __shopPick = shop[1]
                __line = shop[2]
                __merchant = null
            }
        }
        if (to == "dares" || to == "achievements" || to == "title" || to == "online") to = "select"
        __clientState = to
        // Just joined, and the host's run is under way: load its level, then show what it shows
        // (the host sends what changed in it since, Online.catchUp).
        if (__fresh == true) {
            __fresh = false
            if (to != "select" && to != "fadeOut" && to != "loading" && path != null && levelByPath(path) != null) {
                System.print("Joining the run under way in %(path)")
                __targetLevel = levelByPath(path)
                __state = "fadeOut"
                __t = 0
                Time.scale = 0
                return
            }
        }
        if (to == "fadeOut" || to == "loading") {
            if (__state != "fadeOut" && __state != "loading" && path != null) {
                __targetLevel = levelByPath(path)
                __state = "fadeOut"
                __t = 0
                Time.scale = 0
            }
            return
        }
        // Mid-load the host's next screen waits until this machine has the level.
        if (__state == "fadeOut" || __state == "loading") return
        followTo(to)
        // Someone joined the run (or swapped hero): their hero stands here too.
        if (__state == "play" || __state == "pause" || __state == "shop") standHeroes()
    }

    // Client: every player's hero, as the host has them, stands in the level.
    static standHeroes() {
        for (m in GameState.party) {
            if (m.hero != null && (m.obj == null || !m.obj.isValid || !(m.obj.type.name == m.hero.name))) GameState.spawnHero(m, m.hero)
        }
    }

    static followTo(to) {
        if (to == __state || (__state == "pause" && to == "play") || (__state == "fadeIn" && to == "play")) return
        var from = __state
        __state = to
        __t = 0
        Time.scale = 1
        if (to == "play" || to == "fadeIn") {
            // The run began: everyone's hero stands, as the host picked them.
            standHeroes()
            __shownBy = {}
        }
        if (to == "dead" || to == "ascend") Audio.stopMusic(2)
        if (to == "victory") Audio.stopMusic(1)
        // The host's world stands still while someone trades.
        if (to == "shop") Time.scale = 0
    }

    // Client: this machine has the level loaded.
    #!rpc(mode = "any")
    static loaded_(path) {
        if (__loaded == null) __loaded = {}
        __loaded[Network.remoteSender] = path
        // A client that joined mid-run has the level the run is in: it gets the level as it
        // stands now, and the screens to follow straight away.
        if (Online.isHost && __state != "fadeOut" && __state != "loading" && !GameState.inTraining && GameState.level.path == path) {
            Online.catchUp(Network.remoteSender)
            Bounty.share_(null)
            __sentKey = null
        }
    }

    // Host: whether every client has loaded the level being loaded (or waited long enough).
    static clientsLoaded {
        if (!Online.isHost || __targetLevel == null || __t > 20) return true
        for (p in Network.peers) {
            if (p != Network.localPeer && (__loaded == null || __loaded[p] != __targetLevel.path)) return false
        }
        return true
    }

    // Client: players coming and going (the host's roster).
    static updateClientParty() {
        // The roster can arrive whole (on joining), so compare rather than wait for joined().
        var list = Players.list
        var party = GameState.party
        var same = list.count == party.count
        for (i in 0...list.count) {
            if (same && (party[i].pad == null || party[i].pad.index != list[i].index)) same = false
        }
        if (same) return
        var before = GameState.party.toList
        GameState.setParty(Players.list)
        for (m in GameState.party) {
            if (!before.contains(m)) toast("%(m) joined")
        }
        for (m in before) {
            if (!GameState.party.contains(m)) toast("%(m) left")
        }
    }

    // Client, on the host's hero picker: each player's highlighted hero stands at the start point.
    static updateClientSelect() {
        var heroes = GameState.heroes
        if (__shownBy == null) __shownBy = {}
        for (m in GameState.party) {
            var pick = __picks[m.slot]
            if (pick != null && pick >= 0 && GameState.spawn != null && __shownBy[m.slot] != pick && heroes[pick].unlocked) {
                __shownBy[m.slot] = pick
                GameState.spawnHero(m, heroes[pick])
                Fx.dust(GameState.spawn[0] + GameState.spawnOffset(m.slot))
            }
        }
        // Every player here left the party (Esc on the picker): leave the game. One that joined
        // from the command line has nobody here until someone presses A or Enter to sit down.
        var here = GameState.party.any {|m| Online.isLocal(m) }
        if (here) __hadLocal = true
        if (__t > 1 && __hadLocal == true && GameState.party.count > 1 && !here) offline("You left the game")
    }

    #!rpc
    static toast_(text) { toast(text) }

    // --- Title screen ---

    static menuItems { GameState.hoardOpen ? ["New Run", "Vesper's Hoard", "Online", "Training", "Achievements", "Settings", "Quit"] : ["New Run", "Online", "Training", "Achievements", "Settings", "Quit"] }
    static menuY(i) { UI.height * (menuItems.count > 6 ? 0.44 : 0.48) + i * 54 }

    static updateTitle() {
        // The hall behind needs someone in it for the camera to look at: the hero the picker
        // will start on.
        var heroes = GameState.heroes
        if (GameState.spawn != null && __shown != __pick && heroes[__pick].unlocked) {
            __shown = __pick
            GameState.spawnHero(heroes[__pick])
        }
        if (GameState.consoleOpen) return
        var items = menuItems
        var old = __menuPick
        if (ui("ui_up")) __menuPick = (__menuPick + items.count - 1) % items.count
        if (ui("ui_down")) __menuPick = (__menuPick + 1) % items.count

        var s = Screen.height > 0 ? UI.height / Screen.height : 1
        var mx = Input.getMouseX() * s
        var my = Input.getMouseY() * s
        var over = null
        for (i in 0...items.count) {
            if ((mx - UI.width * 0.5).abs < 170 && my >= menuY(i) - 6 && my <= menuY(i) + 46) over = i
        }
        var moved = __mouse != null && (__mouse[0] - mx).abs + (__mouse[1] - my).abs > 2
        __mouse = [mx, my]
        if (moved && over != null) __menuPick = over
        if (__menuPick != old) Sfx.play("swing", 0.35)

        var clicked = Input.getMouseButtonOnce(MouseButton.left) && over != null
        if (clicked) __menuPick = over
        if (__t < 0.4 || !(clicked || ui("ui_accept"))) return
        // Whoever chose is the first player.
        var device = clicked ? Input.keyboardMouse : Input.deviceThatJustPressed("ui_accept")
        if (device == Input.noDevice) device = Input.keyboardMouse

        var item = items[__menuPick]
        Sfx.play("confirm")
        if (item == "Quit") {
            Screen.quit()
            return
        }
        if (item == "Settings") return openSettings("title")
        if (item == "Achievements") return openAchievements()
        __hoard = item == "Vesper's Hoard"
        if (item == "Online") return openOnline(device)
        __trainOnly = item == "Training"
        if (__trainOnly) {
            leaveParty()
        } else {
            startParty(device)
        }
        __askTrain = false
        __state = "select"
        __t = 0
    }

    static drawTitle() {
        var a = Math.min(__t / 0.8, 1)
        var w = UI.width
        var h = UI.height
        // The hall behind, sunk in shadow, darker toward the edges.
        fullscreen(Vec4.new(0.02, 0.012, 0.03, 0.55 * a))
        for (i in 0...8) {
            var e = 40 + i * 40
            var c = Vec4.new(0, 0, 0, 0.12 * a)
            UI.rect(0, 0, w, e, c)
            UI.rect(0, h - e, w, e, c)
            UI.rect(0, 0, e * 1.5, h, c)
            UI.rect(w - e * 1.5, 0, e * 1.5, h, c)
        }

        var ty = h * 0.2
        var glow = 0.85 + (__clock * 1.3).sin * 0.15
        UI.text("THE BONE SANCTUM AWAITS", w * 0.5, ty - 30, 20, Vec4.new(0.85, 0.6, 1, a * 0.9), 1)
        UI.text(Data.getString("Title", "Gilded Sin", DataTarget.game), w * 0.5, ty, 96, Vec4.new(1, 0.85 * glow, 0.55 * glow, a), 1)
        UI.rect(w * 0.5 - 220, ty + 118, 440, 1, Vec4.new(0.85, 0.65, 0.35, 0.35 * a))

        var items = menuItems
        for (i in 0...items.count) {
            var on = i == __menuPick
            var y = menuY(i)
            if (on) {
                UI.rect(w * 0.5 - 170, y - 6, 340, 52, Vec4.new(0.85, 0.6, 1, 0.12 * a))
                UI.rect(w * 0.5 - 170, y - 6, 4, 52, Vec4.new(0.85, 0.6, 1, a))
            }
            var c = on ? Vec4.new(1, 0.9, 0.7, a) : Vec4.new(0.8, 0.74, 0.66, 0.65 * a)
            UI.text(items[i], w * 0.5, y, on ? 36 : 32, c, 1)
        }

        // How far the save has come.
        var runs = GameState.runsFinished
        var notes = []
        if (runs > 0) notes.add("Runs won: %(runs)")
        if (GameState.demigodSlain) notes.add("The Unchained has fallen")
        if (GameState.vesperSlain) notes.add("Vesper's ledger is closed")
        if (Achievements.unlockedCount > 0) notes.add("Achievements: %(Achievements.unlockedCount) of %(Achievements.count)")
        if (notes.count > 0) UI.text(notes.join("   |   "), w * 0.5, menuY(items.count) + 24, 18, Vec4.new(0.8, 0.6, 1, 0.7 * a), 1)

        var p = 0.6 + (__clock * 3).sin * 0.3
        Prompts.hint(Prompts.onPad ? "{updown} and {ui_accept}" : "{updown} and {ui_accept}, or {click}", w * 0.5, h - 46, 20, Vec4.new(1, 0.9, 0.8, p * a), 1)
        drawReticle()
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
        UI.text(__trainOnly ? "Choose a hero to train" : "Choose your hero", w * 0.5, 66, 52, Vec4.new(1, 0.88, 0.65, a), 1)
        if (GameState.hoardOpen && !__trainOnly) {
            var name = __hoard ? "VESPER'S HOARD" : "THE STORY"
            var pc = __hoard ? Vec4.new(1, 0.8, 0.3, a) : Vec4.new(0.85, 0.6, 1, a)
            UI.text(name, w * 0.5, 126, 22, pc, 1)
            if (!Online.puppet) Prompts.hint("{updown} switch", w * 0.5, 152, 16, Vec4.new(1, 0.9, 0.8, 0.55 * a), 1)
        }

        var heroes = GameState.heroes
        var coop = GameState.coop && __picks != null
        for (i in 0...heroes.count) {
            var hero = heroes[i]
            // In co-op, the players who have this card picked, tagged above it.
            var pickers = coop ? GameState.party.where {|m| __picks[m.slot] == i }.toList : []
            var on = coop ? pickers.count > 0 : i == __pick
            var x = cardX(i)
            var y = cardY - (on ? 12 : 0)
            var c = hero.color
            var edge = on ? Vec4.new(c.x, c.y, c.z, a) : Vec4.new(0.85, 0.65, 0.35, 0.3 * a)
            if (coop && pickers.count > 0) edge = Vec4.new(pickers[0].color.x, pickers[0].color.y, pickers[0].color.z, a)
            var tx = x
            for (m in pickers) {
                var ready = __ready[m.slot] == true
                var label = ready ? "%(m)  READY" : "%(m)"
                var tw = UI.textWidth(label, 18) + 16
                var mc = m.color
                UI.rect(tx, y - 30, tw, 26, Vec4.new(mc.x, mc.y, mc.z, (ready ? 1 : 0.55) * a))
                UI.text(label, tx + 8, y - 27, 18, Vec4.new(0.05, 0.03, 0.02, a), 0)
                tx = tx + tw + 6
            }
            UI.rect(x - 2, y - 2, cardWidth + 4, cardHeight + 4, edge)
            UI.rect(x, y, cardWidth, cardHeight, Vec4.new(0.03, 0.02, 0.04, (on ? 0.92 : 0.78) * a))
            UI.rect(x, y, cardWidth, 5, Vec4.new(c.x, c.y, c.z, (on ? 1 : 0.5) * a))

            var dim = on ? 1 : 0.6
            if (!hero.unlocked) {
                UI.text("?", x + cardWidth * 0.5, y + 34, 64, Vec4.new(0.7, 0.62, 0.55, 0.7 * a * dim), 1)
                UI.text("Locked", x + cardWidth * 0.5, y + 118, 26, Vec4.new(0.85, 0.8, 0.72, a * dim), 1)
                var hy = y + 152
                for (line in wrap(hero.unlockHint, 17, cardWidth - 36)) {
                    UI.text(line, x + cardWidth * 0.5, hy, 17, Vec4.new(0.8, 0.6, 1, 0.85 * a * dim), 1)
                    hy = hy + 22
                }
                continue
            }
            if (!GameState.trained(hero)) UI.text("TRAINING", x + cardWidth - 18, y + 62, 13, Vec4.new(0.8, 0.6, 1, 0.8 * a * dim), 2)
            if (!GameState.heroWon(hero) && !GameState.ascends) UI.text("NEW", x + cardWidth - 18, y + 22, 16, Vec4.new(c.x, c.y, c.z, a * dim), 2)
            UI.text(hero.name, x + 18, y + 18, UI.textWidth(hero.name, 34) > cardWidth - 70 ? 28 : 34, Vec4.new(1, 0.9, 0.75, a * dim), 0)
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
        if (__askTrain) return drawAskTrain()
        if (coop) {
            Prompts.hint("Each player: {pad:leftright} / {key:leftright} choose,  {pad:ui_accept} / {key:ui_accept} ready   {pad:ui_cancel} / {key:ui_cancel} back", w * 0.5, UI.height - 46, 20, Vec4.new(1, 0.9, 0.8, p * a), 1)
        } else {
            Prompts.hint(Prompts.onPad ? "{leftright} and {ui_accept}   {ui_cancel} back" : "{click} a hero, or {leftright} and {ui_accept}   {ui_cancel} back", w * 0.5, UI.height - 46, 20, Vec4.new(1, 0.9, 0.8, p * a), 1)
        }
        if (Players.joining && GameState.party.count < Players.max) {
            Prompts.hint("Another player? Press {pad:ui_accept} on a pad (or {key:ui_accept}) to join", w * 0.5, cardY - 58, 20, Vec4.new(0.8, 0.6, 1, p * a), 1)
        }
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
        drawBossBar(dt)
        Fx.drawNumbers()
        if (GameState.coop) return drawCoopHud(dt)

        var player = GameState.player
        var health = player != null ? player.health : GameState.health
        __shownHealth = Math.damp(__shownHealth, health, 18, dt)
        __trailHealth = __trailHealth > __shownHealth ? Math.damp(__trailHealth, __shownHealth, 3, dt) : __shownHealth

        // Health
        var x = 28
        var y = 26
        panel(x, y, 320, 74)
        UI.text("HEALTH", x + 14, y + 8, 18, Vec4.new(0.95, 0.85, 0.7, 0.9), 0)
        var most = GameState.maxHealth
        UI.text("%(health.ceil) / %(most)", x + 306, y + 8, 18, Vec4.new(0.95, 0.85, 0.7, 0.9), 2)
        var low = health < most * 0.3 ? (__clock * 6).sin * 0.15 : 0
        bar(x + 14, y + 32, 292, 18, __shownHealth / most, __trailHealth / most, Vec4.new(0.75 + low, 0.1, 0.08, 1))
        UI.rect(x + 14, y + 56, 292, 1, Vec4.new(1, 1, 1, 0.08))

        // Gold and potions
        panel(x, y + 86, 320, 40)
        UI.rect(x + 16, y + 99, 14, 14, Vec4.new(1, 0.78, 0.25, 1))
        UI.text("%(GameState.gold)", x + 40, y + 94, 24, Vec4.new(1, 0.85, 0.45, 1), 0)
        UI.rect(x + 150, y + 97, 12, 18, Vec4.new(0.3, 0.85, 0.4, 1))
        UI.text("x%(GameState.potions)", x + 170, y + 94, 24, Vec4.new(0.6, 1, 0.65, 1), 0)
        var dev = Prompts.deviceOf(GameState.lead)
        Prompts.drawIcon("potion", dev, x + 292, y + 106, 18, Vec4.new(1, 1, 1, GameState.potions > 0 ? 0.6 : 0.2))

        // The rest of the belt: Fury Draughts and Thunder Flasks, and the fury burning down.
        var row = y + 132
        if (GameState.fury > 0 || GameState.flask > 0 || GameState.furious) {
            panel(x, row, 320, 34)
            if (GameState.furious) {
                UI.text("FURY", x + 14, row + 7, 17, Vec4.new(1, 0.55, 0.35, 0.95), 0)
                UI.rect(x + 70, row + 13, 236, 8, Vec4.new(1, 1, 1, 0.1))
                UI.rect(x + 70, row + 13, 236 * GameState.furyTime / 8, 8, Vec4.new(1, 0.4, 0.2, 0.95))
            } else {
                UI.rect(x + 16, row + 9, 12, 16, Vec4.new(1, 0.4, 0.2, GameState.fury > 0 ? 1 : 0.25))
                UI.text("x%(GameState.fury)", x + 36, row + 5, 20, Vec4.new(1, 0.65, 0.5, GameState.fury > 0 ? 1 : 0.4), 0)
                Prompts.drawIcon("fury", dev, x + 126, row + 16, 17, Vec4.new(1, 1, 1, GameState.fury > 0 ? 0.6 : 0.2))
                UI.rect(x + 166, row + 9, 16, 16, Vec4.new(0.45, 0.75, 1, GameState.flask > 0 ? 1 : 0.25))
                UI.text("x%(GameState.flask)", x + 190, row + 5, 20, Vec4.new(0.7, 0.85, 1, GameState.flask > 0 ? 1 : 0.4), 0)
                Prompts.drawIcon("flask", dev, x + 292, row + 16, 17, Vec4.new(1, 1, 1, GameState.flask > 0 ? 0.6 : 0.2))
            }
            row = row + 42
        }

        // Bolts left in the archer's crossbow, or the reload filling up.
        var perksY = row + 2
        var ammo = player != null ? player.ammo : null
        if (ammo != null) {
            panel(x, row, 320, 34)
            if (ammo[2] < 1) {
                UI.text("RELOADING", x + 14, row + 7, 17, Vec4.new(0.95, 0.85, 0.7, 0.8), 0)
                UI.rect(x + 130, row + 13, 176, 8, Vec4.new(1, 1, 1, 0.1))
                UI.rect(x + 130, row + 13, 176 * ammo[2], 8, Vec4.new(1, 0.8, 0.45, 0.9))
            } else {
                UI.text(player.ammoLabel, x + 14, row + 7, 17, Vec4.new(0.95, 0.85, 0.7, 0.8), 0)
                for (i in 0...ammo[1]) {
                    UI.rect(x + 130 + i * 22, row + 9, 14, 16, Vec4.new(1, 0.85, 0.5, i < ammo[0] ? 0.95 : 0.15))
                }
            }
            perksY = row + 46
        }

        // What the merchant has sold the hero this run.
        var perks = []
        if (GameState.whetstone > 0) perks.add("Might +%(GameState.whetstone * 15)\%")
        if (GameState.vigor > 0) perks.add("Vigor +%(GameState.vigor * 20)")
        if (GameState.ironRind > 0) perks.add("Rind -%(GameState.ironRind * 10)\%")
        if (GameState.boneCharm) perks.add("Bone Charm")
        if (GameState.secondWinds > 0) perks.add("Second Wind")
        if (perks.count > 0) UI.text(perks.join("   "), x + 4, perksY, 17, Vec4.new(0.8, 0.6, 1, 0.85), 0)

        // Level and objective
        var level = GameState.level
        var w = UI.width
        var enemies = GameState.aliveEnemies
        panel(w - 348, 26, 320, 74)
        UI.text(level.title, w - 334, 34, 24, Vec4.new(1, 0.85, 0.6, 1), 0)
        UI.text(level.objective, w - 334, 64, 18, Vec4.new(0.85, 0.82, 0.78, 0.85), 0)
        if (enemies > 0) UI.text("%(enemies) left", w - 42, 34, 18, Vec4.new(0.85, 0.6, 1, 0.9), 2)
        var extra = 108
        if (Bounty.active) {
            UI.text("Bounty: %(Bounty.text)  %(Bounty.count)/%(Bounty.goal)", w - 334, extra, 16, Vec4.new(1, 0.75, 0.4, 0.8), 0)
            extra = extra + 22
        }
        if (GameState.bloodMoon) {
            UI.text("Blood moon: double coins", w - 334, extra, 17, Vec4.new(1, 0.35, 0.3, 0.75 + (__clock * 3).sin * 0.2), 0)
            extra = extra + 22
        }
        if (GameState.inHoard) drawLedger(w - 334, extra)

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
            Prompts.drawCap("interact", Prompts.deviceOf(GameState.lead), px + 23, UI.height - 100, 26, Vec4.new(0.95, 0.8, 0.45, 1), Vec4.new(0.08, 0.05, 0.02, 1))
            UI.text(text, px + 46, UI.height - 113, 24, Vec4.new(1, 0.95, 0.85, 1), 0)
        }

        drawToasts(dt)
        drawCard(dt)
        if (player != null && player.health > 0) drawHeroReticle(player, Vec4.new(1, 0.85, 0.55, 0.85))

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
        drawReticleAt(Input.getMouseX() * s, Input.getMouseY() * s, Vec4.new(1, 0.85, 0.55, 0.85))
    }

    // A hero's reticle: at the mouse, or where their stick aims.
    static drawHeroReticle(hero, c) {
        // Aimed into smoke, the sight dims: what's in there can't be seen.
        if (hero.aim != null && GameState.hidden(hero.aim)) c = Vec4.new(c.x, c.y, c.z, c.w * 0.3)
        if (hero.aimsWithMouse) {
            if (Screen.height <= 0) return
            var s = UI.height / Screen.height
            return drawReticleAt(Input.getMouseX() * s, Input.getMouseY() * s, c)
        }
        if (hero.aim == null) return
        var p = UI.worldToScreen(hero.aim + Vec3.up * 0.1)
        if (p.z > 0) drawReticleAt(p.x, p.y, c)
    }

    static drawReticleAt(x, y, c) {
        var k = Vec4.new(0, 0, 0, 0.5)
        UI.rect(x - 1, y - 1, 3, 3, c)
        for (o in [[-14, -1, 8, 3], [7, -1, 8, 3], [-1, -14, 3, 8], [-1, 7, 3, 8]]) {
            UI.rect(x + o[0] + 1, y + o[1] + 1, o[2], o[3], k)
            UI.rect(x + o[0], y + o[1], o[2], o[3], c)
        }
    }

    // --- Co-op HUD ---
    // A panel per player along the bottom (in their colour), and over each hero their tag, what
    // they can use, and a revive bar while they are down.

    // Vesper's ledger: every coin picked up in her hoard, which she means to collect on.
    static drawLedger(x, y) {
        var greed = GameState.greed
        var c = GameState.greedFrozen ? Vec4.new(1, 0.55, 0.2, 0.8 + (__clock * 5).sin * 0.2) : Vec4.new(1, 0.8, 0.3, 0.85)
        UI.rect(x, y + 3, 12, 12, Vec4.new(c.x, c.y, c.z, 0.9))
        UI.text("Ledger: %(greed) greed" + (GameState.greedFrozen ? "  (closed)" : ""), x + 20, y, 17, c, 0)
    }

    static drawCoopHud(dt) {
        // Level and objective, as alone.
        var level = GameState.level
        var w = UI.width
        var enemies = GameState.aliveEnemies
        panel(w - 348, 26, 320, 74)
        UI.text(level.title, w - 334, 34, 24, Vec4.new(1, 0.85, 0.6, 1), 0)
        UI.text(level.objective, w - 334, 64, 18, Vec4.new(0.85, 0.82, 0.78, 0.85), 0)
        if (enemies > 0) UI.text("%(enemies) left", w - 42, 34, 18, Vec4.new(0.85, 0.6, 1, 0.9), 2)
        var extra = 108
        if (Bounty.active) {
            UI.text("Bounty: %(Bounty.text)  %(Bounty.count)/%(Bounty.goal)", w - 334, extra, 16, Vec4.new(1, 0.75, 0.4, 0.8), 0)
            extra = extra + 22
        }
        if (GameState.bloodMoon) {
            UI.text("Blood moon: double coins", w - 334, extra, 17, Vec4.new(1, 0.35, 0.3, 0.75 + (__clock * 3).sin * 0.2), 0)
            extra = extra + 22
        }
        if (GameState.inHoard) drawLedger(w - 334, extra)

        var party = GameState.party
        var n = party.count
        var gap = 16
        var pw = Math.min(320, (w - 56 - gap * (n - 1)) / n)
        var ph = 118
        var py = UI.height - ph - 24
        for (i in 0...n) {
            drawMemberPanel(party[i], 28 + i * (pw + gap), py, pw, ph)
        }

        for (m in party) {
            var hero = m.obj
            if (hero != null) drawLeash(m, hero)
        }
        for (m in party) {
            var hero = m.obj
            if (hero != null) drawOverHero(m, hero)
        }
        drawToasts(dt)
        drawCard(dt)
        for (m in party) {
            var hero = m.obj
            if (hero != null && hero.health > 0 && !hero.isDown) drawHeroReticle(hero, Vec4.new(m.color.x, m.color.y, m.color.z, 0.9))
        }
    }

    static drawMemberPanel(m, x, y, w, h) {
        var c = m.color
        var hero = m.obj
        var health = hero != null ? hero.health : m.health
        var most = m.maxHealth
        var down = hero != null && hero.isDown
        panel(x, y, w, h)
        UI.rect(x, y, w, 4, c)
        UI.text(m.name, x + 12, y + 10, 22, c, 0)
        UI.text(m.hero != null ? m.hero.name : "", x + 56, y + 13, 18, Vec4.new(0.95, 0.85, 0.7, 0.9), 0)
        if (m.isDeviceLost) UI.text("NO PAD", x + w - 12, y + 13, 16, Vec4.new(1, 0.5, 0.4, 0.9), 2)
        if (down) {
            UI.text("DOWN", x + w - 12, y + 10, 22, Vec4.new(1, 0.35, 0.3, 0.7 + (__clock * 5).sin * 0.3), 2)
            bar(x + 12, y + 40, w - 24, 14, hero.reviveProgress, 0, Vec4.new(0.4, 1, 0.5, 1))
        } else {
            UI.text("%(health.ceil) / %(most)", x + w - 12, y + 13, 16, Vec4.new(0.95, 0.85, 0.7, 0.8), 2)
            var low = health < most * 0.3 ? (__clock * 6).sin * 0.15 : 0
            bar(x + 12, y + 40, w - 24, 14, health / most, 0, Vec4.new(0.75 + low, 0.1, 0.08, 1))
        }
        UI.rect(x + 14, y + 68, 12, 12, Vec4.new(1, 0.78, 0.25, 1))
        UI.text("%(m.gold)", x + 32, y + 63, 20, Vec4.new(1, 0.85, 0.45, 1), 0)
        UI.rect(x + 100, y + 65, 10, 15, Vec4.new(0.3, 0.85, 0.4, 1))
        UI.text("x%(m.potions)", x + 116, y + 63, 20, Vec4.new(0.6, 1, 0.65, 1), 0)
        var perks = []
        if (m.whetstone > 0) perks.add("M+%(m.whetstone * 15)\%")
        if (m.vigor > 0) perks.add("V+%(m.vigor * 20)")
        if (m.secondWinds > 0) perks.add("2nd")
        if (m.ironRind > 0) perks.add("R-%(m.ironRind * 10)\%")
        if (m.boneCharm) perks.add("Charm")
        if (perks.count > 0) UI.text(perks.join(" "), x + w - 12, y + 65, 15, Vec4.new(0.8, 0.6, 1, 0.85), 2)
        // The rest of the belt: Fury Draughts and Thunder Flasks, or the fury burning down.
        var row = y + 92
        if (m.furious) {
            UI.text("FURY", x + 14, row, 16, Vec4.new(1, 0.55, 0.35, 0.95), 0)
            UI.rect(x + 64, row + 6, w - 78, 7, Vec4.new(1, 1, 1, 0.1))
            UI.rect(x + 64, row + 6, (w - 78) * m.furyTime / 8, 7, Vec4.new(1, 0.4, 0.2, 0.95))
        } else if (m.fury > 0 || m.flask > 0) {
            UI.rect(x + 16, row + 2, 10, 14, Vec4.new(1, 0.4, 0.2, m.fury > 0 ? 1 : 0.25))
            UI.text("x%(m.fury)", x + 32, row - 2, 18, Vec4.new(1, 0.65, 0.5, m.fury > 0 ? 1 : 0.4), 0)
            UI.rect(x + 100, row + 2, 14, 14, Vec4.new(0.45, 0.75, 1, m.flask > 0 ? 1 : 0.25))
            UI.text("x%(m.flask)", x + 120, row - 2, 18, Vec4.new(0.7, 0.85, 1, m.flask > 0 ? 1 : 0.4), 0)
        }
        // The archer's bolts, or the reload.
        var ammo = hero != null && !down ? hero.ammo : null
        if (ammo != null) {
            var label = ammo[2] < 1 ? "RELOAD" : "%(ammo[0])/%(ammo[1])"
            UI.text(label, x + 176, y + 65, 16, Vec4.new(0.95, 0.85, 0.7, ammo[2] < 1 ? 0.6 : 0.85), 0)
        }
    }

    // Co-op: a hero straying from the others sees the leash's edge on the floor ahead of them,
    // dots in their colour that firm up as it pulls harder (ThirdPersonCamera.leashOf).
    static drawLeash(m, hero) {
        if (!GameState.coop || hero.health <= 0 || hero.isDown) return
        var l = ThirdPersonCamera.leashOf(hero)
        if (l == null) return
        var k = ThirdPersonCamera.leashPull(l[0] + 0.08)
        if (k <= 0) return
        var ax = ThirdPersonCamera.leashX
        var az = ThirdPersonCamera.leashZ
        var c = l[1]
        var d = hero.transform.position - c
        var at = (d.z / az).atan(d.x / ax)
        var y = hero.transform.position.y + 0.05
        var col = m.color
        var steps = 24
        for (i in 0..steps) {
            var u = i / steps * 2 - 1
            var a = at + u * 0.55
            var p = UI.worldToScreen(Vec3.new(c.x + a.cos * ax, y, c.z + a.sin * az))
            if (p.z > 0) {
                var s = 7 - u.abs * 3
                UI.rect(p.x - s * 0.5, p.y - s * 0.5, s, s, Vec4.new(col.x, col.y, col.z, k * 0.85 * (1 - u.abs * 0.8)))
            }
        }
    }

    // Over a hero's head: their tag, what they can use (with their button), or how close a
    // revive is while they are down.
    static drawOverHero(m, hero) {
        var p = UI.worldToScreen(hero.transform.position + Vec3.up * 2.5)
        if (p.z <= 0) return
        var c = m.color
        if (hero.isDown) {
            UI.text("%(m) DOWN", p.x, p.y - 30, 18, Vec4.new(1, 0.4, 0.35, 0.95), 1)
            UI.rect(p.x - 40, p.y - 6, 80, 8, Vec4.new(0, 0, 0, 0.7))
            UI.rect(p.x - 40, p.y - 6, 80 * hero.reviveProgress, 8, Vec4.new(0.4, 1, 0.5, 1))
            return
        }
        UI.text(m.name, p.x, p.y - 22, 18, Vec4.new(c.x, c.y, c.z, 0.9), 1)
        if (hero.focus != null && hero.health > 0) {
            var text = hero.focus.prompt
            var tw = UI.textWidth(text, 18) + 36
            var px = p.x - tw * 0.5
            UI.rect(px, p.y - 54, tw, 28, Vec4.new(0.03, 0.02, 0.04, 0.8))
            Prompts.drawCap("interact", Prompts.deviceOf(m), px + 14, p.y - 40, 20, Vec4.new(c.x, c.y, c.z, 1), Vec4.new(0.08, 0.05, 0.02, 1))
            UI.text(text, px + 30, p.y - 50, 18, Vec4.new(1, 0.95, 0.85, 1), 0)
        }
    }

    static drawEnemyBars() {
        if (Dares.on("unseen")) return
        for (e in GameState.enemies) {
            if (e.health > 0 && e.isValid && e != GameState.boss && !GameState.hidden(e.transform.position)) {
                var player = GameState.nearestHero(e.transform.position)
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

    // The boss's name and health along the top of the screen, once it has shown itself.
    static drawBossBar(dt) {
        var boss = GameState.boss
        var on = boss != null && boss.isValid && boss.revealed && boss.health > 0
        __bossShown = Math.damp(__bossShown, on ? 1 : 0, 6, dt)
        if (boss == null || !boss.isValid || __bossShown < 0.01) return
        var a = __bossShown
        var t = boss.health / boss.maxHealth
        __bossTrail = __bossTrail > t ? Math.damp(__bossTrail, t, 3, dt) : t
        var w = 560
        var x = UI.width * 0.5 - w * 0.5
        var y = 112
        UI.text(boss.title, UI.width * 0.5, y - 42, 30, Vec4.new(1, 0.85, 0.6, a), 1)
        UI.text(boss.subtitle, UI.width * 0.5, y - 14, 16, Vec4.new(0.85, 0.6, 1, 0.85 * a), 1)
        UI.rect(x - 2, y + 6, w + 4, 18, Vec4.new(0.85, 0.65, 0.35, 0.35 * a))
        UI.rect(x, y + 8, w, 14, Vec4.new(0.06, 0.02, 0.08, 0.9 * a))
        if (__bossTrail > t) UI.rect(x + w * t, y + 8, w * (__bossTrail - t), 14, Vec4.new(1, 0.9, 0.75, 0.85 * a))
        var c = boss.enraged ? Vec4.new(0.95, 0.25, 0.55, a) : Vec4.new(0.65, 0.3, 1, a)
        UI.rect(x, y + 8, w * t, 14, c)
        UI.rect(x, y + 8, w * t, 5, Vec4.new(1, 1, 1, 0.18 * a))
        // Phase marks where it changes its ways.
        for (m in boss.phaseMarks) UI.rect(x + w * m - 1, y + 6, 2, 18, Vec4.new(1, 0.9, 0.75, 0.5 * a))
        if (boss.warded) UI.text("WARDED", UI.width * 0.5, y + 30, 16, Vec4.new(0.85, 0.6, 1, (0.6 + (__clock * 8).sin * 0.3) * a), 1)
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
        var level = __targetLevel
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
        UI.text(GameState.coop ? "THE PARTY HAS FALLEN" : "YOU DIED", UI.width * 0.5, UI.height * 0.4, 64, Vec4.new(0.85, 0.1, 0.08, a), 1)
        if (__t > 1.5) {
            var p = 0.6 + (__clock * 3).sin * 0.3
            Prompts.hint(Online.puppet ? "Waiting for the host" : "Press %(again) to rise again", UI.width * 0.5, UI.height * 0.4 + 80, 24, Vec4.new(1, 0.9, 0.8, p), 1)
        }
    }

    static drawVictory() {
        var a = Math.min(__t / 1.5, 1)
        fullscreen(Vec4.new(0.02, 0.015, 0.03, a * 0.85))
        var w = UI.width
        var y = UI.height * 0.3
        var line = GameState.campaign.victoryLine
        UI.text(line, w * 0.5, y - 30, 20, Vec4.new(0.85, 0.6, 1, a), 1)
        var hoardWon = GameState.campaign.id == "hoard"
        UI.text(__trueEnd ? "True Victory" : (hoardWon ? "The Hoard Is Yours" : "Victory"), w * 0.5, y, 64, Vec4.new(1, 0.85, 0.45, a), 1)
        if (Dares.any) UI.text("Dared: " + Dares.active.map {|id| Dares.name(id) }.join(", "), w * 0.5, y + 72, 20, Vec4.new(1, 0.75, 0.35, a * 0.9), 1)

        var mins = (GameState.time / 60).floor
        var secs = (GameState.time % 60).floor
        var time = "%(mins):" + (secs < 10 ? "0" : "") + "%(secs)"
        var rows = [["Skeletons destroyed", "%(GameState.kills)"], ["Gold found", "%(GameState.partyGold)"], ["Time", time]]
        if (hoardWon) rows.insert(2, ["Greed on the ledger", "%(GameState.greed)"])
        for (i in 0...rows.count) {
            var ry = y + 110 + i * 40
            UI.text(rows[i][0], w * 0.5 - 180, ry, 24, Vec4.new(0.85, 0.82, 0.78, a), 0)
            UI.text(rows[i][1], w * 0.5 + 180, ry, 24, Vec4.new(1, 0.88, 0.6, a), 2)
        }
        // Before the true end, a hint at what the captive behind the sanctum gate is becoming.
        var hint = null
        if (!__trueEnd && GameState.campaign.id == "main" && !GameState.demigodSlain) {
            var runs = GameState.runsFinished
            if (runs == 1) hint = "Behind you, the captive's bones twitch."
            if (runs >= 2) hint = "Something behind the sanctum gate is waking."
        }
        // The first true ending: the merchant was keeping count all along.
        if (__trueEnd && __hoardOpened == true) hint = "Vesper, somewhere above: \"Thank you for your custom.\""
        if (hoardWon) hint = "\"Name your price.\" She never got to hear yours."
        if (hint != null && __t > 1.2) UI.text(hint, w * 0.5, y + 228, 20, Vec4.new(0.8, 0.6, 1, Math.min((__t - 1.2) / 1.5, 1) * 0.85), 1)
        // Until the captive rises, the next run suggests a hero that hasn't won yet.
        var next = !__trueEnd && GameState.campaign.id == "main" && !GameState.demigodSlain ? GameState.untriedHero : null
        if (next != null && __t > 1.6) UI.text("Next run, try the %(next.name).", w * 0.5, y + 252, 18, Vec4.new(1, 0.85, 0.6, Math.min((__t - 1.6) / 1.5, 1) * 0.8), 1)
        if (__trueEnd && __hoardOpened == true && __t > 1.6) UI.text("A new campaign is open: Vesper's Hoard", w * 0.5, y + 252, 18, Vec4.new(1, 0.8, 0.3, Math.min((__t - 1.6) / 1.5, 1) * 0.9), 1)
        // Vesper's first fall calls the last hero.
        if (hoardWon && __necroOpened == true && __t > 1.6) UI.text("A new hero answers the call: the Necromancer", w * 0.5, y + 252, 18, Vec4.new(0.7, 1, 0.35, Math.min((__t - 1.6) / 1.5, 1) * 0.9), 1)
        if (__t > 2 && Online.puppet) {
            UI.text("Waiting for the host", w * 0.5, y + 290, 24, Vec4.new(1, 0.9, 0.8, 0.6 + (__clock * 3).sin * 0.3), 1)
        } else if (__t > 2) {
            var p = 0.6 + (__clock * 3).sin * 0.3
            var dare = playAgainDare
            if (dare != null) {
                // Before the boss, the story is meant to be played again: dare them to.
                var pop = Math.min((__t - 2) / 0.4, 1)
                UI.text(dare[0], w * 0.5, y + 290, 34 + (1 - pop) * 10, Vec4.new(1, 0.8, 0.4, pop), 1)
                Prompts.hint(dare[1], w * 0.5, y + 334, 24, Vec4.new(1, 0.9, 0.8, p), 1)
                Prompts.hint("{ui_cancel} title screen", w * 0.5, y + 374, 18, Vec4.new(1, 0.9, 0.8, p * 0.6), 1)
            } else if (__trueEnd && GameState.hoardOpen) {
                Prompts.hint("Press %(again) to enter Vesper's Hoard", w * 0.5, y + 290, 24, Vec4.new(1, 0.8, 0.3, p), 1)
                Prompts.hint("{ui_cancel} title screen", w * 0.5, y + 330, 18, Vec4.new(1, 0.9, 0.8, p * 0.7), 1)
            } else {
                Prompts.hint("Press %(again) to play again", w * 0.5, y + 290, 24, Vec4.new(1, 0.9, 0.8, p), 1)
                Prompts.hint("{ui_cancel} title screen", w * 0.5, y + 330, 18, Vec4.new(1, 0.9, 0.8, p * 0.7), 1)
            }
        }
    }

    // What the victory screen says to get one more story run out of them, until the captive
    // rises: [headline, prompt], or null. The first win dares them into the harder second run;
    // the one before the boss run promises what's waiting.
    static playAgainDare {
        if (__trueEnd || GameState.campaign.id != "main" || GameState.demigodSlain) return null
        if (GameState.ascends) return ["One more run. It won't stay dead this time.", "Press %(again) to face what's waking"]
        return ["Think that was hard? We dare you to go again.", "Press %(again) for a harder run"]
    }
}
