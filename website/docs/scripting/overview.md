---
title: Scripting overview
sidebar_label: Overview
---

Gameplay in Gauntlet is written in [Wren](https://wren.io), a small class-based scripting language. The engine runs your scripts in one Wren VM, calls them every frame, and gives them its API through eight engine modules. The Gilded Sin sample is written this way: its player, enemies, items, camera, HUD, level flow and render pipeline are all Wren.

This page covers how scripts are found and run. For GameObject classes and their editable properties, see [GameObjects](gameobjects.md). For every class and method, see the API reference, starting with [framework](api/framework.md).

## Where scripts live

A script is any `.wren` file in the project's `assets/` folder, in any subfolder. Gilded Sin keeps `game.wren` at the top of `assets/` and the rest in `assets/Scripts/`.

When the scripts load, the engine compiles every `.wren` file under `assets/`. Each file is a Wren module named after the file, without its folder or extension: `assets/Scripts/gamestate.wren` is the module `gamestate`. So:

- import a project script by its file name: `import "gamestate" for GameState`;
- give every script a different file name, even in different folders.

A new `.wren` file is compiled the next time the scripts reload (see [Hot reload](#hot-reload)).

## Engine modules

The engine's API comes in eight modules. Import the classes you use from each:

```wren
import "core" for Time, Data, DataTarget
import "device" for Input, Key, MouseButton
import "math" for Math, Vec3, Vec4, Quat
import "framework" for GameObject, Transform, MeshRenderer
```

| Module | What's in it | Reference |
|---|---|---|
| `core` | `Time`, `Data` and `DataTarget` (settings and save games), `File`, `Timer` | [core](api/core.md) |
| `device` | `Input`, `Key`, `MouseButton`, `GamepadButton`, `GamepadAxis`, `Screen` | [device](api/device.md) |
| `math` | `Math`, `Vec2`, `Vec3`, `Vec4`, `Vec4i`, `Quat`, `Mat4` | [math](api/math.md) |
| `graphics` | `UI`, `Particles`, `Graphics`, `Material`, and the render pipeline classes | [graphics](api/graphics.md) |
| `physics` | `Physics` (ray and sphere casts), `CastHitResult`, `CollisionFlags` | [physics](api/physics.md) |
| `audio` | `Audio` | [audio](api/audio.md) |
| `ecs` | `Entity` | [ecs](api/ecs.md) |
| `framework` | `GameObject`, `Scene`, and the components (`Transform`, `MeshRenderer`, `Animator`, ...) | [framework](api/framework.md) |

Wren's optional `random` and `meta` modules are there too, so `import "random" for Random` works.

The engine modules live in the engine's `wren/` folder. You can open them in the script editor to read them, but they open read-only. In a packaged game they are built into the player.

`System.print(...)` writes to the editor's Console and to the log.

## The Game class

A project can have a `Game` class: a class named `Game` in a file named `game.wren`. It is optional. Without one, only GameObjects run, and the log says so with a warning.

The engine calls four static methods on it. If you write a `Game` class, give it all four, even if some are empty:

```wren
class Game {
    // When the scripts load, before the window opens. Declare settings here.
    static config() {
    }

    // When the scripts load, after the engine has started.
    static init() {
    }

    // Every frame, after the GameObjects have updated.
    static update() {
    }

    // Every frame, after the scene has been drawn.
    static render() {
    }
}
```

Gilded Sin's `game.wren` is a good example. Its `init()` sets up its own static classes (game state, sound effects, effects, the level director), and its `update()` hands over to the director:

```wren
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "director" for Director

class Game {
    static config() {
    }

    static init() {
        GameState.init()
        Sfx.init()
        Fx.init()
        Director.init()
    }

    static update() {
        Director.update()
    }

    static render() {
    }
}
```

In the editor, `config()` and `init()` run whenever the scripts load: when the project opens, when you reload, and when you stop playing. `update()` and `render()` run only while the game is playing. In the player (`Gauntlet.exe` or a packaged game), `config()` and `init()` run once at start-up.

## A frame, in order

Each frame the engine:

1. updates its systems (physics and the others);
2. calls `start()` on GameObjects that haven't started yet, then `update()` on every GameObject;
3. calls `Game.update()`;
4. switches scene, if a script asked for one with `Scene.load(path)`;
5. draws the frame (through the render pipeline), then calls `Game.render()`.

Game UI drawn with `UI.rect` and `UI.text` goes on top of the scene. Gilded Sin draws its HUD from `Game.update()`.

## GameObjects and their lifecycle

Most gameplay code lives in GameObject classes. A class that extends `GameObject` is registered by the engine on its own; you don't call anything to register it.

```wren
import "core" for Time
import "math" for Quat
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer

#!components(Transform, MeshFilter, MeshRenderer)
class Spinner is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _angle = 0
    }

    transform { _trx }

    start() {}

    update() {
        _angle = _angle + 90 * Time.deltaTime
        transform.rotation = Quat.euler(0, _angle, 0)
    }
}
```

The lifecycle:

- **`construct new(data)`** runs when the object is created: when a scene loads, when it's placed in the editor, or when a script spawns it. Call `super(data)` first. The components the class declares with `#!components` are already there, holding the values saved in the scene or `.gameobject` asset. The constructor also runs in the editor while the game isn't playing, so keep gameplay out of it.
- **`start()`** runs once, before the object's first `update()`. An object spawned during a frame starts in that frame.
- **`update()`** runs every frame while the game plays. Use `Time.deltaTime` for anything that moves.
- **`destroy()`** removes the object. It goes at the end of the frame's GameObject updates.

A base class that shouldn't be listed in the editor on its own can say so with `static isAbstract { true }`. Gilded Sin's `Character` and `Interactable` do this.

See [GameObjects](gameobjects.md) for properties, `.gameobject` assets, spawning and components.

## Hot reload

Reloading throws away the Wren VM, compiles every script again, runs `Game.config()` and `Game.init()`, and loads the scene again. The toolbar shows "Scripts reloaded" when it worked.

Scripts reload when you:

- press **Ctrl + R**, or choose File > Reload scripts;
- save a `.wren` file in the script editor with **Ctrl + S**;
- stop playing.

None of these work while the game is playing. If you save a script while playing, the console says so: stop and play again to run the change.

Reloading loads the scene from its file, so save the scene (Ctrl + S anywhere but the script editor, or File > Save scene) before you reload if you've changed it.

Because the VM is rebuilt, static fields (`__name`) start again from nothing after a reload. They do survive `Scene.load`, which is how Gilded Sin carries the hero and gold from one level to the next.

When a script fails to compile, or fails at run time, the toolbar shows "Script error" and the script editor marks the line. An error while playing also pauses the game. Click "Script error" to open the console and carry on. With "Break on errors" turned on, the debugger stops at the error first; see [Debugging scripts](../guides/debugging.md).

## Settings declared by scripts

Settings are values the engine and your scripts keep in JSON files. Each has a name, a type and a target, which says which file it lives in:

| `DataTarget` | File | What for |
|---|---|---|
| `DataTarget.game` | `<project>/<Name>.project` | Project settings. Shipped with the game; a packaged game only reads it. |
| `DataTarget.system` | `[save]/system.json` | This user's window and device settings. |
| `DataTarget.player` | `[save]/player.json` | The save game. |
| `DataTarget.debug` | `[save]/debug.json` | Debug toggles. |

`[save]` is `%APPDATA%/<Title>` for a game, and the project's `user/` folder in the editor.

Declare the settings your scripts own in `Game.config()`. Declaring stores the default when the file doesn't have the setting yet, and the editor's Settings panel then shows the description and doesn't list the setting as unused:

```wren
import "core" for Data, DataTarget

class Game {
    static config() {
        Data.declareFloat("Music Volume", 0.8, DataTarget.system, "Music volume, 0 to 1")
        Data.declareBool("Show Damage Numbers", true, DataTarget.system, "Floating numbers when you hit")
    }
    // ...
}
```

There's one declare method per type: `declareBool`, `declareInt`, `declareUInt`, `declareFloat`, `declareDouble` and `declareString`, each taking `(name, value, target, description)`.

Read a setting with the matching `get` method. The second argument is the value to use (and store) if the setting isn't there yet:

```wren
var volume = Data.getFloat("Music Volume", 0.8, DataTarget.system)
```

`get` and `set` without a target use `DataTarget.game`.

## Saving player data

Save game data goes in `DataTarget.player`. Read with `get`, write with `set`:

```wren
import "core" for Data, DataTarget

class Progress {
    static bestGold { Data.getInt("Best Gold", 0, DataTarget.player) }

    static record(gold) {
        if (gold > bestGold) Data.setInt("Best Gold", gold, DataTarget.player)
    }
}
```

The engine writes `player.json` (and `system.json` and `debug.json`) when the game closes. In the editor these files go in the project's `user/` folder, so your play-testing doesn't touch a player's real save. You can see and edit them in the Settings panel, under Player save.

For anything that doesn't fit in named values, `File.writeTextFile` and `File.readTextFile` read and write whole text files; paths can start with `[save]` or `[assets]`.

## Next

- [GameObjects](gameobjects.md): properties, `.gameobject` assets, spawning and components.
- [Your first script](../tutorials/first-script.md): a hands-on tutorial.
- [Debugging scripts](../guides/debugging.md): the script editor and debugger.
