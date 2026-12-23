---
title: GameObjects
sidebar_label: GameObjects
---

A GameObject is a scripted object in a scene: an entity with components, driven by a Wren class. A Wren GameObject class works the way a shader does for materials. It says which components the object has, what it does each frame, and which values the editor lets you change. A `.gameobject` asset then picks a class and sets its own values for it, the way a material sets values for a shader.

See the [scripting overview](overview.md) for how scripts load and when `start()` and `update()` run.

## A GameObject class

Extend `GameObject`, list the components the object needs with `#!components` above the class, take `data` in the constructor and pass it to `super`, then keep the components in fields:

```wren
import "core" for Time
import "math" for Vec3, Quat
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Collider

#!components(Transform, MeshFilter, MeshRenderer, Collider)
class Crate is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _coll = component(Collider)
    }

    // Components
    transform { _trx }
    meshFilter { _mf }
    meshRenderer { _mr }
    collider { _coll }

    start() {}
    update() {}
}
```

Things to know:

- Every class that extends `GameObject`, directly or through another class, is registered when the scripts load. You don't need to call `GameObject.register`; it's still there so old scripts run.
- `#!components` decides which components every object of the class has; subclasses get their base classes' too. They are there when the constructor runs, holding their values from the scene or the `.gameobject` asset (the mesh, the material, the position).
- `#!optional(Light)` names a component the class uses if the object's asset adds one. `component(Light)` is then the light, or `null`.
- The constructor also runs in the editor while the game isn't playing. Put gameplay in `start()` and `update()`.
- A class meant only as a base for others can say `static isAbstract { true }`. It then isn't registered itself, so it isn't offered in the editor. Wren doesn't inherit static methods, so its subclasses still register.
- The editor's Types panel (View > Types) lists the classes the engine registered and their properties.

## Properties

Mark a getter with a `#!property` attribute and it becomes a field in the inspector. The getter returns `property("name")`, where the name is the getter's own name:

```wren
class SkeletonWarrior is SkeletonMelee {
    #!property(type = "float", default = 175, min = 1, max = 500, tip = "Hit points")
    maxHealth { property("maxHealth") }

    #!property(type = "asset", ext = "gameobject", default = "[assets]/GameObjects/Skeletons/Axe.gameobject")
    weaponFile { property("weaponFile") }
}
```

Attribute values must be literals: numbers, strings and `true` or `false`.

### Types

| `type` | Inspector widget | `property(name)` returns | `default` |
|---|---|---|---|
| `"float"` | Slider (with `min` and `max`) or a drag field | Num | a number |
| `"int"` | Integer slider (with `min` and `max`) or a drag field | Num, rounded | a number |
| `"bool"` | Checkbox | Bool | `true` or `false` |
| `"string"` | Text field | String | a string |
| `"color"` | Colour picker | `Vec4` (r, g, b, a) | a string of numbers, e.g. `"1, 0.5, 0.2, 1"`, or one number |
| `"vec3"` | Three drag fields | `Vec3` | a string of numbers, e.g. `"0, 1.5, 0"`, or one number |
| `"asset"` | A slot you drop an asset on | String, the asset's path | a path string, or `""` |

A missing or unknown `type` is treated as `"float"`.

For `color` and `vec3`, write the numbers separated by commas or spaces, without brackets. Missing colour parts are 1 and missing vector parts are 0. A single number fills x, y and z.

### Keys

| Key | For | What it does |
|---|---|---|
| `type` | all | The type, from the table above. |
| `default` | all | The value when neither the object nor its asset sets one. |
| `min`, `max` | `float`, `int` | The slider's range. Without both (or with `min` equal to `max`) you get a drag field instead. |
| `tip` | all | The tooltip on the property's name in the inspector. |
| `ext` | `asset` | The file extension the slot accepts, e.g. `"gameobject"`, `"material"` or `"ogg"`. Without it, the slot takes `.gameobject` assets. |

A subclass inherits its base class's properties and can declare one again with the same name to change it. The inspector lists base class properties first.

### Where a value comes from

`property(name)` returns the first value it finds:

1. the value set on the object in the scene;
2. the value in the `.gameobject` asset the object came from, and then the asset that one came from, and so on;
3. the `default` in the script.

It returns `null` for a name that no `#!property` declares.

`property` reads the value each time you call it. If you use a value every frame, it's fine to call it every frame. If you need it once, read it in `start()`; Gilded Sin's torches do this:

```wren
#!property(type = "float", default = 0.5, min = 0, max = 4, tip = "How far the brightness wanders either way")
flicker { property("flicker") }

start() {
    _intensity = light.intensity
    _min = _intensity - flicker
    _max = _intensity + flicker
}
```

### In the inspector

Select an object in the scene to see its properties. A greyed-out name means the value comes from the object's asset or the script, not from the object itself. Change it and the object gets its own value. The reset button next to a value clears the object's own value, so it goes back to the asset's value or the script's default.

## .gameobject assets

A `.gameobject` asset stores a class name, the values of the object's components, and its own property values. It can also point at another `.gameobject` it's based on.

In the editor:

