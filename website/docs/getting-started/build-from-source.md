---
title: Building from source
sidebar_label: Building from source
---

Gauntlet builds with CMake. One build makes both the player (`Gauntlet`) and the editor (`GauntletEditor`).

## Get the code

The libraries the engine uses are Git submodules, so clone with `--recursive`. The sample's models, textures, sounds and other binary files are stored with [Git LFS](https://git-lfs.com), so install it first (it comes with Git for Windows) and turn it on once:

```sh
git lfs install
git clone --recursive https://github.com/Belfer/Gauntlet.git
cd Gauntlet
```

If you cloned without `--recursive`, run `git submodule update --init --recursive`. If you cloned before turning Git LFS on, the binary files are small text pointers instead: run `git lfs pull`.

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

## Build options

Pass these to the configure step, such as `cmake --preset windows -DGAUNTLET_BUILD_TESTS=OFF`:

| Option | Default | What it does |
|---|---|---|
| `GAUNTLET_BUILD_EDITOR` | `ON` | Builds the editor too. Off builds only the player. |
| `GAUNTLET_BUILD_TESTS` | `ON` | Builds the engine's tests (see below). |
| `GAUNTLET_STEAM` | `OFF` | Adds the Steam transport for [network games](../guides/networking.md#steam). Needs `STEAMWORKS_SDK_DIR` (or the `STEAMWORKS_SDK` environment variable) set to an unpacked Steamworks SDK, the folder with `public/` and `redistributable_bin/`; it isn't in the repository. `steam_api` is copied next to the executables. |
| `GAUNTLET_SLANG_DIR` | empty | A Slang to use instead of downloading one (see [shader tools](#shader-tools)). |
| `GAUNTLET_SLANG_DOWNLOAD` | `ON` | Whether configuring downloads Slang when none is given. |
| `GAUNTLET_SPIRV_CROSS` | empty | A `spirv-cross` program to use instead of building one. |
| `GAUNTLET_HARDENED_KEY` | empty | A project's key code, from `GauntletEditor <project> --harden <file.cpp>`: builds the [hardened player](../tutorials/packaging.md#the-hardened-player), `GauntletHardened`, for that project. |
| `GAUNTLET_PACKAGE_EDITOR` | `OFF` | Makes CPack package the editor (a release) instead of the Gilded Sin game. See [making a release folder](#making-a-release-folder). |

## Tests

The engine's tests cover the network layer: the transports, sessions, the input stream sent between machines and the values RPCs carry. Run them after a build with CTest:

```sh
ctest --test-dir out/build/windows -C Release
```

On Linux, `ctest --test-dir out/build/linux-release`. The editor has two self-tests of its own, run against a project: `--asset-selftest` and `--script-editor-selftest` (see [the command line](../reference/command-line.md#gauntleteditor)).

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
