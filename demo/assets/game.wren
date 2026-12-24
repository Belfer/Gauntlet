import "core" for Time, Data, DataTarget
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "director" for Director
import "cheats" for Cheats
import "settings" for Settings
import "horde" for Horde
import "prompts" for Prompts
import "online" for Online

class Game {
    // Runs before the window opens. The title and window size live in
    // GildedSin.project (edit them in the editor's Settings panel).
    static config() {
        Data.declareInt("Runs Finished", 0, DataTarget.player, "Story runs won. From the third run the captive in the sanctum rises as the demigod.")
        Data.declareBool("Demigod Slain", false, DataTarget.player, "Whether the demigod (the true final boss) has been beaten.")
        Data.declareInt("Heroes Won", 0, DataTarget.player, "Which heroes have won a story run, one bit each in the order of the hero picker.")
        Data.declareInt("Dares Beaten", 0, DataTarget.player, "Which dares (dares.wren) have been beaten in a won story run, one bit each in the order of Dares.all.")
        Data.declareInt("Achievements", 0, DataTarget.player, "Achievements unlocked (achievements.wren), one bit each in the order of Achievements.list.")
        Data.declareInt("Barrels Smashed", 0, DataTarget.player, "Barrels smashed over every run, for the Cooper's Bane achievement.")
        Data.declareInt("Heroes Trained", 0, DataTarget.player, "Which heroes have finished or skipped their training room, one bit each in the order of the hero picker.")
        Data.declareInt("Demo Runs Won", 0, DataTarget.game, "Demo builds: story runs counted as already won, so the run where the captive rises comes sooner (1: the boss is on the second run).")
        Data.declareBool("Demo Unchained", false, DataTarget.game, "Demo builds: the captive in the sanctum rises as the demigod on every run, not only from the third.")
        // Graphics settings (settings.wren), changed in the game's Settings menu.
        Data.declareInt("Shadow Quality", 3, DataTarget.player, "Torch shadows: 0 off, 1 low (one light, hard), 2 medium (two lights, soft), 3 high (four lights, soft).")
        Data.declareInt("Render Scale", 2, DataTarget.player, "Scene resolution: 0 is 50\%, 1 is 75\%, 2 is 100\%.")
        Data.declareInt("Bloom", 1, DataTarget.player, "Glow around bright light: 0 off, 1 on.")
        Data.declareInt("Particles", 2, DataTarget.player, "Particle amount: 0 low, 1 medium, 2 high.")
        Data.declareInt("Detail", 2, DataTarget.player, "Set dressing around the levels (dressing.wren): 0 low (big pieces), 1 medium, 2 high (every candle).")
        Data.declareInt("Ambient Occlusion", 1, DataTarget.player, "Screen-space ambient occlusion (render.wren): 0 off, 1 on.")
        Data.declareInt("VSync", 1, DataTarget.player, "Wait for the screen's refresh: 0 off, 1 on.")
        Data.declareInt("Fullscreen", 0, DataTarget.player, "Fill the whole screen: 0 off (a window), 1 on. Ignored in the editor.")
        Data.declareString("Join Address", "127.0.0.1", DataTarget.player, "The address Online > Join last used (the host's IP; the port is the Network Port setting).")
        Data.declareBool("Hoard Open", false, DataTarget.player, "Whether the true ending has opened Vesper's Hoard, the last campaign.")
        Data.declareBool("Vesper Slain", false, DataTarget.player, "Whether Vesper, the Gilded Sin, has been beaten.")
        Data.declareBool("Graphics Detected", false, DataTarget.player, "Whether the first launch has picked a quality preset for this computer's graphics (Settings.detect).")
    }
    
    static init() {
        GameState.init()
        Sfx.init()
        Fx.init()
        Settings.detect()
        Settings.apply()
        Prompts.init()
        Online.init()
        Director.init()
        Horde.init()
        Cheats.init()
    }

    static update() {
        Director.update()
        Online.update()
        Horde.update()
        Cheats.update(Time.unscaledDeltaTime)
    }

    static render() {
    }
}
