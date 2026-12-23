---
title: audio module
sidebar_label: audio
---

```wren
import "audio" for Audio
```

Sound effects and music through the engine's software mixer. For how audio fits into a project, see [Audio](../../guides/audio.md).

## Audio

All members are static. Clips are paths to Ogg files, such as `"[assets]/Audio/World/pickup.ogg"`. A clip is decoded the first time it's used and cached after that.

| Method | Description |
|---|---|
| `Audio.preload(path)` | Decodes and caches a clip now, so its first play doesn't stall. Returns `false` if the file can't be read. |
| `Audio.play(path, volume, pitch)` | Plays a clip once, not positioned. `pitch` 1 is normal speed. |
| `Audio.playAt(path, position, volume, pitch)` | Plays a clip once at a world position (`Vec3`). It fades with distance from the listener and is panned left and right. |
| `Audio.playMusic(path, volume, fadeSeconds)` | Plays a looping music track. Starting a new track crossfades from the old one over `fadeSeconds`. |
| `Audio.stopMusic(fadeSeconds)` | Fades the music out. |
| `Audio.stopAll()` | Stops every sound. The editor does this when you stop playing. |
| `Audio.masterVolume=(v)` | Sets the overall volume. |

The listener is the object with an `AudioListener` component; Gilded Sin puts one on its camera.

Gilded Sin's `Sfx` class preloads every clip in `Sfx.init()`, picks a random variant and adds a little pitch jitter so repeats don't sound the same:

```wren
static path(name) { "[assets]/Audio/" + name + ".ogg" }

static play(name, volume) { Audio.play(pick(name), volume, __rng.float(0.94, 1.06)) }

static at(name, position, volume, pitch) {
    Audio.playAt(pick(name), position, volume, pitch * __rng.float(0.92, 1.08))
}
```
