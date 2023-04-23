import "random" for Random
import "engine" for File, Data, Input, Graphics

class Game {

    static config() {
        System.print("config")
    }

    static init() {
        System.print("init")

        var src = File.readTextFile("[game]/game.wren")
        System.print(src)
        File.writeTextFile("[game]/game2.wren", src)
        System.print(File.exists("[game]/game2.wren"))
    }

    static update(dt) {
    }

    static render() {
    }
}