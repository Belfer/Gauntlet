---
title: Your first project
sidebar_label: First project
---

In this tutorial you make a new project, give it a script with a few GameObject classes, put a floor, a light and a camera in its scene, and play it.

You'll borrow a shader and some models from the Gilded Sin sample, so find its folder first: `samples/GildedSin` next to the editor.

## Create the project

1. Run `GauntletEditor`. On the start screen, click **New project**.
2. Type a name, for example `My Game`. Names can use letters, digits, spaces, `-` and `_`.
3. Check the location. It starts as `Documents/Gauntlet Projects` on Windows and `~/Gauntlet Projects` on Linux. The line below shows the project file it will make.
4. Click **Create**.

The editor opens on the new project. Inside the editor, **File > New project...** does the same.

## What's in the folder

```
My Game/
  My Game.project   the project file: its name, engine version and settings
  assets/
    game.wren       the Game class: code that runs at start-up and every frame
    main.scene      the main scene, empty (made the first time the editor opens it)
  user/             the editor's state for this project
  .gitignore        leaves user/ and package/ out of git
```

Everything the game uses lives in `assets/`. The editor keeps its own things (layout, open scripts, the log, play-mode saves) in `user/`, which you don't need to commit. See [projects and settings](../guides/projects-and-settings.md).

## Bring in a shader and some models

A new project has no shaders or models yet. Copy these folders from `samples/GildedSin/assets` into your project's `assets` folder, keeping their names and places:

- `Shaders`
- `Models/Environment`

The materials in `Models/Environment` point at `[assets]/Shaders/SimpleLit.shader` and at their textures by id, so they keep working wherever you put the folders, as long as you copy the shaders and textures too. The asset browser picks the new files up on its own.

## Write the GameObject classes

Every object in a scene is an instance of a Wren class that extends `GameObject`. The class decides which components the object has; the scene stores their values. A new project has no such classes, so add some.

Make a file called `objects.wren` in `assets/` with your text editor (the editor's Script Editor opens existing files), and paste this in:

```wren
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Collider, Light, Camera

// A model that stays put: a floor tile, a wall, a barrel.
#!components(Transform, MeshFilter, MeshRenderer, Collider)
class Prop is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _coll = component(Collider)
    }
}

// A point light.
#!components(Transform, Light)
class Lamp is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _light = component(Light)
    }
}

// What the game is seen through.
#!components(Transform, Camera)
class Viewpoint is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _cam = component(Camera)
    }
}
```

Back in the editor, press **Ctrl + R** to reload the scripts. Open **View > Types** to check that `Prop`, `Lamp` and `Viewpoint` are listed under GameObject. If the status in the menu bar says **Script error**, click it and read the console.

[Your first script](first-script.md) explains these classes and how to give them behaviour.

## Make `.gameobject` assets

Objects are placed from `.gameobject` assets: a class plus the values to start with.

1. In the asset browser, open the `assets` folder and right-click an empty space.
2. Choose **New GameObject > Prop**. A file called `Prop.gameobject` appears.
3. Do the same for **Lamp** and **Viewpoint**.

## Add objects to the scene

Drag `Prop.gameobject` from the asset browser into the Scene panel. A new object called Prop appears in the hierarchy, 5 metres in front of the scene camera, and is selected.

It has no mesh yet. In the Inspector:

1. Under **Mesh Filter**, click **+** to add a mesh slot.
2. In the asset browser, open `Models/Environment` and find `floor_tile_large_floor_tile_large_0.mesh`. Drag it onto the new slot.
3. Under **Mesh Renderer > Materials**, click **+**, then drag `floor_tile_large_0.material` onto the new slot.
4. Under **Collider**, tick **Fit to mesh**, so the box collider takes the tile's size.
5. Change the **Name** at the top to `Floor`.

Now drag `Lamp.gameobject` in, and raise it above the floor. Then drag `Viewpoint.gameobject` in for the camera.

## Move things with the gizmos

Select an object by clicking it in the Scene panel or the hierarchy. Then:

- **W** moves, **E** rotates and **R** scales, or use the buttons in the top-left corner of the Scene panel.
- Drag an arrow or a ring to move along one axis. Turn on **Snap** (the magnet) to move in whole steps.
- Type exact values in the Inspector's **Transform**: Position in metres, Rotation in degrees, Scale.

Put the Viewpoint a few metres above and behind the floor and tilt it down to look at it. A camera looks along its object's forward axis. Press **F** to frame the selected object in the scene view.

Every change can be undone with **Ctrl + Z** and redone with **Ctrl + Y**.

## Save and play

Press **Ctrl + S** to save the scene. The play bar shows `main *` while there are unsaved changes.

Press **F5** to play. The game runs in the Game panel, seen through your Viewpoint. Press **F5** again to stop. Anything that changed while playing is thrown away; the scene goes back to how you saved it.

## Set the title and main scene

Open **View > Settings**. The **Project** section holds the settings that ship with your game:

| Setting | What it does |
|---|---|
| Title | The window title, the packaged executable's name and the save folder |
| Main Scene | The scene the game starts in, `[assets]/main.scene` to start with |
| Window Width, Window Height | The window size the first time the game runs |
| Render Pipeline | The Wren class that draws each frame; empty uses the built-in one |

Change **Title** to `My Game`, then click **Save** in that section. The settings are saved in `My Game.project`.

The editor has no New Scene command yet: to add a scene, copy `main.scene` in your file manager and open the copy from the scene picker in the play bar. To start the game in another scene, set **Main Scene** to its path, such as `[assets]/Scenes/level1.scene`.

## Next

- [Your first script](first-script.md) gives these objects behaviour.
- [Building a level](level.md) puts walls, colliders and torches together and saves reusable pieces.
- [Packaging your game](packaging.md) makes a folder you can share.
