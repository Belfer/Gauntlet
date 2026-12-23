---
title: Your first script
sidebar_label: First script
---

In this tutorial you write a GameObject script for the Gilded Sin sample: a gold pickup that spins, bobs and glows, and disappears with a sound when the hero walks into it. On the way you give it properties you can tune in the inspector, place it in a level, play it, and change the script while the editor is open.

You need the Gilded Sin sample open in the editor, somewhere you can write to. See [Install](../getting-started/install.md) if you're not sure, and [the tour](../getting-started/tour.md) for the panels.

## Make the script file

The editor's script editor opens existing files, so make the file first. In your file manager or text editor, create an empty file called `spinner.wren` in the sample's `assets/Scripts` folder.

Back in the editor, open `Scripts` in the asset browser. The new file appears there on its own. Double-click it to open it in the Script Editor.

## Write the class

Paste this in:

```wren
import "core" for Time
import "math" for Vec3, Vec4, Quat
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer
import "physics" for Physics, CollisionFlags
import "audio" for Audio
import "player" for Player

// A pickup that spins, bobs and glows until the hero walks into it.
#!components(Transform, MeshFilter, MeshRenderer)
class Spinner is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
    }

    // Components
    transform { _trx }
    meshRenderer { _mr }

    start() {
        _home = transform.position.copy
        _age = 0
    }

    update() {
        var dt = Time.deltaTime
        _age = _age + dt

        // Spin about the vertical axis, and bob up and down around where it was placed.
        transform.rotation = Quat.euler(0, _age * 90, 0)
        transform.position = _home + Vec3.up * ((_age * 3).sin * 0.15)

        // A warm glow that pulses.
        meshRenderer.highlight = Vec4.new(1, 0.85, 0.3, 0.15 + (_age * 4).sin * 0.05)

        // Is the hero touching it?
        var hits = Physics.sphereCastAll(_home, Vec3.up, 0.1, 0.8, CollisionFlags.default, CollisionFlags.character)
        for (hit in hits) {
            if (hit.gameObject is Player) {
                collect()
                return
            }
        }
    }

    collect() {
        Audio.playAt("[assets]/Audio/World/pickup.ogg", transform.position, 0.8, 1)
        destroy()
    }
}
```

What it does:

- `#!components` gives the object the three components a visible object needs, and the constructor keeps them in fields. Their values (which mesh, which material, where it stands) come from the scene.
- `start()` remembers where the pickup was placed. It takes a `copy`, because `transform.position` refers to the transform's own value and would move with it.
- `update()` runs every frame. `Time.deltaTime` keeps the motion the same speed at any frame rate.
- `meshRenderer.highlight` mixes a colour over the mesh; its alpha is how much.
- The sphere cast looks for character controllers within 0.8 units. Each hit knows its GameObject, and `is Player` picks out the hero from the skeletons, which are characters too. This is how Gilded Sin's skeletons spot the player.
- `destroy()` removes the pickup at the end of the frame.

Press **Ctrl + S** in the Script Editor. Saving a script while the game isn't playing reloads the scripts, and the toolbar shows "Scripts reloaded". If it shows "Script error" instead, the Script Editor marks the line with the problem; fix it and save again.

The engine registers `Spinner` on its own because it extends `GameObject`. Open View > Types to see it in the list.

## Put one in the level

Objects are placed from `.gameobject` assets.

1. In the asset browser, open the folder `GameObjects/Props`.
2. Right-click an empty part of the grid and choose **New GameObject > Spinner**. A `Spinner.gameobject` asset appears.
3. Drag it into the Scene view. A Spinner appears a few units in front of the scene camera and is selected.

It has no mesh yet, so give it one in the inspector:

1. Under **Mesh Filter**, click **+**, then drag `Models/Environment/coin_coin_0.mesh` from the asset browser onto the new Mesh row.
2. Under **Mesh Renderer**, click **+**, then drag `Models/Environment/floor_tile_large_0.material` onto the new Material row. Gilded Sin's own coins use this material; it shares the dungeon's texture.
3. Under **Transform**, set the scale to 0.013 on every axis, as Gilded Sin's coin asset does, and move the coin so it floats a little above the floor where the hero can reach it.

Save the scene with **Ctrl + S** (outside the Script Editor).

## Play it

Press **F5**, then click the Game panel so it gets the keyboard. Pick a hero, walk to the coin with **WASD**, and walk into it. It should chime and vanish.

Press **F5** again to stop. Stopping loads the scene again, so the coin is back, and anything that happened while playing is gone.

## Add properties

The spin speed, bob height and glow colour are fixed in the code. Make them properties, so you can tune each coin in the inspector. Add these getters to the class, under the component getters:

```wren
    #!property(type = "float", default = 90, min = 0, max = 720, tip = "Degrees per second")
    spinSpeed { property("spinSpeed") }

    #!property(type = "float", default = 0.15, min = 0, max = 1, tip = "How far it bobs up and down")
    bobHeight { property("bobHeight") }

    #!property(type = "color", default = "1, 0.85, 0.3, 1", tip = "The colour it glows")
    glow { property("glow") }
```

Then use them in `update()`:

```wren
        transform.rotation = Quat.euler(0, _age * spinSpeed, 0)
        transform.position = _home + Vec3.up * ((_age * 3).sin * bobHeight)

        var c = glow
        meshRenderer.highlight = Vec4.new(c.x, c.y, c.z, 0.15 + (_age * 4).sin * 0.05)
```

A `color` property comes back as a `Vec4`, so `c.x`, `c.y` and `c.z` are its red, green and blue.

Save with **Ctrl + S**. The scripts reload, and so does the scene.

## Tune them in the inspector

Select your coin in the Scene view or the hierarchy. The inspector now shows `spinSpeed`, `bobHeight` and `glow`, with a slider, a slider and a colour picker. Hover over a name to see its `tip`.

The names are greyed out: the values come from the script's defaults. Drag `spinSpeed` to 360 and its name is no longer greyed out, because this coin now has its own value. The reset button next to it clears that value again.

To change every coin at once, select `Spinner.gameobject` in the asset browser instead and change its values there. Any coin that hasn't set its own value picks up the asset's. See [GameObjects](../scripting/gameobjects.md#where-a-value-comes-from) for the full order.

Save the scene and press **F5** to see your changes.

## Change the script while you work

You don't need to restart anything to change the code. With the game stopped:

1. Make a change. For example, make the coin grow and shrink a little as it bobs. In `start()`, remember its scale:

   ```wren
       _scale = transform.scale.copy
   ```

   and in `update()`, after the rotation:

   ```wren
       transform.scale = _scale * (1 + (_age * 3).sin * 0.1)
   ```

2. Press **Ctrl + S** in the Script Editor.
3. Press **F5** to play.

**Ctrl + R** (File > Reload scripts) does the same reload from anywhere in the editor, which is handy if you edit scripts in another text editor. The Script Editor also follows a file that changes on disk, as long as you haven't edited it in the editor too.

Scripts can't reload while the game is playing. If you save during play, the console reminds you to stop and play again.

## Next

- Put a breakpoint in `update()` (click left of the line number) and play: the game stops there and you can look at `_age` and `_home`. See [Debugging scripts](../guides/debugging.md).
- Drag your coin from the hierarchy into the asset browser to save it, mesh and all, as a `.gameobject` you can place again and again.
- Spawn coins from another script with `GameObject.load("[assets]/GameObjects/Props/YourCoin.gameobject")`. See [GameObjects](../scripting/gameobjects.md#spawning-objects).
- Read the [scripting overview](../scripting/overview.md), and keep the [framework reference](../scripting/api/framework.md) to hand.
