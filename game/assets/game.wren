import "gamestate" for GameState
import "fx" for Fx, Sfx
import "director" for Director

class Game {
    // Runs before the window opens. The title and window size live in
    // game/settings/game.json (edit them in the editor's Settings panel).
    static config() {
    }
    
    static init() {
        GameState.init()
        Sfx.init()
        Fx.init()
        Director.init()
    }

    static update() {
        Director.update()
    }

    static render() {
    }
}
