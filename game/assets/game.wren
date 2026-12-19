import "core" for Data, DataTarget

class Game {
    static config() {
        Data.setString("Title", "Gauntlet", DataTarget.system)
        Data.setInt("Width", 1280, DataTarget.system)
        Data.setInt("Height", 720, DataTarget.system)
        Data.setBool("Fullscreen", false, DataTarget.system)
    }
    
    static init() {
    }

    static update() {
    }

    static render() {
    }
}