import "random" for Random
import "engine" for Timer, Time, File

class Game {

    static config() {
        System.print("config")
    }

    static init() {
        System.print("init")

        //var src = File.readTextFile("[game]/game.wren")
        //System.print(src)
        //File.writeTextFile("[game]/game2.wren", src)
        //System.print(File.exists("[game]/game2.wren"))

        __timer = Timer.new()
        __timer.start()

        __timer2 = Timer.new()
        __timer2.start()
    }

    static update() {
        System.print(Time.deltaTime)
        System.print(Time.time)

        System.print(__timer.elapsed())
        if (__timer.elapsed() > 10) {
            __timer.start()
        }

        System.print(__timer2.elapsed())
        if (__timer2.elapsed() > 5) {
            __timer2.start()
        }
    }

    static render() {
    }
}