<img src="engine/resources/icon.svg" width="72" align="left" alt="">

# Gauntlet

My C++ game engine, with an integrated editor, Wren scripting and a script debugger.

<br clear="left">

**[Website, docs and tutorials](https://belfer.github.io/Gauntlet/)** · **[Download](https://belfer.github.io/Gauntlet/download)** (Windows installer or portable zip, Linux)

The demo, **Gilded Sin** (in [`demo/`](demo)), is a top-down dungeon crawler inspired by the arcade classic [Gauntlet](https://en.wikipedia.org/wiki/Gauntlet_(1985_video_game)), which gave the engine its name.

![Gameplay](docs/media/gameplay.gif)

![The three levels and the loading screen](docs/media/levels.jpg)

## Highlights

- **Engine:** ECS, resource system, OpenGL ES 3 renderer, Bullet physics, a software audio mixer and Wren scripting.
- **Projects:** a game is a folder with a `.project` file, its assets and its settings. The editor opens any project, from its start screen or File > Open project.
- **Editor:** scene view with picking and transform gizmos, hierarchy, inspector, asset browser, console and profiler. Undo and redo cover every scene edit. Press F5 to play in the dockable Game panel, or F11 to give the game the whole window.
- **Script editor and debugger:** edit Wren scripts in the editor and save to hot-reload them. Set breakpoints, step through code, and inspect the call stack and variables (vectors show their values) while the game is paused. Built on [ImWren](https://github.com/Belfer/ImWren), my Wren editor and debugger library for Dear ImGui.

Gilded Sin shows these off:

- **Gameplay in script:** the player, enemies, items, camera, HUD and level flow are all Wren scripts.
- **Title screen:** New Run, Training, Settings and Quit over the darkened hall, with how far the save has come. Esc on the hero picker or the victory screen goes back to it. In play, Esc pauses: Resume, Restart level, Settings, Title screen or Quit.
- **Graphics settings for slower machines:** a Low / Medium / High preset, or each on its own: shadows (off, or how many lights cast them and how sharp), render resolution (50, 75 or 100%), bloom, particle amount and VSync. Kept in the save; the menu shows the frame rate as you change them.
- **Training rooms:** picking a hero for the first time asks whether to train first or go straight into the run. Training is a small room of their own (the Yard, the Gallery, the Cloister, the Glen Pit). A checklist walks through moving, attacking and the right-click ability. That opens an arena laid out for the weapon, and its stairs lead into the Great Hall. Tab skips it; Training on the title replays any of them.
- **Three heroes:** pick one on the start screen, and it stands in the level as you choose. The Barbarian chains a four-hit axe combo, blocks with a shield and swings spells back at their caster. The Archer fires heavy crossbow bolts. The Wizard casts arcane bolts, and every fourth one bursts. The Archer dodge-rolls out of trouble; the Wizard raises a force field that stops every hit and sends spells back.
- **Three levels:** the Great Hall, the Crypt and the Bone Sanctum, joined by a loading screen. Each level has chests, levers, gates and pressure seals. In the Sanctum, molten lava flows in pits lined with scorched rock that glows towards it, while embers, smoke and a warm haze rise over each pit.
- **A final boss that waits:** the minion locked behind the Sanctum gate dies like any other on your first two wins. On the third run (wins are kept in the player save) he gets back up, grows bone wings and warps the level away to the Bone Aerie, where he fights as the Unchained, a small bone drake. It circles out of reach raining bone-fire, dives at you and lands open to the blade, and calls up the dead. Deal too much damage too fast and it answers with a bigger wave. Beating it breaks the aerie floor and drops you into the Deep.
- **The Deep:** a three-level campaign below the aerie (the Breach, the Spike Galleries, the Heart of the Deep). It is lit only by a lantern the hero carries, and has spike traps that rise in waves and rogue skeletons that dart in and back off. At its heart waits the Warden, a giant skeleton with axe and shield: it walks you down behind the shield, smashes and sweeps up close, and charges from afar (lead it into a wall and it is stunned). Felling it is the true ending.
- **The first runs loop:** the first pass through the story is the levels as built, and its victory screen dares you to go again; the one before the boss run promises what is waiting. Each new pass brings more skeletons and new kinds of them, until the captive rises on the third. After that every run is one playthrough to the boss. Until then the hero picker suggests a hero that hasn't won yet.
- **The Highlander:** beating the Unchained unlocks a fourth hero with a claymore. His swings are slow between blows, hit hard and cut through every skeleton in front of him. Each one that lands turns him to polished metal for a moment, untouchable. Right mouse is a whirlwind: he spins the blade as he trudges along, cutting everything close and batting spells back.
- **Vesper the merchant:** a hooded trader in the Crypt, the Sanctum, the aerie and every Deep level. Press E to spend gold on potions, mending, Vigor (+20 max health), Whetstones (+15% damage) and a Second Wind that saves you from one killing blow. Upgrades last for the run.
- **Rendering:** every torch is shaded per pixel with a smooth falloff. The four torches nearest the camera cast soft shadows. Also a sky, fog, transparent spells, particles and animation blending.
- **Scriptable render pipeline:** the frame is put together by a Wren class, in the spirit of Unity's SRP. The game's pipeline renders into HDR, then adds bloom, an outline around the object you can use, and the tonemap.
- **Materials from shaders:** a shader declares its properties in comments. The editor shows a widget for each one, and scripts can override them per object, as the dissolve on dying skeletons and the lava in the Sanctum do.
- **GameObjects from scripts:** a Wren GameObject class marks getters as editable properties. A `.gameobject` asset uses that script and sets its own defaults, the way a material sets values for a shader. Drag one into the scene; its values stay linked to the asset until you change them on the object.
- **Audio:** Ogg clips with 3D panning, footsteps, combat sounds and music crossfades.

![Script debugger paused at a breakpoint](docs/media/debugger.jpg)

![Editor](docs/media/editor.jpg)

## Controls

| Game | |
|---|---|
| WASD | Move |
| Mouse | Aim (the hero faces the cursor) |
| Left mouse | Attack (Barbarian: click again to chain the combo; Archer and Wizard: hold to keep firing) |
| Right mouse | Barbarian: block. Archer: dodge roll the way you move. Wizard: force field for 2 s (5 s cooldown) |
| A / D, Enter | Pick a hero on the start screen (or click one) |
| E | Use (chests, levers) |
| Q | Drink a potion |
| R / Enter | Retry after death |
| `` ` `` (backquote) | Cheat console, game paused: `help`, `campaigns`, `warp vaults 2`, `god`, `killall`, `aerie` (the final boss), `runs 2` (the next Sanctum is the boss run), `warp deep 1`, `win` (finish the level), `hero highlander` (swap hero on the spot), `goto secret` (move next to a named object), `gold 300`... Esc closes |

Typing a cheat code as a word during play also works. `vaults` opens the Forgotten Vaults, a hidden three-level side quest: two vaults, then the Bone Pit, where five waves of the horde pour out of the walls. Surviving it leads back to the story level after the one the vaults were entered from (`homeward` gives up and goes to the Great Hall). In play they are found through loose stones in the east wall of the Crypt's last room: dust trickles from the cracks, and behind it a stair leads down. The other codes are in `demo/assets/Scripts/cheats.wren`.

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
#pragma property Albedo texture white
#pragma property Tint color (1, 0.45, 0.15, 1)
#pragma property Glow float 0 range(0, 4)
#pragma blend alpha          // optional; also cull, queue and depthwrite

#include "Include/Common.glsl"     // shared code, next to this file or an [assets]/... path
```

Scripts can change them per renderer, e.g. `meshRenderer.setFloat("Dissolve", t)`.

The frame is built by a Wren class that extends `RenderPipeline`. The engine finds it by name (`Render Pipeline` in the game settings) and calls it for every camera, including the editor's scene view. Gilded Sin's pipeline is [render.wren](demo/assets/Scripts/render.wren); in short:

```wren
class ForwardPipeline is RenderPipeline {
    construct new() {
        _composite = Material.new("[assets]/Shaders/Post/Composite.shader")
        _sky = Material.new("[assets]/Shaders/Sky.shader")
    }

    render(context, camera) {
        var hdr = context.temporary(1, true)
        context.drawShadows()
        context.setTarget(hdr)
        context.clearBackground()
        context.setupCamera()
        context.drawRenderers(RenderQueue.geometry, Layers.all, null)
        context.drawSky(_sky)                 // the night sky, behind the walls
        context.drawRenderers(RenderQueue.translucent, Layers.all, null)
        context.drawParticles()
        context.blit(hdr, null, _composite)   // tonemap into the camera's target
    }
}
```

If there is no pipeline, or it fails, the engine falls back to a built-in one. `drawShadows` is also available as steps (`beginShadows`, `shadowCasters`, `setShadowCaster`, `drawShadowFace`, `endShadows`), so a pipeline can run the shadow pass itself while the engine does the spatial work in C++; Gilded Sin's pipeline does.

## Performance and benchmarks

The renderer culls against the camera and each shadow face, sorts opaque draws front to back, gives each object only the lights near it, packs per-object data into one buffer per frame and skips GL calls that would change nothing. Wren uses a pooled allocator.

To measure a machine, run the game with `--bench` and a number of seconds per area:

```
GildedSin --bench 8
```

It plays through four areas with VSync off and writes `bench.txt` to the save folder (`%APPDATA%\GildedSin` on Windows, `~/.local/share/GildedSin` on Linux): frame times, draw calls and where the time went. On first launch the game picks a graphics preset from the GPU's name (Low for Chromebook and mobile GPUs, Medium for Intel, High otherwise); the Settings menu changes it.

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

A class lists its components before the class. They are on the object, holding its saved values, when the constructor runs; subclasses get their base classes' components:

```wren
#!components(Transform, MeshFilter, MeshRenderer, Collider)
#!optional(Light)              // used if the object's asset adds one
class Barrel is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _light = component(Light)   // null when there is none
    }
}
```

A `.gameobject` asset can add the components the engine runs by itself (a light, a sound, a collider) and remove those it added, but not the ones its class lists. Objects placed in a scene have their asset's components and change only their values.

A `.gameobject` asset uses a script class and sets its own defaults for it, the way a material does for a shader. `property(name)` returns the first value it finds:

1. the value set on the object in the scene;
2. the value in the `.gameobject` asset it came from (and the asset that one came from);
3. the default in the script.

In the editor:

- Select a `.gameobject` asset to change its defaults. Every object made from it that doesn't set its own value picks up the change.
- Drag a `.gameobject` into the Scene view or the hierarchy to add one to the scene.
- Drag an object from the hierarchy into the asset browser to save it as a `.gameobject`.
- Right-click in the asset browser and choose New GameObject to start one from a script class.
- On an object in the scene, a greyed-out name means the value comes from its asset or the script. The reset button clears the object's own value, and Apply to asset moves its values into the `.gameobject`.

The levels' skeletons, chests and torches come from the `.gameobject` assets in `demo/assets/GameObjects`.

Saved scenes also record each object's world-space `bounds` (its meshes) and `colliderBounds`, so tools can check placement without opening the editor. `GauntletEditor.exe <project> --resave <scene>...` loads and saves scenes to refresh them; `demo/tools/levelgen.py` runs it after generating the levels.

## Projects

A project is a folder like this:

```
GildedSin/
  GildedSin.project      open this: name, engine version and the project settings (title,
                       window size, main scene, render pipeline, package options)
  assets/              scenes, scripts, shaders, models, textures, audio
  user/                the editor's state for this project (git-ignored)
```

- `GauntletEditor.exe` with no arguments shows the start screen: recent projects, New project and Open project.
- `GauntletEditor.exe path/to/Name.project` opens a project directly.
- In the editor, File > New project, Open project and Open recent switch to another project. The editor saves the scene and restarts on the new one.
- `Gauntlet.exe path/to/Name.project` plays a project without the editor. Without a project it plays the demo.

New projects start with an empty main scene and the engine's built-in render pipeline.

## Repository

| Folder | What |
|---|---|
| `engine/` | The engine, the editor and their libraries (`engine/extern`, submodules) |
| `demo/` | Gilded Sin, the demo project, and the tools that generate its levels and music |
| `tools/` | `make_icon.py`, which draws the app icon |
| `docs/` | Screenshots for this page |
| `website/` | The website: docs, tutorials and the download page ([Docusaurus](https://docusaurus.io)) |

## Build

Requires CMake 3.25+, [Git LFS](https://git-lfs.com) (models, textures, audio and other binary files are stored with it) and, on Windows, Visual Studio 2022. One build makes both `Gauntlet.exe` (the player) and `GauntletEditor.exe`.

```sh
git lfs install
git clone --recursive <repo-url>
cmake --preset windows
cmake --build --preset release
```

The editor cooks Slang shaders with [Slang](https://github.com/shader-slang/slang/releases)'s `slangc` and SPIRV-Cross, and ships its own copies in `tools/`: configuring downloads the pinned Slang release into the build folder (or pass `-DGAUNTLET_SLANG_DIR=<unpacked Slang release>`), and SPIRV-Cross builds from its submodule.

Run `out/build/windows/Release/GauntletEditor.exe` and pick Gilded Sin on the start screen. In Visual Studio, open the folder and pick the `windows` preset, or open `out/build/windows/Gauntlet.sln`. GauntletEditor is the startup project.

On Linux, install the dependencies first, then use the `linux-debug` or `linux-release` preset:

```sh
sudo apt-get install cmake build-essential libsdl2-dev
cmake --preset linux-release && cmake --build --preset linux-release
```

## Releases

Pushing a version tag (`git tag -a v1.0.0 -m "..."`, then `git push origin v1.0.0`) builds Windows and Linux on GitHub Actions ([release.yml](.github/workflows/release.yml)) and publishes a release with the Windows installer and portable zip, the Linux archive and their checksums. The tag must match `project(Gauntlet VERSION ...)` in `CMakeLists.txt`. The website redeploys after it, so the download page lists the new version.

A release folder holds `GauntletEditor`, `Gauntlet`, `engine/` (the editor's resources, the engine's Wren modules and fonts) and `samples/GildedSin/`; `cmake --install <build> --config Release --component editor --prefix <folder>` makes one.

## Packaging

- **From the editor:** File > Package Game. It copies the player and the project's settings to `<project>/package/<Title>/`, compresses the assets into `paks/base.gpak` and zips the folder. No compiler needed.
- **From the command line:** `cmake --workflow --preset package` builds Release and writes `out/package/GildedSin-<version>-win64.zip`.
- **Scripted, no CMake:** `GauntletEditor.exe <project> --package <folder> [--no-zip]` does what the editor's button does, then exits.

Either way, the package holds the player named after the game (`GildedSin.exe`), its project file (`GildedSin.project`), its assets (`paks/base.gpak` from the editor, `assets/` from CMake) and the MSVC runtime DLLs. Source files the game doesn't load (`*.fbx`, `*.png`) are left out; the list is "Package Exclude" in the project settings.

## Settings

| File | What | Written by |
|---|---|---|
| `<project>/<Name>.project` | Project: title, window size, main scene, render pipeline, package options | Editor only (committed) |
| `%APPDATA%/<Title>/system.json` | The player's window size | Game |
| `%APPDATA%/<Title>/player.json` | Save game | Game scripts |
| `<project>/user/` | Editor layout, open scripts, its own window and play-mode saves | Editor (git-ignored) |
| `<project>/user/log.txt`, `%APPDATA%/<Title>/log.txt` | This run's log (the last run's is `log.prev.txt`); a crash adds its reason and call stack | Editor, game |
| `%APPDATA%/Gauntlet Editor/projects.json` | Recent projects, the start screen's theme | Editor |
| `engine/resources/editor.json` | The editor settings a new project starts with | Committed |

Edit any of them in the editor's Settings panel. The files are plain JSON with sorted keys, so diffs stay small.

## Notes

- The engine started from the version that shipped with the game's v0.1.1 release. Wren is the [Belfer/wren](https://github.com/Belfer/wren) fork (branch `dev`: the debugger hooks, GC fixes, `WeakRef` and signals), and the script editor and debugger come from [ImWren](https://github.com/Belfer/ImWren) (branch `main`); both are submodules like the other libraries.
- Art: [KayKit](https://www.kaylousberg.com) dungeon, adventurer and skeleton packs by Kay Lousberg (CC0).
- Sound effects: [Kenney](https://kenney.nl/assets/rpg-audio) RPG Audio (CC0).
- Particle textures: [Kenney](https://kenney.nl/assets/particle-pack) Particle Pack (CC0).
- Releases are built for Windows and Linux. The renderer is OpenGL ES 3.0 and newer (it uses 3.1 and 3.2 features when the driver has them), so the same code runs on desktops and boards like the Raspberry Pi.

## Licence

Gauntlet is source-available under the [Gauntlet Engine Licence](LICENSE): read it, learn from it, and make and sell your own games with it (games ship the player and credit the engine). Redistributing the engine or editor itself, or building another engine from it, is not allowed. Third-party libraries and the sample's CC0 and Apache 2.0 assets keep their own licences.
