---
title: Command line
sidebar_label: Command line
---

## GauntletEditor

```sh
GauntletEditor [path/to/Name.project] [--package <folder> [--no-zip] [--loose] [--hardened] [--patch <package>]] [--harden <file.cpp>] [--resave <scene>...] [--import <file>...] [--migrate-assets]
GauntletEditor --pak-list <file.gpak> [--verify] [<project> | --key <hex>]
GauntletEditor --pak-extract <file.gpak> <folder> [<project> | --key <hex>]
GauntletEditor <project> --cook-shader <shader> [--target gles] [--out <file>]
GauntletEditor <project> --asset-selftest | --script-editor-selftest
```

| Argument | |
|---|---|
| *(none)* | Opens the start screen: recent projects, New project, Open project. |
| `path/to/Name.project` | Opens that project. |
| `--package <folder>` | Packages the project into `<folder>`, as File > Package Game does, writes `<Title>.report.json` next to it, then exits. It doesn't open a window or need a graphics driver. |
| `--no-zip` | With `--package`: leave the package as a folder, without the zip. |
| `--loose` | With `--package`: copy the assets as files into `assets/` instead of packing them into `paks/base.gpak`. |
| `--hardened` | With `--package`: ship the hardened player (`GauntletHardened`) instead of the standard one. See [the hardened player](../tutorials/packaging.md#the-hardened-player). |
| `--patch <package>` | With `--package`: make a patch against the package in `<package>` (its folder): the new package holds that package's packs plus `paks/patch_NNN.gpak` with only the files that changed. See [patches](../tutorials/packaging.md#patches). |
| `--harden <file.cpp>` | Writes the project's key code for a hardened player, then exits. Build with `-DGAUNTLET_HARDENED_KEY=<file.cpp>`. The file holds the pack key: keep it out of version control. |
| `--pak-list <file.gpak>` | Lists what a pack holds (codec, size, compressed size, path) and its totals, then exits. `--verify` also checks every file against its hash and exits with 1 if any is damaged. |
| `--pak-extract <file.gpak> <folder>` | Writes a pack's files into a folder, then exits. The secrets aren't written. |
| `<project>` or `--key <hex>` | With `--pak-list` or `--pak-extract`: the key of an encrypted pack, from the project's stored pack key or given as 64 hex digits. `GAUNTLET_SECRET_PACK_KEY` works too. |
| `--resave <scene>...` | Loads each scene and saves it again, then exits. Scenes are given as asset paths such as `[assets]/main.scene`. Saving refreshes each object's `bounds` and `colliderBounds` in the file. |
| `--import <file>...` | Imports images (`.png`) and models (`.fbx`, `.glb`, `.obj`), as the asset browser's Import does, then exits. Files are given as asset paths such as `[assets]/Textures/smoke.png`. Importing again keeps each asset's id. |
| `--migrate-assets` | Converts a project from before asset ids, as File > Convert to asset ids... does, then exits. See [asset ids](../guides/assets-and-materials.md#asset-ids). |
| `--cook-shader <shader>` | Cooks a Slang shader, given as an `[assets]/...` path or a file name, and writes the cooked shader to `--out <file>` (or prints it), then exits. `--target` is `gles`, the default. Needs no window or graphics driver. See [Slang shaders](../guides/assets-and-materials.md#slang-shaders). |
| `--capture <file.png>` | Saves a picture of the editor after a few frames, then exits. `--scene <scene>` opens another scene for this run, `--object <name>` selects an object in it, `--inspect <asset>` selects an asset, `--select <asset>` selects it in the asset browser and `--open <asset>` opens one in the Asset Editor. |
| `--asset-selftest` | Checks the resource system (loading, ids, references, packs, secrets...) against the project, prints each check, then exits with 1 if any failed. For engine developers. |
| `--script-editor-selftest` | Checks the script editor's editing commands, then exits with 1 if any failed. For engine developers. |

For example, to package the Gilded Sin sample from a script:

```sh
GauntletEditor samples/GildedSin/GildedSin.project --package out --no-zip
```

See [packaging your game](../tutorials/packaging.md) and [scenes and GameObjects](../guides/scenes-and-gameobjects.md).

## Gauntlet (the player)

```sh
Gauntlet [path/to/Name.project] [--host] [--join <address>] [--port <port>] [--net-sim <options>] [--net-overlay] [--bench [seconds]]
```

| Argument | |
|---|---|
| `path/to/Name.project` | Plays that project. |
| *(none)* | A packaged game plays the project next to it. Otherwise it plays the Gilded Sin sample. |
| `--host` | Hosts a [network game](../guides/networking.md) as soon as the game starts. |
| `--join <address>` | Joins the game at `<address>` (such as `192.168.1.20`, or `192.168.1.20:7800`) as soon as the game starts. |
| `--port <port>` | The port to host on or join, in place of the **Network Port** setting. |
| `--net-sim <options>` | Makes the network worse, to test the game on a bad connection: `loss=<percent>`, `latency=<ms>` and `jitter=<ms>`, separated by commas, such as `--net-sim loss=5,latency=80,jitter=20`. It applies to what this machine sends. |
| `--net-overlay` | Shows the network overlay in a corner: whether this machine is hosting or joined (and as which peer), the last error and refused RPC, the `--net-sim` in effect, each peer with its address and ping, and each player with their peer and device. |
| `--bench [seconds]` | Runs the game's benchmark, if its scripts have one (`Benchmark` in the [core module](../scripting/api/core.md)), measuring each part for `seconds` (10 by default). The results go to the log and to `bench.txt` in the save folder, and the game quits. Gilded Sin's visits four levels. |

A packaged game is the player renamed after the game (`GildedSin.exe`), with `GildedSin.project` and `paks/` (or `assets/`) next to it; it finds them on its own.

Run from a project, the player doesn't cook Slang shaders: it uses the ones the editor cooked into the project's `user/shader_cache`. Open the project in the editor once (or after changing a shader) before playing it with the player; a shader that isn't cooked logs `it isn't cooked for gles (open the project in the editor, or package the game)` and draws magenta. A packaged game has its shaders cooked in.

## Environment variables

| Variable | Used by | |
|---|---|---|
| `GAUNTLET_SLANGC` | editor | The Slang compiler to cook shaders with, in place of the one in the editor's `tools` folder. |
| `GAUNTLET_SPIRV_CROSS` | editor | The SPIRV-Cross to cook shaders with. |
| `GAUNTLET_SECRET_<NAME>` | editor | A secret's value, for packaging on a build server: the secret's name in capitals, with `_` for anything that isn't a letter or digit (`EOS.ClientId` is `GAUNTLET_SECRET_EOS_CLIENTID`). `GAUNTLET_SECRET_PACK_KEY` is the pack key. See [secrets](../tutorials/packaging.md#secrets). |
| `GAUNTLET_GLES=3.0` | both | Asks for no newer OpenGL ES than this (`3.0`, `3.1` or `3.2`) and turns off the extensions, to see how the game runs on an older GPU. |
| `GAUNTLET_FIXED_FUNCTION=1` | both | Draws every shader as its fixed-function fallback, to see the game as a GPU without shaders draws it. See [shaders](../guides/assets-and-materials.md#shaders). |
| `GAUNTLET_INSTANCING=0` | both | Draws every object on its own, without instancing, to compare. |
| `GAUNTLET_WINDOW=x,y,width,height` | both | Opens the window at that place and size. The editor's extra Play windows use it. |
