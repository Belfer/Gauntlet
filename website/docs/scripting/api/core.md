---
title: core module
sidebar_label: core
---

```wren
import "core" for Time, Data, DataTarget, File, Timer, Device
```

Time, settings and save games, text files, and a stopwatch.

## Time

The frame clock. All members are static.

| Member | Description |
|---|---|
| `Time.deltaTime` | Seconds since the last frame, multiplied by `Time.scale`. Long frames are clamped to 0.1 s before scaling. Use it for anything that moves. |
| `Time.unscaledDeltaTime` | Seconds since the last frame, ignoring `Time.scale` (still clamped to 0.1 s). |
| `Time.time` | Seconds of game time so far: the sum of every `deltaTime`, so it slows and stops with `Time.scale`. |
| `Time.scale` | The time scale, 1 by default. |
| `Time.scale=(v)` | Sets the time scale. 0 freezes `deltaTime`; Gilded Sin uses a tiny value for hit-stop. The editor sets it back to 1 each time you play or stop. |

```wren
_spin = _spin + Time.deltaTime * 180
```

## DataTarget

Which settings file a value lives in. Used by `Data`.

| Value | File |
|---|---|
| `DataTarget.none` | No file. |
| `DataTarget.system` | `[save]/system.json`: this user's window and device settings. |
| `DataTarget.game` | The project file, `<Name>.project`. A packaged game only reads it. |
| `DataTarget.player` | `[save]/player.json`: the save game. |
| `DataTarget.debug` | `[save]/debug.json`: debug toggles. |

`[save]` is `%APPDATA%/<Title>` for a game and the project's `user/` folder in the editor. See [Settings declared by scripts](../overview.md#settings-declared-by-scripts).

## Data

Reads, writes and declares named settings. All members are static.

### Get

Each returns the stored value. If the setting doesn't exist yet, it stores `value` and returns it.

| Method | Description |
|---|---|
| `Data.getBool(name, value, target)` | A Bool setting. |
| `Data.getInt(name, value, target)` | An integer setting. |
| `Data.getUInt(name, value, target)` | An unsigned integer setting. |
| `Data.getFloat(name, value, target)` | A float setting. |
| `Data.getDouble(name, value, target)` | A double setting. |
| `Data.getString(name, value, target)` | A String setting. |

Each also has a two-argument form, `Data.getBool(name, value)` and so on, which uses `DataTarget.game`.

### Set

Each stores the value, creating the setting if needed.

| Method | Description |
|---|---|
| `Data.setBool(name, value, target)` | Stores a Bool. |
| `Data.setInt(name, value, target)` | Stores an integer. |
| `Data.setUInt(name, value, target)` | Stores an unsigned integer. |
| `Data.setFloat(name, value, target)` | Stores a float. |
| `Data.setDouble(name, value, target)` | Stores a double. |
| `Data.setString(name, value, target)` | Stores a String. |

Each also has a two-argument form, `Data.setBool(name, value)` and so on, which uses `DataTarget.game`.

The files are written when the game closes. A packaged game never writes the project file, so values set on `DataTarget.game` don't persist there.

### Declare

Declares a setting a script owns: its default, stored when the file doesn't have it yet, and a description. The editor's Settings panel shows the description and doesn't list declared settings as unused. Call these in `Game.config()`.

| Method | Description |
|---|---|
| `Data.declareBool(name, value, target, description)` | Declares a Bool setting. |
| `Data.declareInt(name, value, target, description)` | Declares an integer setting. |
| `Data.declareUInt(name, value, target, description)` | Declares an unsigned integer setting. |
| `Data.declareFloat(name, value, target, description)` | Declares a float setting. |
| `Data.declareDouble(name, value, target, description)` | Declares a double setting. |
| `Data.declareString(name, value, target, description)` | Declares a String setting. |

```wren
Data.declareFloat("Music Volume", 0.8, DataTarget.system, "Music volume, 0 to 1")
```

## File

Whole text files. Paths can start with a prefix such as `[assets]`, `[project]` or `[save]`. All members are static.

| Method | Description |
|---|---|
| `File.readTextFile(filename)` | Returns the file's text. |
| `File.writeTextFile(filename, text)` | Writes `text` to the file, replacing it. Returns whether it worked. |
| `File.exists(filename)` | Whether the file exists. |

## Benchmark

Timed runs for comparing machines and settings. Start the game with `--bench [seconds]` (for example `GildedSin --bench 8`); a script then walks through the parts it wants measured. `finish()` writes the report to the log and to `[save]/bench.txt` and quits. The report has the GPU, your notes and, for each part, the frame times (average, p50, p95, p99, max), draw calls, triangles, buffer uploads and binds per frame, time per profiler category and the slowest profiler scopes. All members are static.

| Member | Description |
|---|---|
| `Benchmark.requested` | Whether the game was started with `--bench`. |
| `Benchmark.seconds` | How long to measure each part: the number after `--bench`, or 10. |
| `Benchmark.begin(name)` | Starts measuring a part called `name`. |
| `Benchmark.end()` | Stops measuring the current part. |
| `Benchmark.note(text)` | Adds a line to the report's header, such as the settings used. |
| `Benchmark.finish()` | Writes the report and quits. |

```wren
if (Benchmark.requested) {
    Benchmark.note("Shadows: 2 lights")
    Benchmark.begin("Great Hall")
    // ... Benchmark.seconds later:
    Benchmark.end()
    Benchmark.finish()
}
```

Gilded Sin's benchmark (in [director.wren](https://github.com/Belfer/Gauntlet/blob/main/demo/assets/Scripts/director.wren)) starts a run with god mode on and VSync off, and measures the Great Hall, the Crypt, the Bone Sanctum and The Breach.

## Timer

A stopwatch on the real clock, not affected by `Time.scale`.

| Member | Description |
|---|---|
| `Timer.new()` | Creates a timer. |
| `start()` | Starts, or restarts, timing. |
| `elapsed()` | Seconds since `start()`. |

```wren
var timer = Timer.new()
timer.start()
// ...
System.print("Took %(timer.elapsed()) s")
```

## Device

Platform constants. Nothing in the API takes or returns them yet.

| Member | Value |
|---|---|
| `Device.PlatformPC` | 0 |
| `Device.PlatformPS5` | 1 |
| `Device.PlatformSwitch` | 2 |
