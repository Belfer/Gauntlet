---
title: Projects and settings
sidebar_label: Projects and settings
---

## A project is a folder

```
My Game/
  My Game.project   open this: the project's name, engine version and settings
  assets/           everything the game loads: scenes, scripts, shaders, models, textures, audio
  user/             the editor's state for this project (leave it out of git)
  package/          packaged builds, when you package to the default folder
  .gitignore        made with the project: ignores user/ and package/
```

- The project's name is the `.project` file's name.
- Everything under `assets/` is part of the game, and paths to it start with `[assets]`, such as `[assets]/Scenes/crypt.scene`. See [assets and materials](assets-and-materials.md).
- Every `.wren` file anywhere under `assets/` is compiled when the scripts load. The `Game` class in `game.wren` is optional; without one, only the GameObjects run.
- `user/` holds the editor layout, the open scripts, the scene camera, the log and the game's saves while you play in the editor. It's per person, so don't commit it.

Make a project from the start screen or **File > New project...**; see [your first project](../tutorials/first-project.md). Open one with **Open project...**, from the recent list, or on the [command line](../reference/command-line.md).

## The `.project` file

The project file is JSON. Its name and engine version come first, then the project settings, grouped by type, with keys in alphabetical order:

```json
{
    "Name": "Gilded Sin",
    "Engine": "1.0.0",
    "int": {
        "Window Height": 720,
        "Window Width": 1280
    },
    "string": {
        "Main Scene": "[assets]/main.scene",
        "Package Exclude": "*.fbx;*.png",
        "Render Pipeline": "ForwardPipeline",
        "Title": "Gilded Sin"
    }
}
```

The groups are `bool`, `int`, `uint`, `float`, `double` and `string`. A group with no settings is left out. Because the keys are sorted and the file is only rewritten when something changed, diffs stay small.

`Engine` records the version of the editor that made the project.

The `.project` file ships with the game. Only the editor writes it; a game reads it and never changes it.

## Where settings live

Settings are kept in five places, called targets. The Settings panel has a section for each.

| Section | Target | File | What's in it |
|---|---|---|---|
| Project | game | `<Name>.project` | Title, window size, main scene, render pipeline, package options. Ships with the game. |
| User | system | `system.json` | This user's window size and device settings. |
| Player save | player | `player.json` | Progress the game saves from its scripts. |
| Debug | debug | `debug.json` | Debug toggles. |
| Editor | editor | `editor.json` | Panels, the scene camera, open scripts, breakpoints. Editor only. |

`system.json`, `player.json` and `debug.json` are in the game's save folder: `%APPDATA%\<Title>\` on Windows, `~/.local/share/<Title>/` on Linux. While you play in the editor they go in the project's `user/` folder instead, next to `editor.json`, so testing never touches a player's real saves. See [files](../reference/files.md).

## The project settings

| Setting | Type | Default | What it does |
|---|---|---|---|
| Title | string | the project name | The window title; without its spaces, the packaged executable's name and the save folder ("Gilded Sin" saves to `GildedSin`) |
| Window Width | int | 1280 | The window's width the first time the game runs |
| Window Height | int | 720 | The window's height the first time the game runs |
| Main Scene | string | `[assets]/main.scene` | The scene the game starts in |
| Render Pipeline | string | empty | The Wren `RenderPipeline` class that draws each frame; empty uses the built-in forward renderer |
| Background Color | uint (colour) | dark grey | What every view is cleared to before the scene is drawn (`RenderContext.clearBackground()`); a sky the pipeline draws covers it |
| UI Font | string | empty | The TrueType font of `UI.text`, e.g. `[assets]/Fonts/MyFont.ttf`; empty uses the engine's own (Droid Sans Bold) |
| Input Map | string | empty | The input map asset (`.inputmap`): the game's actions and what triggers them (see [input and local players](input.md)) |
| Max Players | int | 4 | How many local players can join, one per input device (1 to 8) |
| Package Exclude | string | `*.fbx;*.png` | Asset files left out of packages (see [packaging](../tutorials/packaging.md)) |

After the first run, the game opens at the size the player last left it (`Width` and `Height` in the User section).

The editor opens the scene you last had open (`Current Scene` in the Editor section). The first time, it opens the Main Scene.

## The Settings panel

Open it with **View > Settings**.

- The filter box at the top shows only the settings whose names match.
- Each section says what its file is for and shows the file's path. The folder button opens that folder.
- Each setting has a widget for its type: a checkbox, a number you drag, or a text box. Hover a name to see what the setting does and its default.
- A setting that isn't at its default has a reset button on the right.
- A section with changes shows an asterisk. Click its **Save** button to write the file now. The editor also saves every section when it closes, and saves the Project section before packaging.

Edits in the Settings panel go into the editor's undo history: **Ctrl + Z** undoes them like scene edits. They don't mark the scene as changed.

### Unused settings

A setting is declared by the code that owns it: the engine, the editor or one of your scripts. A setting in a file that nothing declares is listed at the end of its section, greyed out, under **Unused**. That happens when a setting was renamed or the script that used it was removed.

- The bin button on a row removes that setting from the file.
- The bin button on the **Unused** row removes all of them (or all that the filter shows).

Removing is undoable too. Player save settings are never listed as unused, because their names are up to your scripts.

## Declaring your own settings

Scripts read and write settings with the `Data` class, and declare the ones they own in `Game.config()`:

```wren
Data.declareFloat("Music Volume", 0.8, DataTarget.system, "Music volume, 0 to 1")
```

A declared setting gets its default written when it's missing, shows its description in the Settings panel and isn't listed as unused. See the [scripting overview](../scripting/overview.md) and the [core API](../scripting/api/core.md).
