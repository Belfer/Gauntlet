---
title: Command line
sidebar_label: Command line
---

## GauntletEditor

```sh
GauntletEditor [path/to/Name.project] [--package <folder> [--no-zip] [--loose] [--hardened] [--patch <package>]] [--harden <file.cpp>] [--resave <scene>...] [--migrate-assets]
GauntletEditor --pak-list <file.gpak> [--verify] [<project> | --key <hex>]
GauntletEditor --pak-extract <file.gpak> <folder> [<project> | --key <hex>]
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
| `--migrate-assets` | Converts a project from before asset ids, as File > Convert to asset ids... does, then exits. See [asset ids](../guides/assets-and-materials.md#asset-ids). |
| `--capture <file.png>` | Saves a picture of the editor after a few frames, then exits. `--scene <scene>` opens another scene for this run, `--object <name>` selects an object in it, `--inspect <asset>` selects an asset and `--open <asset>` opens one in the Asset Editor. |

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

A packaged game is the player renamed after the game (`GildedSin.exe`), with `GildedSin.project` and `paks/` (or `assets/`) next to it; it finds them on its own.
