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

<!-- api Time -->

```wren
_spin = _spin + Time.deltaTime * 180
```

## DataTarget

Which settings file a value lives in. Used by `Data`.

<!-- api DataTarget -->

`[save]` is `%APPDATA%/<Title>` for a game and the project's `user/` folder in the editor. See [Settings declared by scripts](../overview.md#settings-declared-by-scripts).

## Data

Reads, writes and declares named settings. All members are static.

### Get

Each returns the stored value. If the setting doesn't exist yet, it stores `value` and returns it.

<!-- api Data: Get -->

Without `target`, they use `DataTarget.game`.

### Set

Each stores the value, creating the setting if needed.

<!-- api Data: Set -->

Without `target`, they use `DataTarget.game`.

The files are written when the game closes. A packaged game never writes the project file, so values set on `DataTarget.game` don't persist there.

### Declare

Declares a setting a script owns: its default, stored when the file doesn't have it yet, and a description. The editor's Settings panel shows the description and doesn't list declared settings as unused. Call these in `Game.config()`.

<!-- api Data: Declare -->

```wren
Data.declareFloat("Music Volume", 0.8, DataTarget.system, "Music volume, 0 to 1")
```

## File

Whole text files. Paths can start with a prefix such as `[assets]`, `[project]` or `[save]`. All members are static.

<!-- api File -->

## Benchmark

Timed runs for comparing machines and settings. Start the game with `--bench [seconds]` (for example `GildedSin --bench 8`); a script then walks through the parts it wants measured. `finish()` writes the report to the log and to `[save]/bench.txt` and quits. The report has the GPU, your notes and, for each part, the frame times (average, p50, p95, p99, max), draw calls, triangles, buffer uploads and binds per frame, time per profiler category and the slowest profiler scopes. All members are static.

<!-- api Benchmark -->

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

<!-- api Timer -->

```wren
var timer = Timer.new()
timer.start()
// ...
System.print("Took %(timer.elapsed()) s")
```

## Device

Platform constants. Nothing in the API takes or returns them yet.

<!-- api Device -->
