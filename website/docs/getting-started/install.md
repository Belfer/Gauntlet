---
title: Installing Gauntlet
sidebar_label: Installing
---

Download Gauntlet from the [download page](/download). Every download has the same things in it:

| | |
|---|---|
| `GauntletEditor` | The editor. |
| `Gauntlet` | The player. It plays a project without the editor, and it's what the editor packages your games with. |
| `engine/` | The engine's own files: the editor's resources, the engine's Wren modules and the editor's fonts. |
| `samples/GildedSin/` | The Gilded Sin sample project. |

Gauntlet needs a 64-bit system and a graphics driver with **OpenGL ES 3.0** or newer. Current Windows and Linux drivers for NVIDIA, AMD and Intel all have it. Gauntlet uses ES 3.1 and 3.2 features when the driver has them and falls back when it doesn't; the log says which version it got.

## Windows

Windows 10 or 11, 64-bit. There are two downloads; pick one.

**The installer** (`Gauntlet-<version>-windows-x64-setup.exe`) adds Gauntlet to the Start menu and to Settings > Apps, where you can uninstall it.

- It installs just for you by default, in your user folder, and doesn't need administrator rights. It can also install for everyone, in Program Files.
- Installing a newer version over an older one replaces it.
- The installer isn't signed yet, so Windows may show "Windows protected your PC". Choose **More info**, then **Run anyway**.

**The portable zip** (`Gauntlet-<version>-windows-x64-portable.zip`) needs no installing. Unzip it anywhere and run `GauntletEditor.exe`. To remove it, delete the folder.

## Linux

x86-64 with X11. Unpack the archive anywhere and run the editor from that folder:

```sh
tar -xzf Gauntlet-<version>-linux-x64.tar.gz
cd Gauntlet-<version>-linux-x64
./GauntletEditor
```

The editor uses the system's SDL2 and OpenGL ES drivers. Desktop distributions usually have SDL2 already; if not, install it (`sudo apt-get install libsdl2-2.0-0` on Debian and Ubuntu).

## The first start

The editor opens on its start screen, with the Gilded Sin sample in the list of recent projects. Click it to open it, then press F5 to play. See [a tour of the editor](tour.md) for what's on screen.

The editor keeps its state for each project (window layout, open scripts, play-mode saves) in the project's `user/` folder, so a project needs to be somewhere you can write to. That's true of the sample in a portable folder or in an install just for you. If you installed for everyone, copy `samples/GildedSin` to your own folders and open the copy (start screen > Open project).

Your list of recent projects is kept in `%APPDATA%\Gauntlet Editor` on Windows and `~/.local/share/Gauntlet Editor` on Linux. Uninstalling leaves it, and your projects, in place.

## Playing without the editor

`Gauntlet` plays a project on its own:

```sh
Gauntlet path/to/Name.project
```

Without a project, it plays the Gilded Sin sample. See the [command line reference](../reference/command-line.md).
