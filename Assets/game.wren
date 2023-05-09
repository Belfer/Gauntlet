import "random" for Random
import "core" for Timer, Time, File
import "math" for Vec3
import "ecs" for Entity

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

        var v1 = Vec3.new(1, 0, 0)
        var v2 = Vec3.new(0, 1, 0)
        System.print(Vec3.dot(v1, v2))
        System.print(Vec3.cross(v1, v2))
        System.print(v1[0])
        
        v1.set(0, 1, 2)
        System.print(v1[2])
        
        var v3 = v1 + v2
        System.print(v3)
        Vec3.normalize(v3)
        System.print(v3)

        System.print(v3 - v2)
        System.print(-v2)

        System.print(v2 * 2)
        System.print(v2 / 2)

        var e = Entity.new()
        System.print(e.isValid())
    }

    static update() {
        //System.print(Time.deltaTime)
        //System.print(Time.time)

        //System.print(__timer.elapsed())
        //if (__timer.elapsed() > 10) {
        //    __timer.start()
        //}
        //System.print(__timer2.elapsed())
        //if (__timer2.elapsed() > 5) {
        //    __timer2.start()
        //}
    }

    static render() {
    }
}