---
title: Command line
sidebar_label: Command line
---

## GauntletEditor

```sh
GauntletEditor [path/to/Name.project] [--package <folder> [--no-zip]] [--resave <scene>...]
```

| Argument | |
|---|---|
| *(none)* | Opens the start screen: recent projects, New project, Open project. |
| `path/to/Name.project` | Opens that project. |
| `--package <folder>` | Packages the project into `<folder>`, as File > Package Game does, then exits. It doesn't open a window. |
| `--no-zip` | With `--package`: leave the package as a folder, without the zip. |
| `--resave <scene>...` | Loads each scene and saves it again, then exits. Scenes are given as asset paths such as `[assets]/main.scene`. Saving refreshes each object's `bounds` and `colliderBounds` in the file. |

For example, to package the Gilded Sin sample from a script:

```sh
GauntletEditor samples/GildedSin/GildedSin.project --package out --no-zip
```

See [packaging your game](../tutorials/packaging.md) and [scenes and GameObjects](../guides/scenes-and-gameobjects.md).

## Gauntlet (the player)

```sh
Gauntlet [path/to/Name.project]
```

| Argument | |
|---|---|
| `path/to/Name.project` | Plays that project. |
| *(none)* | A packaged game plays the project next to it. Otherwise it plays the Gilded Sin sample. |

A packaged game is the player renamed after the game (`GildedSin.exe`), with `GildedSin.project` and `assets/` next to it; it finds them on its own.
