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

<!-- api Audio -->

The listener is the object with an `AudioListener` component; Gilded Sin puts one on its camera.

Gilded Sin's `Sfx` class preloads every clip in `Sfx.init()`, picks a random variant and adds a little pitch jitter so repeats don't sound the same:

```wren
static path(name) { "[assets]/Audio/" + name + ".ogg" }

static play(name, volume) { Audio.play(pick(name), volume, __rng.float(0.94, 1.06)) }

static at(name, position, volume, pitch) {
    Audio.playAt(pick(name), position, volume, pitch * __rng.float(0.92, 1.08))
}
```
