import "core" for Data, DataTarget
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "director" for Director

class Game {
    static config() {
        Data.setString("Title", "Gauntlet", DataTarget.system)
        Data.setInt("Width", 1280, DataTarget.system)
        Data.setInt("Height", 720, DataTarget.system)
        Data.setBool("Fullscreen", false, DataTarget.system)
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
