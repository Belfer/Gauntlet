foreign class DataTarget {
    construct new(i) {}
    static system { DataTarget.new(1) }
    static debug { DataTarget.new(2) }
    static game { DataTarget.new(3) }
    static player { DataTarget.new(4) }
}

class Data {
    static getBool(name) { getBool(name, DataTarget.game) }
    static getInt(name) { getInt(name, DataTarget.game) }
    static getUInt(name) { getUInt(name, DataTarget.game) }
    static getFloat(name) { getFloat(name, DataTarget.game) }
    static getDouble(name) { getDouble(name, DataTarget.game) }
    static getString(name) { getString(name, DataTarget.game) }
    
    foreign static getBool(name, target)
    foreign static getInt(name, target)
    foreign static getUInt(name, target)
    foreign static getFloat(name, target)
    foreign static getDouble(name, target)
    foreign static getString(name, target)

    foreign static setBool(name, value, target)
    foreign static setInt(name, value, target)
    foreign static setUInt(name, value, target)
    foreign static setFloat(name, value, target)
    foreign static setDouble(name, value, target)
    foreign static setString(name, value, target)
}

class Time {
    
    foreign static deltaTime
    foreign static time
}

class File {
    
    foreign static readTextFile(filename)
    foreign static writeTextFile(filename, text)
    foreign static exists(filename)
}

// TODO: Move these

class Device {
    
    static PlatformPC      { 0 }
    static PlatformPS5     { 1 }
    static PlatformSwitch  { 2 }

    //foreign static getPlatform()
    //foreign static canClose()
    //foreign static requestClose()
}

foreign class Timer {
    construct new() {}
    
    foreign start()
    foreign elapsed()
}