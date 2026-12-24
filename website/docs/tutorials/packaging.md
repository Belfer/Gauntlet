---
title: Packaging your game
sidebar_label: Packaging
---

Packaging puts the player, your project file and your assets into one folder that runs on its own. The assets are compressed into a pack file. You don't need a compiler: the editor ships with the player it packages.

## From the editor

1. Save your scenes. The package takes the scenes and scripts as they are on disk.
2. Choose **File > Package game...**. The Package Game panel opens.
3. Check the fields:

   | Field | What it is |
   |---|---|
   | Output folder | Where the package goes. It starts as the project's `package/` folder. |
   | Leave out | Asset files to leave out, separated by `;`. It starts as `*.fbx;*.png`. |
   | Pack assets | Compresses the assets into `paks/base.gpak` (on by default). Off copies them as loose files into `assets/`, which is handy for checking what a package holds. |
   | Also make a .zip | Zips the package as well. |

   The panel shows the folder it will make, and the zip.
4. Click **Package**. A progress bar shows each file as it's cooked and compressed.

When it's done the panel says how many assets it packed, how much smaller they got, how many came from the cook cache, and how many files it left out. **Show in folder** opens the output folder. **Run it** starts the packaged game (Windows only).

Packaging is off while the game is playing. Stop it first.

The output folder, Pack assets and the zip choice are your own editor settings. **Leave out** is the project setting **Package Exclude**, saved in the `.project` file, so everyone packaging the project, and the CMake packaging below, uses the same list.

:::caution
A Debug build of the editor packages a Debug player, and the panel warns you. Use a release download, or a Release build, for packages you share.
:::

## What's in a package

The package is named after the project's **Title** setting, without its spaces:

```
package/
  MyGame/
    MyGame.exe         the player, renamed after the title
    MyGame.project     the project file, with its settings
    paks/base.gpak     everything in assets/ except the Leave out patterns, compressed
    *.dll              SDL and the Microsoft C++ runtime (Windows)
  MyGame.zip
```

On Linux the player has no extension, there are no DLLs, and the archive is `MyGame.tar.gz`.

Characters that can't be in a file name (`< > : " / \ | ? *`) are replaced with `_` in the executable's name.

With **Pack assets** off there is an `assets/` folder in place of `paks/`.

### The pack

`base.gpak` holds each asset as its own compressed blob (zstd), so the game reads only the files it loads and never unpacks the whole thing. Files that are already compressed, such as `.ogg` sounds, are stored as they are. Gilded Sin's 204 MB of assets pack into 23 MB.

Compressing takes the most time, so the compressed blobs are kept in the project's `user/cook_cache/` folder, keyed by each file's contents. Packaging again only compresses the files that changed: Gilded Sin packages in about 15 seconds the first time and a few seconds after. The folder can be deleted at any time.

To see what a pack holds, and check that every file in it is intact:

```sh
GauntletEditor --pak-list path/to/MyGame/paks/base.gpak --verify
```

### Leaving files out

Each pattern in **Leave out** is matched against file names (not folders), ignoring case. `*` matches any run of characters and `?` matches one. Separate patterns with `;` (`,` works too).

The default, `*.fbx;*.png`, leaves out the source files the game never loads: models are loaded from the `.mesh`, `.material`, `.skeleton` and `.animation` files the importer makes, and images from `.texture` files. Add your own, such as `*.blend;*.psd;*.txt`. If you import `.glb` or `.obj` models, add those too.

### Packaging again

Packaging replaces the previous package in the same place. For safety, it only deletes a folder that looks like one of its own packages (it holds the `.project` file, or is empty). If the folder exists and isn't a package, packaging stops and asks you to pick another folder.

On Windows, the zip is made with `tar.exe`, which comes with Windows 10 and later. If zipping fails, the package folder is still there.

## Running a packaged game

Double-click the executable. The player looks next to itself: when it finds a `paks/` or `assets/` folder and exactly one `.project` file, it plays that, starting in the project's **Main Scene**. It reads every `.gpak` in `paks/`; with both folders, files in a pack come first.

The packaged game keeps its own files per user, never in its folder:

| | Windows | Linux |
|---|---|---|
| Window size, save game, log | `%APPDATA%\MyGame\` | `~/.local/share/MyGame/` |

The folder is named after the Title. The game never writes its `.project` file. See [files](../reference/files.md).

To share the game, send the zip. The player needs a graphics driver with OpenGL ES 3.0 or newer, like the editor.

## From the command line

The editor can package from the command line, for scripts and build machines:

```sh
GauntletEditor "path/to/My Game.project" --package path/to/output
GauntletEditor "path/to/My Game.project" --package path/to/output --no-zip
GauntletEditor "path/to/My Game.project" --package path/to/output --loose
```

It does what the **Package** button does using the project's **Package Exclude**, and exits. `--loose` copies the assets as files instead of packing them. The exit code is 0 when it worked and 1 when it didn't, with the reason printed. It opens no window and needs no graphics driver, so it runs on build servers. See the [command line reference](../reference/command-line.md).

## With CMake

If you build Gauntlet from source, CMake can build and package in one go:

```sh
cmake --workflow --preset package          # Windows
cmake --workflow --preset package-linux    # Linux
```

This configures and builds Release, then zips the game, with its assets as loose files, into `out/package/<Title>-<version>-<platform>.zip` (`win64` or `linux`). It packages the project named in the top-level `CMakeLists.txt`, which is the Gilded Sin sample. It reads the Title and Package Exclude from that project's `.project` file, so the result matches the editor's.

To install the game into a folder instead of zipping it:

```sh
cmake --install out/build/windows --config Release --component game --prefix path/to/folder
```

See [building from source](../getting-started/build-from-source.md).
