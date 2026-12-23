---
title: Audio
sidebar_label: Audio
---

Gauntlet has a small software mixer. Scripts play sounds and music through the `Audio` class; an AudioListener component says where the ears are.

## Clips

Clips are **Ogg Vorbis** (`.ogg`) files under `assets/`. Each clip is decoded the first time it's played (or preloaded), mixed down to mono, resampled to 44.1 kHz and kept in memory, so playing it again costs nothing.

Select a clip in the asset browser and click **Play** in the Inspector to hear it; **Stop** stops every sound.

:::note
Only Ogg Vorbis files play. Convert other formats, such as WAV, to `.ogg` first.
:::

## Playing sounds

```wren
import "audio" for Audio

Audio.play("[assets]/Audio/UI/select.ogg", 1, 1)                       // volume, pitch
Audio.playAt("[assets]/Audio/Combat/hit_0.ogg", transform.position, 0.8, 1)
```

- `play(path, volume, pitch)` plays a sound as it is, the same in both ears: interface sounds, the player's own sounds.
- `playAt(path, position, volume, pitch)` plays a sound at a place in the world. It's panned left or right and fades with distance from the listener.
- Pitch is a speed ratio: 1 is as recorded, 2 is an octave up and twice as fast. Small random changes (0.9 to 1.1) keep repeated sounds from sounding mechanical.
- `preload(path)` decodes a clip ahead of time, so the first play doesn't stall the frame. Preload a level's sounds when it starts.

Sounds are fire-and-forget: there's no handle to stop one sound. Up to 48 sounds play at once; past that, a new sound replaces the oldest sound effect that's still playing.

## 3D panning and falloff

`playAt` works out where the sound is from the listener:

- Within 2 m it plays at full volume. From there it fades in a straight line to silence at 28 m.
- It's panned by how far to the left or right of the listener it is, with constant-power panning so it doesn't dip in the middle. It never goes fully into one ear.

The listener is the first object in the scene with an **AudioListener** and a Transform. Put one on the camera for a view-based mix, or on the player. Without one, sounds are heard from where the last listener was (the world origin when the game starts).

## Music

```wren
Audio.playMusic("[assets]/Audio/Music/dungeon_ambience.ogg", 0.35, 1.5)   // volume, fade-in seconds
Audio.stopMusic(1.5)                                       // fade-out seconds
```

- Music loops until it's stopped.
- Starting a new track crossfades from the old one over the fade time.
- Starting the track that's already playing just changes its volume, so it's safe to call every time a level loads.

The Gilded Sin sample starts its ambient track this way, and plays short stingers for a finished level, victory and defeat.

## Volume

```wren
Audio.masterVolume = 0.5
```

The master volume applies to everything. The mixer softly limits the output, so many loud sounds at once don't crackle.

`Audio.stopAll()` stops every sound and the music. The editor calls it when you stop playing, so nothing carries on after a run.

## AudioListener and AudioSource

| Component | What it does |
|---|---|
| AudioListener | Marks the ears. It has no fields. |
| AudioSource | A marker for objects that make sound. It has no fields in 1.0: play sounds from scripts with `Audio`. |

In the scene view, objects without a mesh show headphones for an AudioListener and a speaker for an AudioSource.

See the [audio API](../scripting/api/audio.md).
