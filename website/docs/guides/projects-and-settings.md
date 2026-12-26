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

Settings are kept in five places, called targets. The Settings panel has a section for each, and a sixth, **Secrets**, for the values of the project's [secrets](../tutorials/packaging.md#secrets).

| Section | Target | File | What's in it |
|---|---|---|---|
| Project | game | `<Name>.project` | Title, window size, main scene, render pipeline, network, navigation and package options. Ships with the game. |
| User | system | `system.json` | This user's window size and device settings. |
| Player save | player | `player.json` | Progress the game saves from its scripts. |
| Debug | debug | `debug.json` | Debug toggles. |
| Editor | editor | `editor.json` | Panels, the scene camera, open scripts, breakpoints. Editor only. |

`system.json`, `player.json` and `debug.json` are in the game's save folder: `%APPDATA%\<Title>\` on Windows, `~/.local/share/<Title>/` on Linux. While you play in the editor they go in the project's `user/` folder instead, next to `editor.json`, so testing never touches a player's real saves. See [files](../reference/files.md).

## The project settings

These are in the `.project` file and ship with the game, except the packaging ones (**Cook ...**, **Package ...** and **Project Id**), which packaging leaves out of the shipped copy.

### The game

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

### Network games

See [network games](networking.md).

| Setting | Type | Default | What it does |
|---|---|---|---|
| Network Transport | string | `lan` | How machines talk: `lan` (UDP on the local network or the internet) or `steam` (Steam's relays, in a build made with Steam). A game can pick another while running (`Network.transport`) |
| Network Port | int | 7777 | The UDP port a host listens on, and joiners connect to when the address has none |
| Game Version | string | empty | Machines only play together with the same game version (and the same engine version, scripts and input actions). Change it when you release a version that can't play with the last one |
| Steam App ID | int | 480 | The game's Steam app id, used when Steam didn't start the game. 480 is Valve's test app, Spacewar. Only in builds made with Steam |

### Navigation

What the characters that walk the navigation mesh can do. See [navigation](navigation.md).

| Setting | Type | Default | What it does |
|---|---|---|---|
| Nav Agent Radius | float | 0.45 | How wide they are (m). The mesh keeps this far from walls |
| Nav Agent Height | float | 1.8 | How tall they are (m). Gaps lower than this aren't walkable |
| Nav Max Climb | float | 0.4 | The tallest step they walk up (m) |
| Nav Max Slope | float | 45 | The steepest slope they walk up (degrees) |
| Nav Cell Size | float | 0.2 | How finely the level is sampled (m). Smaller is more exact and slower to build |

### Assets and packaging

See [assets and materials](assets-and-materials.md) and [packaging](../tutorials/packaging.md).

| Setting | Type | Default | What it does |
|---|---|---|---|
| Binary Imported Animations | bool | off | Writes the `.animation` and `.skeleton` files imported from models in binary, about a quarter of the size. Reimport (or migrate) to apply it to files already imported |
| Package Exclude | string | `*.fbx;*.png` | Asset files left out of packages, separated by `;`: source files the game doesn't load |
| Package Encrypt | bool | on | Encrypts the game's pack with the project's pack key. Secrets only ship in an encrypted pack |
| Package Player | string | `standard` | `hardened` packages the hardened player, with the pack key built into it (the **Hardened player** box in **File > Package Game**) |
| Cook Texture Format | string | `auto` | The GPU format packaged textures are cooked to: `auto` (BC7), `bc7`, `bc1`, `bc4`, `bc5` or `rgba8`. A texture's Inspector can override it |
| Cook Texture Mips | bool | off | Whether packaged textures get a full mip chain |
| Cook Texture Max Size | int | 0 | Packaged textures larger than this are halved until they fit; 0 keeps their size |
| Cook Meshes | bool | on | Whether packaged meshes are cooked: duplicate vertices merged, reordered for the GPU, stored compactly |
| Cook Animations | bool | on | Whether packaged animation clips are cooked: keys the animator would rebuild dropped, stored compactly |
| Secrets | string | empty | The names of the secrets the game needs, separated by `;`. Their values are set in **Settings > Secrets**, per user, and never saved in the project |
| Project Id | string | made for you | Names the project's store of secrets and pack key. Made the first time one is saved; don't change it |

After the first run, the game opens at the size the player last left it (`Width` and `Height` in the User section).

The editor opens the scene you last had open (`Current Scene` in the Editor section). The first time, it opens the Main Scene.

## The editor settings

These are in `user/editor.json`, for you alone. Most are remembered as you use the editor, but you can change them in the Settings panel too.

| Setting | Default | What it does |
|---|---|---|
| Toolbar UI Scale | 1 | The size of the editor's text and widgets (**View > UI scale**) |
| Toolbar Theme | the start screen's | Light theme (on) or dark (off) |
| Toolbar Show *panel* | | Whether each panel is open: Game, Scene, Inspector, Assets, Console, Settings, Profiler, Script, Types |
| Current Scene | | The scene open in the editor |
| Play Windows | 1 | How many copies of the game **Play** runs: the Game panel, and the rest in windows of their own (1 to 4). See [trying it in the editor](networking.md#trying-it-in-the-editor) |
| Play Online | off | With more than one Play window, the Game panel hosts (`--host`) and the other windows join it (`--join`) |
| Play Window Arguments | `--net-overlay` | Added to each extra Play window's command line, such as `--net-sim loss=5,latency=50` (see [the command line](../reference/command-line.md#gauntlet-the-player)) |
| Package Output Folder | `<project>/package` | Where **File > Package Game** writes the package |
| Package Zip | on | Whether packaging also zips the package |
| Package Pack Assets | on | Whether packaging puts the assets in `paks/base.gpak` (off: loose files in `assets/`) |
| Package Patch From | empty | The earlier package a patch is made against |
| Scene View Mode | shaded | How the Scene panel draws: shaded, wireframe, normals and so on |
| Scene View Stats | off | Whether the Scene panel shows its stats overlay |
| Scene View Navmesh | off | Whether the Scene panel draws the [navigation mesh](navigation.md#seeing-it) |
| Scene View Cam Look Speed | 0.5 | How fast the fly camera turns with the mouse |
| Scene View Cam Move Speed | 25 | How fast the fly camera moves (m/s); the mouse wheel changes it while flying |
| Scene View Cam Pos / Rot X, Y, Z | | Where the scene camera was left |
| Scene View Gizmo *name* | on | The gizmos menu's toggles: Show, Grid, Selection, Colliders, Audio Ranges (off), Icons, and each kind of icon (Cameras, Lights, Audio, Listeners, Splines, Characters, Colliders, Empties) |
| Scene View Gizmo Icon Scale | 1 | The size of the Scene panel's icons |
| Console Show Debug / Info / Warnings / Errors | on | Which kinds of message the Console shows |
| Script Font Size | 14 | The script editor's text size (**Ctrl + mouse wheel**) |
| Script Break On Error | on | Whether a script error pauses the game in the debugger |
| Script Breakpoints | | The debugger's breakpoints |
| Script Open Files | | The scripts open in the script editor |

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
