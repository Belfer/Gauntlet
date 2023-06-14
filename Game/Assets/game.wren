import "core" for Data, DataTarget
import "testcpp" for TestCpp

class Game {
    static config() {
        Data.getSetString("Title", "Guantlet", DataTarget.system)
        Data.getSetInt("Width", 800, DataTarget.system)
        Data.getSetInt("Height", 600, DataTarget.system)
        Data.getSetBool("Fullscreen", false, DataTarget.system)
    }

    static init() {
        TestCpp.test()
    }

    static update() {
    }

    static render() {
    }
}