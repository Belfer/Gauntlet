---
title: framework module
sidebar_label: framework
---

```wren
import "framework" for GameObject, DataAsset, Scene, Transform, MeshFilter, MeshRenderer, Collider
```

GameObjects, data assets, scenes and the components. For how GameObject classes, properties and `.gameobject` assets fit together, read [GameObjects](../gameobjects.md) first.

## GameObject

The base class for scripted objects. Extend it; the engine registers every subclass on its own.

The `#!components` line above the class lists the components every object of it has; they are there, holding the object's saved values, when the constructor runs. `#!optional` names ones its `.gameobject` asset may add. Subclasses get their base classes' components.

```wren
#!components(Transform, Light)
class Torch is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _light = component(Light)
    }

    transform { _trx }
    light { _light }

    start() {}
    update() {}
}
```

### Creating objects

<!-- api GameObject: Creating objects -->

### Lifecycle

Override these in your class.

<!-- api GameObject: Lifecycle -->

A base class meant only to be extended can have `static isAbstract { true }`, so it isn't registered itself.

### Members

<!-- api GameObject: Members -->

### Networking

In a network game, objects that have a network id are the same object on every machine: RPCs on one run on all of them, and one machine, its authority, decides where it is. See [Network games](../../guides/networking.md) and the [network module](network.md).

<!-- api GameObject: Networking -->

```wren
#!components(Transform, MeshFilter, MeshRenderer)
class Door is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
    }

    // The host opens it here and on every other machine; clients that join later get it too
    #!rpc(callLocal = true, replay = true)
    open() { _open = true }

    update() {
        if (Network.isServer && !_open && playerIsNear) rpc("open", [])
    }
}
```

`Rpc.sender` is the peer whose RPC is running (`Network.remoteSender` is the same).

<!-- api Rpc -->

`GameObjectBase` and `GameObjectData` are the foreign classes `GameObject` is built on. Scripts don't use them directly.

## Scene

All members are static.

<!-- api Scene -->

## DataAsset

The base class for data-only assets: a class declares fields with `#!property`, as a GameObject does, and each `.data` file holds values for them (the rest are the declared defaults). No entity, components or update. Make one in Assets: right-click > **New Data Asset**.

```wren
class SwordData is DataAsset {
    #!property(type = "float", default = 10)
    damage { property("damage") }
}

var sword = DataAsset.load("[assets]/Data/sword.data")
```

<!-- api DataAsset -->

## Components

Component classes, for `#!components` and `component`. Their values are set in the inspector and saved with the scene or asset; the members below are what a script can read and change. For what each component does, see [Components](../../guides/components.md).

| Class | Scriptable members |
|---|---|
| [`Transform`](#transform) | position, rotation, scale, matrix |
| [`MeshFilter`](#meshfilter) | none |
| [`MeshRenderer`](#meshrenderer) | highlight, layers, per-renderer material properties |
| [`Collider`](#collider) | fitToMesh |
| [`RigidBody`](#others) | none |
| [`CharacterController`](#charactercontroller) | size, movement, impulses, solidity |
| [`Animator`](#animator) | clips, speed, playhead, events, blending, layers, bones, sockets |
| [`Camera`](#camera) | fov, aspect, near, far |
| [`Light`](#light) | intensity, falloff, colour, shadow layers |
| [`AudioSource`](#audiosource) | clip, volume, pitch, playback |
| [`ParticleSystem`](#particlesystem) | effect, playback, speed, emitting by hand |
| [`AudioListener`](#others) | none |
| [`Attributes`](#others) | none |
| [`Spline`](#others) | none |

### Transform

Where the object is.

<!-- api Transform -->

The vectors these getters return refer to the transform's own values. Take a `.copy` to keep one, and set the property to change it:

```wren
_home = transform.position.copy
transform.position = _home + Vec3.up * bob
```

### MeshFilter

The meshes the object draws. Set them in the inspector; nothing is scriptable.

### MeshRenderer

How the object's meshes are drawn.

<!-- api MeshRenderer -->

```wren
// A skeleton dissolving as it dies
meshRenderer.setFloat("Dissolve", amount)

// The Wizard's shield
_bubble.meshRenderer.setColor("ShieldColor", shieldColor)
_bubble.meshRenderer.setFloat("Fade", _fade)
```

### Collider

The object's collision shape. Shape, size and body type are set in the inspector.

<!-- api Collider -->

### CharacterController

A capsule that walks and slides along the level, for players and enemies.

<!-- api CharacterController -->

```wren
controller.moveVector = move * moveSpeed * Time.deltaTime
enemy.controller.applyImpulse(push.normalized * 14)
```

### Animator

Plays the object's animation clips, by their index in the Animator's list in the inspector.

<!-- api Animator -->

A layer plays a second clip on one bone and everything below it, over the base clip. The bone is `layerMask`, `"spine"` by default, which is the upper body.

<!-- api Animator: Layer -->

### Camera

<!-- api Camera -->

### Light

A light, such as a torch.

<!-- api Light -->

Gilded Sin's torches flicker by changing `intensity` and `color` in `update()`.

### AudioSource

Plays an Ogg clip from where its object is. Whether it loops, plays on start and fades with distance (or plays everywhere, for ambience) are set in the inspector.

<!-- api AudioSource -->

```wren
_sfx.clip = "[assets]/Audio/Combat/block_0.ogg"
_sfx.pitch = 1.1
_sfx.play()
```

### ParticleSystem

Plays a particle effect (a `.particles` asset) where its object is, and moves with it. See [Particles](../../guides/particles.md).

<!-- api ParticleSystem -->

```wren
_fire = component(ParticleSystem)
_fire.speed = 2            // burn faster
_fire.emit(20)             // a puff on top of what it emits anyway
_fire.stop()               // the flame dies down
```

### Others

`RigidBody`, `AudioListener`, `Attributes` and `Spline` have no scriptable members. Declare them, or add them to the object's asset, and set their values in the inspector. The object with an `AudioListener` is where the game's sound is heard from.
