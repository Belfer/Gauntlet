# Gauntlet

A 3D dungeon crawler inspired by the arcade classic [Gauntlet](https://en.wikipedia.org/wiki/Gauntlet_(1985_video_game)), built on **bx**, my own C++ engine with an integrated editor.

![Gameplay](docs/media/gameplay.gif)

![Editor](docs/media/editor.jpg)

## Highlights

- **Custom engine (bx):** ECS, resource system, OpenGL renderer, Bullet physics, PortAudio audio and Wren scripting.
- **Editor:** dockable panels, scene view with picking and transform gizmos, inspector, asset browser, console and profiler. Press F5 to enter play mode.
- **Gameplay in script:** player, enemies, items and the third-person camera are Wren scripts you can reload from the editor.
- **Lighting:** flickering torch lights (the nearest four per object), a cool ambient fill, distance fog, ACES tonemapping and a vignette.
- **Torch shadows:** the four torches nearest the camera cast soft omnidirectional shadows (six cube faces per light in one depth atlas, 3x3 PCF).

## Controls

| Editor | |
|---|---|
| Right mouse + WASD / QE | Fly camera |
| Mouse wheel (while flying) | Camera speed |
| Shift | Move faster |
| W / E / R | Move / rotate / scale gizmo |
| F5 | Play / stop |

| Game | |
|---|---|
| WASD | Move |
| Left mouse | Attack |
| Right mouse | Block |
| Shift + F1 | Release the mouse |

## Build (Windows)

Requires Visual Studio 2022 and CMake 3.22+.

```sh
git clone --recursive <repo-url>
cmake -S . -B out/editor -G "Visual Studio 17 2022" -A x64 -DBX_BUILD_EDITOR=ON
cmake --build out/editor --config Release --target Gauntlet
out/editor/Release/Gauntlet.exe
```

Leave out `-DBX_BUILD_EDITOR=ON` to build the standalone game. You can also open the folder in Visual Studio and pick a `Win64-Editor-*` or `Win64-Game-*` configuration.

## Notes

- `extern/bx` holds the version of bx that shipped with Gauntlet v0.1.1. Its third-party libraries are submodules pinned to the exact commits used in that release.
- Art: [KayKit](https://www.kaylousberg.com) dungeon, adventurer and skeleton packs by Kay Lousberg (CC0).
- Linux/Raspberry Pi builds are a work in progress (`cmake-config.sh`, `cmake-build.sh`). Audio there needs `libasound-dev`.
