# Gauntlet

A top-down dungeon crawler inspired by the arcade classic [Gauntlet](https://en.wikipedia.org/wiki/Gauntlet_(1985_video_game)), built on **bx**, my own C++ engine with an integrated editor and script debugger.

![Gameplay](docs/media/gameplay.gif)

![The three levels and the loading screen](docs/media/levels.jpg)

## Highlights

- **Custom engine (bx):** ECS, resource system, OpenGL 4.6 renderer, Bullet physics, a software audio mixer and Wren scripting.
- **Editor:** scene view with picking and transform gizmos, hierarchy, inspector, asset browser, console and profiler. Press F5 to play inside the editor.
- **Script editor and debugger:** edit Wren scripts in the editor and save to hot-reload them. Set breakpoints, step through code, and inspect the call stack and variables while the game is paused.
- **Gameplay in script:** the player, enemies, items, camera, HUD and level flow are all Wren scripts.
- **Combat:** a four-hit combo with a heavy finisher, blocking, potions, and swings that knock mage spells back at their caster.
- **Three levels:** the Great Hall, the Crypt and the Bone Sanctum, joined by a loading screen. Each level has chests, levers, gates and pressure seals.
- **Rendering:** every torch is shaded per pixel with a smooth falloff. The four torches nearest the camera cast soft shadows. Also a sky, fog, ACES tonemapping, transparent spells, particles and animation blending.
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
| F5 | Play / stop |
| Shift + F1 | Release the mouse while playing |

| Script editor | |
|---|---|
| Ctrl + S | Save (reloads scripts when not playing) |
| F9 or click the gutter | Toggle breakpoint |
| F5 | Continue (while paused) |
| F10 / F11 / Shift + F11 | Step over / into / out |

Open a script by double-clicking a `.wren` file in the asset browser.

## Build (Windows)

Requires Visual Studio 2022 and CMake 3.22+.

```sh
git clone --recursive <repo-url>
cmake -S . -B out/editor -G "Visual Studio 17 2022" -A x64 -DBX_BUILD_EDITOR=ON
cmake --build out/editor --config Release --target Gauntlet
out/editor/Release/Gauntlet.exe
```

Run from the `game` folder. Leave out `-DBX_BUILD_EDITOR=ON` to build the standalone game. You can also open the folder in Visual Studio and pick a `Win64-Editor-*` or `Win64-Game-*` configuration.

## Notes

- `extern/bx` started from the version of bx that shipped with Gauntlet v0.1.1. Wren is vendored with a debugger patch. The other libraries are submodules.
- Art: [KayKit](https://www.kaylousberg.com) dungeon, adventurer and skeleton packs by Kay Lousberg (CC0).
- Sound effects: [Kenney](https://kenney.nl/assets/rpg-audio) RPG Audio (CC0).
- Linux/Raspberry Pi builds are a work in progress (`cmake-config.sh`, `cmake-build.sh`). Audio there needs `libasound-dev`.