- **Make one from a script class:** right-click in the asset browser and choose New GameObject, then the class. The asset is created in the folder you're in.
- **Make one from an object in the scene:** drag the object from the hierarchy into the asset browser.
- **Change its defaults:** select the asset in the asset browser. Every object made from it that doesn't set its own value picks up the change.
- **Place one:** drag it into the Scene view or the hierarchy. The object's property values stay linked to the asset until you change them on the object.
- **Move an object's values into its asset:** select the object and click Apply to asset.

Gilded Sin's skeletons, chests, torches, pickups and spells all come from the `.gameobject` assets in `assets/GameObjects`. For the scene side of this, see [Scenes and GameObjects](../guides/scenes-and-gameobjects.md).

## Spawning objects

There are two ways to create a GameObject from a script.

`GameObject.load(path)` creates an object from a `.gameobject` asset. It gets the asset's components and values, and its properties stay linked to the asset:

```wren
var bolt = GameObject.load("[assets]/GameObjects/Characters/Bolt.gameobject")
bolt.transform.position = muzzle
```

`GameObject.create(Class)` creates an object of a class with no asset behind it. Its components start with their default values, and its properties are the script's defaults. Gilded Sin makes its camera this way:

```wren
_cam = GameObject.create(ThirdPersonCamera)
```

Both return the new object, so you can call your own methods on it straight away. Gilded Sin's pickups use a static helper that loads the asset and then sets the object up:

```wren
static spawn(kind, position, velocity, ground) {
    var file = kind == "potion" ? "Potion" : "Coin"
    var p = GameObject.load("[assets]/GameObjects/Props/%(file).gameobject")
    p.setup(kind, position, velocity, ground)
    return p
}
```

A spawned object's `start()` runs before its first `update()`, in the same frame if it was spawned during the GameObject updates.

Remove an object with `destroy()`. It's taken out at the end of the frame's GameObject updates.

Objects spawned while playing in the editor are gone when you stop, because stopping loads the scene again.

## Finding objects

There is no lookup by name or by class in the API. Two patterns cover what Gilded Sin needs.

**Keep your own lists.** Objects add themselves in `start()`, and a static class holds the lists. Gilded Sin's `GameState` does this; levers find the gates they open by name:

```wren
class GameState {
    static clearScene() {
        __named = {}
    }

    static register(name, obj) {
        if (!__named.containsKey(name)) __named[name] = []
        __named[name].add(obj)
    }

    static find(name) { __named.containsKey(name) ? __named[name] : [] }
}
```

```wren
start() {
    GameState.register(name, this)
}
```

Static fields survive `Scene.load`, so clear per-scene lists when a new scene starts.

**Ask physics.** Ray and sphere casts return hits, and each hit has the GameObject it struck, or `null`. Use `is` to check what it is:

```wren
var hits = Physics.sphereCastAll(origin, Vec3.new(0, 1, 0), 1, seekDistance, CollisionFlags.default, CollisionFlags.character)
for (hit in hits) {
    if (hit.gameObject is Player) {
        target = hit.gameObject
    }
}
```

See [physics](api/physics.md) for the casts.

## Components from script

These methods on `GameObject` take a component class from the `framework` module:

| Method | What it does |
|---|---|
| `component(Class)` | The object's component of that class, or `null`. |
| `hasComponent(Class)` | Whether the object has one. |
| `getComponent(Class)` | The object's component of that class. |
| `addComponent(Class)` | Adds one while the game runs and returns it, or returns the one the object has. |
| `removeComponent(Class)` | Removes it. |

Scripts written before `#!components` added their components in the constructor with `addComponent`. They still run, but the editor doesn't know those components until the constructor runs, so it can't show them on an asset or in the Asset Editor's preview.

The usual style is to keep what `component` returns in a field and give it a getter, so other code can write `player.transform.position` or `chest.meshRenderer.highlight`.

The component classes are `Transform`, `MeshFilter`, `MeshRenderer`, `Collider`, `RigidBody`, `CharacterController`, `Animator`, `Camera`, `Light`, `AudioSource`, `AudioListener`, `Attributes` and `Spline`. What each one lets a script do is in the [framework reference](api/framework.md); for what they do in the engine, see [Components](../guides/components.md).

Some examples from Gilded Sin:

```wren
// Move with the character controller
controller.moveVector = move * moveSpeed * Time.deltaTime

// Flash or glow a mesh: rgb is the colour, a is how much
meshRenderer.highlight = Vec4.new(1, 0.8, 0.45, 0.14)

// Change a material property for this renderer only
meshRenderer.setFloat("Dissolve", amount)

// Play an animation clip by its index in the Animator's list
animator.current = 2
```

## Other GameObject members

| Member | What it does |
|---|---|
| `name`, `name=(v)` | The object's name, as shown in the hierarchy. |
| `isValid` | Whether the object's entity still exists. |
| `property(name)` | The value of a declared property (see above). |
| `destroy()` | Removes the object at the end of the frame's updates. |

## Data assets

For data with no object in the scene (a weapon's stats, a level's settings), extend `DataAsset` instead. Its fields are declared with `#!property`, as on a GameObject, and each `.data` file holds values for them. Make one in the asset browser with right-click > **New Data Asset**, and edit it in the Inspector.

```wren
class SwordData is DataAsset {
    #!property(type = "float", default = 10)
    damage { property("damage") }
}

var sword = DataAsset.load("[assets]/Data/sword.data")   // a SwordData, or null
System.print(sword.damage)
```

See the [framework reference](api/framework.md#dataasset).
