---
title: Files and folders
sidebar_label: Files and folders
---

## A project

```
Name/
  Name.project    the project: its name, the engine version it was made with, and the
                  project settings (title, window size, main scene, render pipeline,
                  package options)
  assets/         everything the game uses: scenes, scripts, shaders, materials, models,
                  textures, audio, .gameobject assets
  user/           the editor's state for this project (keep it out of version control)
  package/        games packaged from the editor
```

Asset paths in files and scripts start with a wildcard instead of a folder:

| Wildcard | Means |
|---|---|
| `[assets]` | The project's `assets/` folder |
| `[project]` | The project's folder |
| `[editor]` | The editor's own resources (`engine/resources`) |
| `[save]` | Where the settings and saves of this run go (see below) |

## File types

Gauntlet's own files are JSON, with sorted keys so diffs stay small, except meshes and textures, which are binary. Each starts with a `"meta"` header holding its id; see [asset ids](../guides/assets-and-materials.md#asset-ids).

| File | What |
|---|---|
| `.project` | The project file and its settings. |
| `.scene` | A scene: its GameObjects, their components and properties, and each object's world `bounds` and `colliderBounds` (written for tools, never read back). |
| `.gameobject` | A GameObject asset: a script class, components and property values that objects made from it use. |
| `.data` | A data asset: values for a `DataAsset` class's fields. |
| `.material` | A shader and the values of its properties. |
| `.particles` | A particle effect: its emitters, each with its shape, timing, curves and material. See [particles](../guides/particles.md). |
| `.shader` | GLSL ES, with `#pragma property` lines that declare what a material can set. Shared code goes in `.glsl` files that shaders `#include`. |
| `.mesh`, `.skeleton`, `.animation`, `.texture` | Imported from a model (`.fbx`, `.glb` and other formats) or an image. Skeletons and clips are JSON text or binary, under the same extension. |
| `.inputmap` | An input map: the game's actions and the keys, buttons and sticks that trigger them. See [input and local players](../guides/input.md). |
| `.wren` | A script. |

See [assets and materials](../guides/assets-and-materials.md).

## Settings and logs

| What | Where |
|---|---|
| Project settings | `Name.project` (written by the editor) |
| Player window and device settings | `[save]/system.json` |
| Save game | `[save]/player.json` (written by scripts) |
| Debug toggles | `[save]/debug.json` |
| Editor layout, open scripts, editor window | `[save]/editor.json` (editor only) |
| This run's log; the last run's | `[save]/log.txt`, `[save]/log.prev.txt` (a crash adds its reason and call stack) |
| Recent projects, the start screen's theme | `Gauntlet Editor/projects.json` in your user data folder |
| The editor settings a new project starts with | `engine/resources/editor.json` |

`[save]` is:

- in the editor, the project's `user/` folder;
- for a game, a folder named after its title in your user data folder.

Your user data folder is `%APPDATA%` on Windows, and `$XDG_DATA_HOME` (usually `~/.local/share`) on Linux.

You can change all of these settings in the editor's Settings panel; see [projects and settings](../guides/projects-and-settings.md).
