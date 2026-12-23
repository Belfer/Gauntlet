import "meta" for Meta

class Time {
    /// Seconds of game time so far: the sum of every `deltaTime`, so it slows and stops with `Time.scale`.
    foreign static time
    /// Seconds since the last frame, multiplied by `Time.scale`. Long frames are clamped to 0.1 s before scaling. Use it for anything that moves.
    foreign static deltaTime
    /// Seconds since the last frame, ignoring `Time.scale` (still clamped to 0.1 s).
    foreign static unscaledDeltaTime
    /// The time scale, 1 by default.
    foreign static scale
    /// Sets the time scale. 0 freezes `deltaTime`; Gilded Sin uses a tiny value for hit-stop. The editor sets it back to 1 each time you play or stop.
    foreign static scale=(v)
}

foreign class DataTarget {
    /// @internal
    construct new(i) {}
    
    /// No file.
    foreign static none
    /// `[save]/system.json`: this user's window and device settings.
    foreign static system
    /// `[save]/debug.json`: debug toggles.
    foreign static debug
    /// The project file, `<Name>.project`. A packaged game only reads it.
    foreign static game
    /// `[save]/player.json`: the save game.
    foreign static player
}

class Data {
    //! Get
    // Each returns the stored value; a setting that doesn't exist yet is stored first. Without
    // a target, DataTarget.game.
    /// A Bool setting.
    foreign static getBool(name, value, target)
    static getBool(name, value) { getBool(name, value, DataTarget.game) }
    /// An integer setting.
    foreign static getInt(name, value, target)
    static getInt(name, value) { getInt(name, value, DataTarget.game) }
    /// An unsigned integer setting.
    foreign static getUInt(name, value, target)
    static getUInt(name, value) { getUInt(name, value, DataTarget.game) }
    /// A float setting.
    foreign static getFloat(name, value, target)
    static getFloat(name, value) { getFloat(name, value, DataTarget.game) }
    /// A double setting.
    foreign static getDouble(name, value, target)
    static getDouble(name, value) { getDouble(name, value, DataTarget.game) }
    /// A String setting.
    foreign static getString(name, value, target)
    static getString(name, value) { getString(name, value, DataTarget.game) }

    //! Set
    /// Stores a Bool.
    foreign static setBool(name, value, target)
    static setBool(name, value) { setBool(name, value, DataTarget.game) }
    /// Stores an integer.
    foreign static setInt(name, value, target)
    static setInt(name, value) { setInt(name, value, DataTarget.game) }
    /// Stores an unsigned integer.
    foreign static setUInt(name, value, target)
    static setUInt(name, value) { setUInt(name, value, DataTarget.game) }
    /// Stores a float.
    foreign static setFloat(name, value, target)
    static setFloat(name, value) { setFloat(name, value, DataTarget.game) }
    /// Stores a double.
    foreign static setDouble(name, value, target)
    static setDouble(name, value) { setDouble(name, value, DataTarget.game) }
    /// Stores a String.
    foreign static setString(name, value, target)
    static setString(name, value) { setString(name, value, DataTarget.game) }

    //! Declare
    // Declare the settings a script owns, in Game.config(): the editor's Settings panel then
    // shows their description and doesn't list them as unused.
    //   Data.declareFloat("Music Volume", 0.8, DataTarget.system, "Music volume, 0 to 1")
    /// Declares a Bool setting.
    foreign static declareBool(name, value, target, description)
    /// Declares an integer setting.
    foreign static declareInt(name, value, target, description)
    /// Declares an unsigned integer setting.
    foreign static declareUInt(name, value, target, description)
    /// Declares a float setting.
    foreign static declareFloat(name, value, target, description)
    /// Declares a double setting.
    foreign static declareDouble(name, value, target, description)
    /// Declares a String setting.
    foreign static declareString(name, value, target, description)
}

// Repeatable performance runs. Start the game with --bench [seconds]: the game's scripts
// measure the parts they choose between begin and end, and finish writes [save]/bench.txt
// (frame times, time per category, the costliest scopes, GPU work) and quits.
class Benchmark {
    /// Whether the game was started with `--bench`.
    foreign static requested
    /// How long to measure each part: the number after `--bench`, or 10.
    foreign static seconds
    /// Starts measuring a part called `name`.
    foreign static begin(name)
    /// Stops measuring the current part.
    foreign static end()
    /// Writes the report and quits.
    foreign static finish()
    /// Adds a line to the report's header, such as the settings used.
    foreign static note(text)
}

class File {
    /// Returns the file's text.
    foreign static readTextFile(filename)
    /// Writes `text` to the file, replacing it. Returns whether it worked.
    foreign static writeTextFile(filename, text)
    /// Whether the file exists.
    foreign static exists(filename)
}

// TODO: Move these

class Device {
    /// 0
    static PlatformPC      { 0 }
    /// 1
    static PlatformPS5     { 1 }
    /// 2
    static PlatformSwitch  { 2 }

    //foreign static getPlatform()
    //foreign static canClose()
    //foreign static requestClose()
}

foreign class Timer {
    /// Creates a timer.
    construct new() {}
    
    /// Starts, or restarts, timing.
    foreign start()
    /// Seconds since `start()`.
    foreign elapsed()
}

//foreign class Resource {
//    foreign static create(type, filename)
//
//    foreign getData(type)
//    foreign handle
//    foreign isValid
//    foreign isLoaded
//
//    foreign load(filename)
//    //foreign loadData(data)
//    foreign save(filename)
//    foreign unload()    
//}