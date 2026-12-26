---
title: Scenes and GameObjects
sidebar_label: Scenes and GameObjects
---

## Scenes

A scene is a `.scene` file under `assets/`: a list of GameObjects with their components and values. One scene is loaded at a time.

- **The main scene** is where the game starts: the project setting **Main Scene**, `[assets]/main.scene` in a new project. See [projects and settings](projects-and-settings.md).
- **In the editor**, open a scene from the scene picker in the play bar, **File > Open scene**, by double-clicking it in the asset browser, or with the open button in the Inspector when it's selected. Opening another scene saves the current one first if it has changes, and clears the undo history.
- **From a script**, `Scene.load(path)` swaps scenes at the end of the frame, so it's safe to call from an object's `update()`. The Gilded Sin sample's doors and loading screen work this way. See the [framework API](../scripting/api/framework.md).

Save the open scene with **Ctrl + S** or **File > Save scene**. The play bar shows an asterisk after the scene's name while it has unsaved changes.

To make a scene, right-click in the asset browser and choose **New Asset > Scene**. It makes an empty `NewScene.scene` in the open folder; rename it, then double-click it to open it.

## GameObjects

Every object in a scene is a GameObject: an entity with components, driven by an instance of a Wren class that extends `GameObject`.

The class is to the object what a shader is to a material. It decides:

- which components the object has, with `#!components(...)` above the class;
- which values can be edited in the Inspector, by marking getters with `#!property(...)`;
- what the object does, in `start()` and `update()`.

```wren
#!components(Transform, MeshFilter, MeshRenderer, Collider)
class Chest is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _coll = component(Collider)
    }

    #!property(type = "int", default = 3, min = 0, max = 10, tip = "Coins inside")
    coins { property("coins") }
}
```

The scene stores each object's class name, its component values and the property values set on it. When the scene loads, the engine gives each object its components with their saved values, then runs the constructor. `#!optional(Light)` names a component the class uses when the object has one; `component(Light)` is then `null` when it hasn't. An object can have components its class doesn't name: see [components](components.md).

Writing classes is covered in [GameObjects in script](../scripting/gameobjects.md) and [your first script](../tutorials/first-script.md).

### Properties

