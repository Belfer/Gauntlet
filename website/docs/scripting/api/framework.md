---
title: framework module
sidebar_label: framework
---

```wren
import "framework" for GameObject, Scene, Transform, MeshFilter, MeshRenderer, Collider
```

GameObjects, scenes and the components. For how GameObject classes, properties and `.gameobject` assets fit together, read [GameObjects](../gameobjects.md) first.

## GameObject

The base class for scripted objects. Extend it; the engine registers every subclass on its own.

```wren
class Torch is GameObject {
    construct new(data) {
        super(data)
        _trx = addComponent(Transform)
        _light = addComponent(Light)
    }

    transform { _trx }
    light { _light }

    start() {}
    update() {}
}
```

### Creating objects

| Member | Description |
|---|---|
| `construct new(data)` | Your class's constructor. Call `super(data)` first, then add components. |
| `GameObject.create(Class)` | Creates an object of `Class` with no asset behind it, and returns it. |
| `GameObject.load(path)` | Creates an object from a `.gameobject` asset and returns it. Its components start as copies of the asset's, and its properties stay linked to the asset. |
| `GameObject.register(type)` | Not needed: subclasses register themselves. Kept so old scripts still run. |

### Lifecycle

Override these in your class.

| Method | Description |
|---|---|
| `start()` | Called once, before the object's first `update()`. |
| `update()` | Called every frame while the game plays. |
| `static isAbstract` | Return `true` from this static getter to keep a base class from being registered itself. |

### Members

