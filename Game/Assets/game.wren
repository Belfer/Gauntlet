import "core" for Data, DataTarget
import "testcpp" for TestCpp
import "framework" for GameObject

class Game {
    static config() {
        Data.setString("Title", "Guantlet", DataTarget.system)
        Data.setInt("Width", 800, DataTarget.system)
        Data.setInt("Height", 600, DataTarget.system)
        Data.setBool("Fullscreen", false, DataTarget.system)
    }

    static checkType(t) {
        System.print(t)
    }

    static init() {
        GameObject.init()

        TestCpp.test()
    }

    static update() {
        GameObject.update()
    }

    static render() {
    }
}