Property types are `float`, `int`, `bool`, `string`, `color`, `vec3` and `asset`. In the Inspector, a property with `min` and `max` is a slider; the others are a number to drag, a checkbox, a text box, a colour picker or three numbers. An `asset` property is a slot you drop a file onto; `ext` says which file type it takes (`gameobject` when it isn't given).

## `.gameobject` assets

A `.gameobject` asset is a class plus its own values for that class's properties and a starting set of component values, the way a material sets values for a shader.

### Making one

- **From an object in the scene:** drag it from the hierarchy into the asset browser's file area. It's saved in the open folder as `<Name>.gameobject`, replacing a file of that name if there is one. The object then comes from the new asset.
- **From a class:** right-click an empty space in the asset browser and choose **New GameObject**, then a class. That makes `<Class>.gameobject` with the class's defaults (a number is added if the name is taken).

### Placing one

Drag a `.gameobject` asset into the Scene panel or the hierarchy. The new object is an instance of the asset (see below) and is placed 5 metres in front of the scene camera. If its class isn't loaded (a script error, or the class was renamed) the console says so and nothing is placed.

### Where a property's value comes from

`property(name)` returns the first value it finds:

1. the value set on the object in the scene;
2. the value in the `.gameobject` asset it came from;
3. the value in the asset that asset was made from, and so on up the chain;
4. the default in the script.

So an asset saved from an object that came from another asset inherits from it: it only needs the values that differ.

In the Inspector:

- A greyed-out property name means the value comes from further down that list. Set it to give the object its own value.
- The reset button next to an object's own value clears it, so it follows the asset (or the script) again.
- **Apply to asset** moves every value the object sets into its `.gameobject`, then clears them on the object. Every object that uses that asset and doesn't set its own value picks them up.

Select a `.gameobject` asset in the asset browser to edit it in the Inspector: its name, property values and every component, with the same editors as an object in the scene. Changes are saved once an edit settles.

### Placed objects are instances

An object placed from a `.gameobject` keeps a link to it. The scene saves only what the object changes, its overrides, so changing the asset changes every object placed from it, in every scene, except where an object overrides that value.

- A blue bar beside a field marks an override, and a component's header says "overridden".
- Right-click a field for **Revert to asset**, or a component's header for **Revert component to asset**.
- An instance has its asset's components: it can change their values, but not add or remove components. Do that on the asset.

## The Asset Editor

**View > Asset Editor**, or double-click a `.gameobject`, `.skeleton`, `.animation` or `.particles`. Each file opens in a tab with a 3D preview; the Inspector edits the tab's copy, which is saved with Ctrl + S (and has its own undo).

| Tab | What it shows |
|---|---|
| GameObject | The object's meshes under a studio light rig, its own light, and its Animator's clips playing |
| Skeleton | The bones over a model that uses them. Click a joint to add a socket, then move it with the gizmo |
| Animation | The clip playing on a model, with a timeline. Double-click the timeline to add an event, drag to move one, right-click to delete it |
| Particle effect | The effect playing on a loop, with its emitters' shapes. Restart, pause, slow it down, or carry it round a circle to see trails (see [particles](particles.md)) |

Right-drag (or Alt + drag) orbits, middle-drag pans, the wheel zooms and F frames the asset.

## Working in the hierarchy

| Action | How |
|---|---|
| Select | Click the object in the hierarchy or the Scene panel |
| Rename | Edit **Name** at the top of the Inspector |
| Duplicate | Right-click > **Duplicate** in the hierarchy, or Ctrl + D in the Scene panel |
| Delete | Right-click > **Delete** in the hierarchy, or Delete in the Scene panel |
| Copy and paste | Ctrl + C, then Ctrl + V, in the Scene panel |
| Save as an asset | Drag it from the hierarchy into the asset browser |
| Add from an asset | Drag a `.gameobject` into the Scene panel or the hierarchy |

A duplicate keeps the original's name, asset, own property values and components. The hierarchy is a flat list: objects don't have parents.

Copy and paste work within the open scene: paste makes a duplicate of the object you copied.

## Undo and redo

Ctrl + Z undoes and Ctrl + Y (or Ctrl + Shift + Z) redoes, while the game isn't playing. **Edit** names the step: "Move Torch", "Edit Floor", "Duplicate Wall", "Place Chest", "Delete Wall".

Every change to the scene can be undone: gizmo moves, Inspector edits, placing, duplicating, pasting and deleting objects. A drag or a typed value becomes one step when you let go. Settings panel edits are in the same history. The history keeps the last 100 steps and is cleared when you open another scene.

Ctrl + R and saving a script reload the scene from its file, so save the scene first if you want to keep your changes.

## Bounds in saved files

When the editor saves a scene or a `.gameobject`, it writes two boxes for each object, in world space and in metres:

- `bounds`: the box around its meshes;
- `colliderBounds`: the box around its collider.

Both are all zeros when the object has no mesh or no collider. The engine never reads them back: they're there so tools, and people reading the file, can see where things are and how much room they take without opening the editor. The Gilded Sin sample's level generator uses them to check its layouts.

```json
"colliderBounds": {
    "min": { "x": 3.0, "y": 0.9, "z": -4.0 },
    "max": { "x": 7.0, "y": 1.05, "z": 0.0 }
}
```

### Refreshing them

The bounds are only as fresh as the last save. If a tool writes or edits a scene file, have the editor load and save it to bring them up to date:

```sh
GauntletEditor path/to/Name.project --resave "[assets]/main.scene"
```

It exits with code 0 when every scene saved. Run it once per scene, so each scene is loaded in a fresh engine. See the [command line reference](../reference/command-line.md).

## The scene file

A `.scene` is JSON:

```json
{
    "meta": { "uuid": "...", "type": "Scene", ... },
    "scene": {
        "gameObjects": [
            {
                "name": "Torch",
                "className": "Torch",
                "entity": { "id": 7400000000000000012 },
                "asset": "[assets]/GameObjects/Props/Torch.gameobject",
                "overrides": {
                    "components": {
                        "Transform": { "position": { "x": 3.0, "y": 3.35, "z": 32.0 } },
                        "Light": { "linear": 0.2 }
                    }
                },
                "properties": [ ... ],
                "bounds": { ... },
                "colliderBounds": { ... }
            }
        ]
    }
}
```

An object placed from an asset saves its `overrides`; any other object saves all its `"components"`. Built-in resources, such as a material made with **New Material**, are in a `"resources"` section after `"meta"`. A `.gameobject` file has the same fields under `"gameobject"` instead of a list. See [files](../reference/files.md).
