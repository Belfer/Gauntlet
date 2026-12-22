import "core" for Time, Data, DataTarget
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "director" for Director
import "cheats" for Cheats

class Game {
    // Runs before the window opens. The title and window size live in
    // Dungeon.project (edit them in the editor's Settings panel).
    static config() {
        Data.declareInt("Runs Finished", 0, DataTarget.player, "Story runs won. From the third run the captive in the sanctum rises as the demigod.")
        Data.declareBool("Demigod Slain", false, DataTarget.player, "Whether the demigod (the true final boss) has been beaten.")
        Data.declareInt("Heroes Won", 0, DataTarget.player, "Which heroes have won a story run, one bit each in the order of the hero picker.")
        Data.declareInt("Heroes Trained", 0, DataTarget.player, "Which heroes have finished or skipped their training room, one bit each in the order of the hero picker.")
        Data.declareInt("Demo Runs Won", 0, DataTarget.game, "Demo builds: story runs counted as already won, so the run where the captive rises comes sooner (1: the boss is on the second run).")
        Data.declareBool("Demo Unchained", false, DataTarget.game, "Demo builds: the captive in the sanctum rises as the demigod on every run, not only from the third.")
    }
    
    static init() {
        GameState.init()
        Sfx.init()
        Fx.init()
        Director.init()
        Cheats.init()
    }

    static update() {
        Director.update()
        Cheats.update(Time.unscaledDeltaTime)
    }

    static render() {
    }
}