| Member | Description |
|---|---|
| `name` | The object's name. |
| `name=(v)` | Renames the object. |
| `property(name)` | The value of a property declared with `#!property`: the object's own value, else its `.gameobject` asset's (and that asset's asset), else the script's default. `null` if no property has that name. |
| `isValid` | Whether the object's entity still exists. |
| `addComponent(Class)` | Adds a component and returns it. Add each component once, in the constructor. |
| `getComponent(Class)` | Returns the object's component of that class. |
| `hasComponent(Class)` | Whether the object has a component of that class. |
| `removeComponent(Class)` | Removes the component. |
| `destroy()` | Removes the object at the end of this frame's GameObject updates. |
| `initialize(data)` | Called by `create` and `load` after the constructor, to copy saved component values in. You don't call it yourself. |

`GameObjectBase` and `GameObjectData` are the foreign classes `GameObject` is built on. Scripts don't use them directly.

## Scene

All members are static.

| Member | Description |
|---|---|
| `Scene.load(path)` | Switches to the scene at `path`, such as `"[assets]/Scenes/crypt.scene"`, at the end of the frame. Static fields in your scripts survive the switch. |
| `Scene.path` | The path of the scene that's loaded. |

## Components

Component classes, for `addComponent`, `getComponent`, `hasComponent` and `removeComponent`. Their values are set in the inspector and saved with the scene or asset; the members below are what a script can read and change. For what each component does, see [Components](../../guides/components.md).

| Class | Scriptable members |
|---|---|
| [`Transform`](#transform) | position, rotation, scale, matrix |
| [`MeshFilter`](#meshfilter) | none |
| [`MeshRenderer`](#meshrenderer) | highlight, layers, per-renderer material properties |
| [`Collider`](#collider) | fitToMesh |
| [`RigidBody`](#others) | none |
| [`CharacterController`](#charactercontroller) | size, movement, impulses |
| [`Animator`](#animator) | clips, speed, blending, layers, bones |
| [`Camera`](#camera) | fov, aspect, near, far |
| [`Light`](#light) | intensity, falloff, colour |
| [`AudioSource`](#others) | none |
| [`AudioListener`](#others) | none |
| [`Attributes`](#others) | none |
| [`Spline`](#others) | none |

### Transform

Where the object is.

| Member | Description |
|---|---|
| `position`, `position=(v)` | The position, a `Vec3`. |
| `rotation`, `rotation=(v)` | The rotation, a `Quat`. |
| `scale`, `scale=(v)` | The scale, a `Vec3`. |
| `matrix`, `matrix=(v)` | The whole transform as a `Mat4`. |

The vectors these getters return refer to the transform's own values. Take a `.copy` to keep one, and set the property to change it:

```wren
_home = transform.position.copy
transform.position = _home + Vec3.up * bob
```

### MeshFilter

The meshes the object draws. Set them in the inspector; nothing is scriptable.

### MeshRenderer

How the object's meshes are drawn.

| Member | Description |
|---|---|
| `highlight`, `highlight=(v)` | A colour mixed over the object, a `Vec4`: rgb is the colour and a is how much (0 for none). Gilded Sin uses it for hit flashes and the glow on things you can use. |
| `layers`, `layers=(v)` | A bit mask a render pipeline can filter on. 1 by default. |
| `setFloat(name, value)` | Sets a float material property, by the shader's `#pragma property` name, for this renderer only. |
| `setColor(name, value)` | Sets a colour property, a `Vec4` (r, g, b, a), for this renderer only. |
| `setVector(name, value)` | Sets a vector property, a `Vec4`, for this renderer only. |
| `clearProperty(name)` | Goes back to the material's value for one property. |
| `clearProperties()` | Goes back to the material's values for every property. |

```wren
// A skeleton dissolving as it dies
meshRenderer.setFloat("Dissolve", amount)

// The Wizard's shield
_bubble.meshRenderer.setColor("ShieldColor", shieldColor)
_bubble.meshRenderer.setFloat("Fade", _fade)
```

### Collider

The object's collision shape. Shape, size and body type are set in the inspector.

| Member | Description |
|---|---|
| `fitToMesh`, `fitToMesh=(v)` | Whether the collider sizes itself from the object's meshes: a box takes their bounds, a mesh collider their triangles. |

### CharacterController

A capsule that walks and slides along the level, for players and enemies.

| Member | Description |
|---|---|
| `offset`, `offset=(v)` | The capsule's offset from the object, a `Vec3`. |
| `width`, `width=(v)` | The capsule's width. |
| `height`, `height=(v)` | The capsule's height. |
| `moveVector=(v)` | Moves the character by `v` (a `Vec3`) this step. Multiply by `Time.deltaTime`. |
| `linearVelocity=(v)` | Sets the character's velocity, a `Vec3`. |
| `rotation=(v)` | Sets the character's rotation, a `Quat`. |
| `applyImpulse(v)` | Pushes the character, a `Vec3`. Gilded Sin uses it for knockback. |

```wren
controller.moveVector = move * moveSpeed * Time.deltaTime
enemy.controller.applyImpulse(push.normalized * 14)
```

### Animator

Plays the object's animation clips, by their index in the Animator's list in the inspector.

| Member | Description |
|---|---|
| `current`, `current=(v)` | The clip playing. Setting it crossfades to the new clip over `blendTime`. |
| `hasEnded` | Whether the clip has reached its end. |
| `duration(index)` | The length of clip `index`, in seconds. |
| `speed`, `speed=(v)` | Playback speed, 1 is normal. |
| `blendTime`, `blendTime=(v)` | Crossfade time in seconds. |
| `looping`, `looping=(v)` | Whether the clip loops. |
| `getBoneMatrix(name)` | The matrix of the bone called `name`, a `Mat4`. The identity if there's no such bone. It's relative to the object, so Gilded Sin multiplies it onto `transform.matrix` to put weapons in hands: `transform.matrix * animator.getBoneMatrix("handslot.r")`. |

A layer plays a second clip on one bone and everything below it, over the base clip. The bone is `layerMask`, `"spine"` by default, which is the upper body.

| Member | Description |
|---|---|
| `layerMask`, `layerMask=(v)` | The name of the bone the layer starts at. |
| `layerCurrent`, `layerCurrent=(v)` | The layer's clip. |
| `layerPlay(index)` | Plays a clip on the layer from the start, even if it's already playing. |
| `layerHasEnded` | Whether the layer's clip has finished. |
| `layerSpeed`, `layerSpeed=(v)` | The layer's playback speed. |
| `layerLooping`, `layerLooping=(v)` | Whether the layer's clip loops. |
| `layerWeight`, `layerWeight=(v)` | How much the layer overrides the base, 0 to 1. It eases there over `blendTime`, so 0 fades the layer out. |

### Camera

| Member | Description |
|---|---|
| `fov`, `fov=(v)` | Field of view. Gilded Sin's camera uses 45. |
| `aspect`, `aspect=(v)` | Aspect ratio. |
| `near`, `near=(v)` | Near clip distance. |
| `far`, `far=(v)` | Far clip distance. |

### Light

A light, such as a torch.

| Member | Description |
|---|---|
| `intensity`, `intensity=(v)` | Brightness. |
| `constant`, `constant=(v)` | The constant term of the falloff. |
| `linear`, `linear=(v)` | The linear term of the falloff. |
| `quadratic`, `quadratic=(v)` | The quadratic term of the falloff. |
| `color`, `color=(v)` | The colour, a `Vec3` (r, g, b). |

Gilded Sin's torches flicker by changing `intensity` and `color` in `update()`.

### Others

`RigidBody`, `AudioSource`, `AudioListener`, `Attributes` and `Spline` have no scriptable members. Add them so the object has them, and set their values in the inspector. The object with an `AudioListener` is where the game's sound is heard from.
