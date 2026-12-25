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

The editor cooks [Slang shaders](../guides/assets-and-materials.md#slang-shaders) when it loads them and when it packages a game, with two programs: Slang's compiler `slangc` (from [Slang's releases](https://github.com/shader-slang/slang/releases)) and `spirv-cross` (in the [Vulkan SDK](https://vulkan.lunarg.com/sdk/home), or `spirv-cross` from your package manager). The build doesn't need them, but the editor does: without them, every Slang shader draws flat magenta and packaging stops. Gilded Sin's shaders are all Slang.

Tell the build where Slang is, and the editor looks there first:

```sh
cmake --preset windows -DGAUNTLET_SLANG_DIR=C:/SDKs/Slang
```

`GAUNTLET_SLANG_DIR` is the folder with `bin/slangc` in it. The editor also finds `slangc` through the `SLANG_DIR` environment variable (the same folder), `GAUNTLET_SLANGC` (the program itself) or `PATH`, and `spirv-cross` through `GAUNTLET_SPIRV_CROSS`, the Vulkan SDK's `VULKAN_SDK` or `PATH`.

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
