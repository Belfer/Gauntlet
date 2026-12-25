---
title: Building from source
sidebar_label: Building from source
---

Gauntlet builds with CMake. One build makes both the player (`Gauntlet`) and the editor (`GauntletEditor`).

## Get the code

The libraries the engine uses are Git submodules, so clone with `--recursive`:

```sh
git clone --recursive https://github.com/Belfer/Gauntlet.git
cd Gauntlet
```

If you cloned without it, run `git submodule update --init --recursive`.

## Windows

You need CMake 3.25 or newer and Visual Studio 2022 with the C++ workload.

```sh
cmake --preset windows
cmake --build --preset release
```

Then run `out/build/windows/Release/GauntletEditor.exe` and pick Gilded Sin on the start screen.

In Visual Studio, open the folder and pick the `windows` preset, or open `out/build/windows/Gauntlet.sln`. GauntletEditor is the startup project.

## Linux

Install a compiler, CMake and SDL2 (the window, input and audio library; on Windows it comes with the repository), then use the `linux-release` (or `linux-debug`) preset. On Debian and Ubuntu:

```sh
sudo apt-get install cmake build-essential libsdl2-dev
cmake --preset linux-release
cmake --build --preset linux-release
```

## Shader tools

The editor cooks [Slang shaders](../guides/assets-and-materials.md#slang-shaders) when it loads them and when it packages a game, with two programs it carries in its own `tools` folder: Slang's compiler `slangc` and `spirv-cross`. The build provides both, so there is nothing to install:

- **Slang:** configuring downloads Slang's release for your platform (2026.24.2, from [Slang's releases](https://github.com/shader-slang/slang/releases)) into the build folder, once, and checks it against its SHA-256. To use a Slang you already have, pass its folder (the one with `bin/slangc`) as `GAUNTLET_SLANG_DIR` or set `SLANG_DIR`; `-DGAUNTLET_SLANG_DOWNLOAD=OFF` turns the download off.
- **SPIRV-Cross:** built from the `engine/extern/SPIRV-Cross` submodule. `GAUNTLET_SPIRV_CROSS` can name another `spirv-cross` program instead.

The build copies both next to the editor and installs them with it, so a release folder needs nothing on the machine either. Without them (offline with no Slang given, say) the build says so, the editor looks for the programs on the machine (`GAUNTLET_SLANGC`, `SLANG_DIR`, `GAUNTLET_SPIRV_CROSS`, `VULKAN_SDK`, `PATH`), and if they aren't there every Slang shader draws flat magenta and packaging stops. The log's `Shader cook:` line says which copies the editor uses.

## Running from the build

A build run from its build folder reads the engine's files (`engine/resources`, `engine/wren`, the fonts) straight from the source tree, so you can edit the engine's Wren modules and see the change on the next start. The start screen lists the `demo/` folder's Gilded Sin project.

## Making a release folder

The install rules lay out a folder like the downloads: the editor and the player, `engine/` and `samples/GildedSin/`. Such a folder runs from anywhere:

```sh
cmake --install out/build/windows --config Release --component editor --prefix path/to/Gauntlet
```

With the `GAUNTLET_PACKAGE_EDITOR` option on, CPack makes the Windows installer from the same files (it needs [Inno Setup 6](https://jrsoftware.org/isinfo.php)):

```sh
cmake --preset windows -DGAUNTLET_PACKAGE_EDITOR=ON
cmake --build --preset release
cpack --config out/build/windows/CPackConfig.cmake -C Release
```

## Releases

Pushing a version tag (`v1.0.0`) builds Windows and Linux on GitHub Actions and publishes a release with the installer, the portable zip, the Linux archive and their checksums. The tag has to match `project(Gauntlet VERSION ...)` in `CMakeLists.txt`.
