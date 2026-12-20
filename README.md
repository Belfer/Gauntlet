# Gauntlet

A top-down dungeon crawler inspired by the arcade classic [Gauntlet](https://en.wikipedia.org/wiki/Gauntlet_(1985_video_game)), built on **bx**, my own C++ engine with an integrated editor and script debugger.

![Gameplay](docs/media/gameplay.gif)

![The three levels and the loading screen](docs/media/levels.jpg)

## Highlights

- **Custom engine (bx):** ECS, resource system, OpenGL 4.6 renderer, Bullet physics, a software audio mixer and Wren scripting.
- **Editor:** scene view with picking and transform gizmos, hierarchy, inspector, asset browser, console and profiler. Undo and redo cover every scene edit. Press F5 to play in the dockable Game panel, or F11 to give the game the whole window.
- **Script editor and debugger:** edit Wren scripts in the editor and save to hot-reload them. Set breakpoints, step through code, and inspect the call stack and variables while the game is paused.
- **Gameplay in script:** the player, enemies, items, camera, HUD and level flow are all Wren scripts.
- **Combat:** a four-hit combo with a heavy finisher, blocking, potions, and swings that knock mage spells back at their caster.
- **Three levels:** the Great Hall, the Crypt and the Bone Sanctum, joined by a loading screen. Each level has chests, levers, gates and pressure seals.
- **Rendering:** every torch is shaded per pixel with a smooth falloff. The four torches nearest the camera cast soft shadows. Also a sky, fog, transparent spells, particles and animation blending.
- **Scriptable render pipeline:** the frame is put together by a Wren class, in the spirit of Unity's SRP. The game's pipeline renders into HDR, then adds bloom, an outline around the object you can use, and the tonemap.
- **Materials from shaders:** a shader declares its properties in comments. The editor shows a widget for each one, and scripts can override them per object, as the dissolve on dying skeletons and the lava in the Sanctum do.
- **GameObjects from scripts:** a Wren GameObject class marks getters as editable properties. A `.gameobject` asset uses that script and sets its own defaults, like an Unreal blueprint (or a material using a shader). Drag one into the scene; its values stay linked to the asset until you change them on the object.
- **Audio:** Ogg clips with 3D panning, footsteps, combat sounds and music crossfades.

![Script debugger paused at a breakpoint](docs/media/debugger.jpg)

![Editor](docs/media/editor.jpg)

## Controls

| Game | |
|---|---|
| WASD | Move |
| Mouse | Aim |
| Left mouse | Attack (click again to chain the combo) |
| Right mouse | Block |
| E | Use (chests, levers) |
| Q | Drink a potion |
| R / Enter | Retry after death |

| Editor | |
|---|---|
| Right mouse + WASD / QE | Fly camera |
| Mouse wheel (while flying) | Camera speed |
| Shift | Move faster |
| W / E / R | Move / rotate / scale gizmo |
| Ctrl + Z / Ctrl + Y | Undo / redo |
| Ctrl + D / Delete | Duplicate / delete the selected object |
| Ctrl + S | Save the scene |
| Ctrl + R | Reload scripts and the scene |
| Ctrl + 1 to 7 | Show or hide Scene, Game, Inspector, Assets, Console, Script Editor, Debugger |
| F5 / F6 / F7 | Play or stop / pause / next frame |
| F11 | Maximize the game while playing |

The game only gets keyboard and mouse input while the Game panel is focused: click it to play. View > Reset layout puts the panels back where they started.

| Script editor | |
|---|---|
| Ctrl + S | Save (reloads scripts when not playing) |
| Ctrl + wheel, Ctrl + = / - / 0 | Bigger / smaller / default text |
| F9 or click the gutter | Toggle breakpoint |
| F5 | Continue (while paused) |
| F10 / F11 / Shift + F11 | Step over / into / out |

Open a script by double-clicking a `.wren` file in the asset browser.

## Render pipelines and materials

A shader declares the properties its materials can set. The engine adds the uniforms, and the inspector shows a slider, colour picker or texture slot for each:

```glsl
// @property Albedo texture white
// @property Dissolve float 0 range(0, 1)
// @property DissolveEdge color (1, 0.45, 0.15, 1)
// @blend alpha        (optional: @cull, @queue, @depthwrite too)
```

Scripts can change them per renderer, e.g. `meshRenderer.setFloat("Dissolve", t)`.

The frame is built by a Wren class that extends `RenderPipeline`. The engine finds it by name (`Render Pipeline` in the game settings) and calls it for every camera, including the editor's scene view. The project's pipeline is [render.wren](game/assets/Scripts/render.wren); in short:

```wren
class ForwardPipeline is RenderPipeline {
    construct new() {
        _composite = Material.new("[assets]/Shaders/Post/Composite.shader")
    }

    render(context, camera) {
        var hdr = context.temporary(1, true)
        context.drawShadows()
        context.setTarget(hdr)
        context.clearBackground()
        context.setupCamera()
        context.drawRenderers(RenderQueue.geometry, Layers.all, null)
        context.drawSky()
        context.drawRenderers(RenderQueue.translucent, Layers.all, null)
        context.drawParticles()
        context.blit(hdr, null, _composite)   // tonemap into the camera's target
    }
}
```

If there is no pipeline, or it fails, the engine falls back to a built-in one.

## GameObjects and their scripts

A Wren script defines a GameObject class, the way a shader defines what a material can be. A getter marked with a `#!property` attribute becomes a field in the inspector:

```wren
class SkeletonWarrior is SkeletonMelee {
    #!property(type = "float", default = 175, min = 1, max = 500, tip = "Hit points")
    maxHealth { property("maxHealth") }

    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/Axe.gameobject")
    weaponFile { property("weaponFile") }
}
```

Types are `float`, `int`, `bool`, `string`, `color`, `vec3` and `asset`.

A `.gameobject` asset uses a script class and sets its own defaults for it, much like a blueprint in Unreal. `property(name)` returns the first value it finds:

1. the value set on the object in the scene;
2. the value in the `.gameobject` asset it came from (and the asset that one came from);
3. the default in the script.

In the editor:

- Select a `.gameobject` asset to change its defaults. Every object made from it that doesn't set its own value picks up the change.
- Drag a `.gameobject` into the Scene view or the hierarchy to add one to the scene.
- Drag an object from the hierarchy into the asset browser to save it as a `.gameobject`.
- Right-click in the asset browser and choose New GameObject to start one from a script class.
- On an object in the scene, a greyed-out name means the value comes from its asset or the script. The reset button clears the object's own value, and Apply to asset moves its values into the `.gameobject`.

The levels' skeletons, chests and torches come from the `.gameobject` assets in `game/assets/GameObjects`.

Saved scenes also record each object's world-space `bounds` (its meshes) and `colliderBounds`, so tools can check placement without opening the editor. `GauntletEditor.exe --resave <scene>...` loads and saves scenes to refresh them; `tools/levelgen.py` runs it after generating the levels.

## Build

Requires CMake 3.25+ and, on Windows, Visual Studio 2022. One build makes both `Gauntlet.exe` (the game) and `GauntletEditor.exe`.

```sh
git clone --recursive <repo-url>
cmake --preset windows
cmake --build --preset release
```

Run `out/build/windows/Release/GauntletEditor.exe`. In Visual Studio, open the folder and pick the `windows` preset, or open `out/build/windows/Gauntlet.sln`. GauntletEditor is the startup project.

On Linux, install the dependencies first, then use the `linux-debug` or `linux-release` preset:

```sh
sudo apt-get install cmake build-essential libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev libasound2-dev
cmake --preset linux-release && cmake --build --preset linux-release
```

## Packaging

- **From the editor:** File > Package Game. It copies the game, its assets and the project settings to `out/package/Gauntlet/` and zips them. No compiler needed.
- **From the command line:** `cmake --workflow --preset package` builds Release and writes `out/package/Gauntlet-<version>-win64.zip`.
- **Scripted, no CMake:** `GauntletEditor.exe --package <folder> [--no-zip]` does what the editor's button does, then exits.

Either way, the package holds `Gauntlet.exe`, `assets/`, `settings/game.json` and the MSVC runtime DLLs. Source files the game doesn't load (`*.fbx`, `*.png`) are left out; the list is "Package Exclude" in `game.json`.

## Settings

| File | What | Written by |
|---|---|---|
| `game/settings/game.json` | Project: title, window size, main scene, package options | Editor only (committed) |
| `%APPDATA%/Gauntlet/system.json` | The player's window size | Game |
| `%APPDATA%/Gauntlet/player.json` | Save game | Game scripts |
| `editor/user/` | Editor layout, open scripts, its own window and play-mode saves | Editor (git-ignored) |
| `editor/defaults/` | The editor settings a fresh checkout starts with | Committed |

Edit any of them in the editor's Settings panel. The files are plain JSON with sorted keys, so diffs stay small.

## Notes

- `extern/bx` started from the version of bx that shipped with Gauntlet v0.1.1. Wren is vendored with a debugger patch. The other libraries are submodules.
- Art: [KayKit](https://www.kaylousberg.com) dungeon, adventurer and skeleton packs by Kay Lousberg (CC0).
- Sound effects: [Kenney](https://kenney.nl/assets/rpg-audio) RPG Audio (CC0).
- Linux and Raspberry Pi builds are a work in progress.
