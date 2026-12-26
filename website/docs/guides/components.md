---
title: Components
sidebar_label: Components
---

Components hold an object's data: where it is, what it looks like, how it collides. An object's script class lists the ones it needs above the class, and the Inspector shows a section for each one the object has:

```wren
#!components(Transform, Light)
class Torch is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _light = component(Light)
    }
}
```

A `.gameobject` asset, or an object not placed from one, can have more: **Add Component** in the Inspector, and right-click a component's header to remove it. The class's own components say "required". See [scenes and GameObjects](scenes-and-gameobjects.md).

This page lists every component, what it does and its Inspector fields. Scripts reach the same values through the component classes in the [framework API](../scripting/api/framework.md).

Resource slots (meshes, materials, skeletons, animations) work alike. Drop a file from the asset browser on the slot, or click an empty one to pick a file. Click a full one to edit the resource under it (a material's values, say). The ▾ next to it has the rest:

| Item | What it does |
|---|---|
| **New Material** | A material built in to the scene or `.gameobject` being edited, with no file of its own |
| **Quick Load...** | Pick a file |
| **Make Unique** | A built-in copy for this slot only, so editing it changes nothing else |
| **Save as File** | Moves a built-in resource to a file next to the scene, keeping its id |
| **Clear**, **Copy**, **Paste** | |
| **Show in Assets**, **Show in Resources** | Finds the file, or its entry in the [Resources view](assets-and-materials.md#asset-ids) |

## Transform

Where the object is. Almost every object has one.

| Field | What it is |
|---|---|
| Position | In metres |
| Rotation | Euler angles in degrees |
| Scale | 1, 1, 1 is the model's own size |

Click the coloured **X**, **Y** or **Z** button in front of a value to reset it (to 0, or to 1 for Scale). The gizmos in the Scene panel change the same values.

Physics ignores scale, except on fitted colliders. See [physics](physics.md).

## Mesh Filter

The meshes the object draws, as `.mesh` files made by importing a model (see [assets and materials](assets-and-materials.md)).

- **+** adds an empty slot at the end; **-** below the list removes the last one.
- Drop a `.mesh` file on a slot to fill it. The **-** on a row removes that slot.

Each mesh is drawn where its model placed it, then by the object's Transform.

## Mesh Renderer

How the meshes are drawn. It needs a Mesh Filter on the same object.

**Materials**

- **+** adds a slot and **-** removes the last one. Drop a `.material` file on a slot, or make a built-in one with ▾ > **New Material**.
- The first mesh uses the first material, the second the second, and so on. When there are fewer materials than meshes, they're reused in order, so one material covers every mesh.
- An object with no materials isn't drawn.

**Lighting**

| Field | What it does |
|---|---|
| Cast Shadows | `OFF`: casts no shadow. `ON`: casts one. `SHADOWS_ONLY`: casts a shadow but isn't drawn. `TWO_SIDED` behaves like `ON`. |
| Receive Shadows | Whether shadows fall on it |
| Contribute GI, Receive GI | Saved, but not used by the renderer yet |

Transparent (blended) materials never cast shadows.

From a script, a Mesh Renderer can also override its materials' properties for this object only (`setFloat`, `setColor`, `setVector`), tint it (`highlight`) and set the `layers` a render pipeline filters on. These aren't saved with the scene.

## Camera

A view the game is drawn from. The camera looks along its object's forward axis, from its Transform.

| Field | Default | What it is |
|---|---|---|
| Fov | 60 | The vertical field of view, in degrees |
| Near | 0.01 | The nearest distance drawn, in metres |
| Far | 1000 | The furthest distance drawn, in metres |

The aspect ratio follows the window. Every camera in the scene is drawn, by the project's render pipeline, so use one. The scene view has its own camera and shows a camera icon for each Camera object.

## Light

A point light that shines in every direction from its object's position.

| Field | Default | What it is |
|---|---|---|
| Intensity | 1 | Brightness |
| Constant | 1 | Falloff: the constant term |
| Linear | 0.1 | Falloff: how much it dims with distance |
| Quadratic | 0.01 | Falloff: how much it dims with the square of the distance |
| Color | white | The light's colour |

How the falloff is used is up to the shader. In the Gilded Sin sample's lit shaders, the brightness at a distance d is about intensity / (constant + linear × d + quadratic × d²), faded out near the edge of its range. Lowering Linear and Quadratic makes a light reach further.

The renderer uses up to 32 lights; any after the first 32 in the scene are left out. The four lights nearest the camera cast soft shadows. The scene view shows a light bulb icon for each light.

## Collider

The object's shape for physics: what characters bump into and what rays hit. See [physics](physics.md) for how shapes behave.

| Field | Shows for | What it is |
|---|---|---|
| Shape | all | `PLANE`, `BOX`, `SPHERE`, `CAPSULE` or `MESH` |
| Fit to mesh | BOX, MESH | Size the collider from the object's meshes |
| Center | all | Offset from the object's position, in metres |
| Size | BOX | Half the box's size along each axis |
| Radius | SPHERE, CAPSULE | In metres |
| Height | CAPSULE | The length of the straight part between the two rounded ends |
| Axis | CAPSULE | `AXIS_X`, `AXIS_Y` or `AXIS_Z`: which way the capsule points |
| Concave | MESH | Use the exact triangles instead of their convex hull (objects that don't move only) |
| Scale | MESH, not fitted | Scales the mesh collider |
| Mesh | MESH, not fitted | The `.mesh` file the collider is made from |

With **Fit to mesh** on, Center, Size, Scale and Mesh are worked out from the object's Mesh Filter and greyed out or hidden. A box takes the meshes' bounds; a mesh collider takes their triangles. Both follow the object's scale.

`PLANE` has no fields of its own in the Inspector.

An object with a Collider and no mesh is drawn in the scene view as an icon with its collider outlined in green. The selected object's collider is outlined in yellow.

## RigidBody

Makes the object's Collider a dynamic body: gravity pulls it and it's pushed by collisions, and physics moves the object's Transform. It needs a Collider on the same object.

It has no fields. Every rigid body has a mass of 1.

Without a RigidBody, a Collider is static level geometry that only moves when you move its Transform.

## CharacterController

A capsule that walks: it slides along walls, steps up small ledges and falls with gravity. The Gilded Sin sample's heroes and skeletons use one. Scripts move it every frame with `moveVector`.

| Field | Default | What it is |
|---|---|---|
| Offset | 0, 0, 0 | Where the capsule sits relative to the object |
| Width | 0.5 | The capsule's width, in metres |
| Height | 1.8 | The capsule's height, in metres |

Its step height (0.35 m) is saved with it but not shown in the Inspector. The scene view shows a running figure for a character without a mesh. See [physics](physics.md).

## Animator

Plays skeletal animations on a skinned mesh.

| Field | What it is |
|---|---|
| Enabled | Not used yet |
| Current | The clip playing, by its place in the list; -1 for none |
| Skeleton | The `.skeleton` file |
| Animations | The `.animation` clips. **+** adds a slot, **-** removes one |

Switching clips crossfades over 0.15 seconds. A second track, the layer, can play another clip on one bone and the bones below it (`spine` to start with) at a weight, such as an attack over a run. Speed, looping, the blend time and the layer are set from scripts; see the [framework API](../scripting/api/framework.md).

While an object with an Animator is selected, the scene view draws its bones in green.

The [Asset Editor](scenes-and-gameobjects.md#the-asset-editor) adds **sockets** to a skeleton (named points on a bone, for attaching weapons and effects) and **events** to a clip (named moments, such as a footstep). Scripts read them with `getSocketMatrix(name)` and `events`. Both are saved in the `.skeleton` and `.animation` files, and importing the model again keeps them.

Skinned meshes need a shader that reads the bones, such as the Gilded Sin sample's `SkinnedSimpleLit.shader`.

## AudioListener

The ears of the scene: positioned sounds are panned and faded from the first object with an AudioListener. Put one on the camera, or on the player. It has no fields. See [audio](audio.md).

## AudioSource

A marker for an object that makes sound. It has no fields yet: scripts play sounds with the `Audio` class. See [audio](audio.md).

## ParticleSystem

Plays a particle effect (a `.particles` asset) where its object is. **Play on start** plays it when the game runs, **Speed** plays it faster or slower, and **Destroy when done** removes the object once a one-off effect is over. The editor plays the selected object's effect, so you can see it without running the game. See [particles](particles.md).

## Spline

A marker for paths. It has no fields yet. The scene view shows a curve icon for an object with one.

## Attributes

A marker the Gilded Sin sample's characters carry. It has no fields and no section in the Inspector.

## Icons in the scene view

Objects without a mesh get an icon, picked by the first of these components they have:

| Component | Icon |
|---|---|
| Camera | A video camera |
| Light | A light bulb |
| AudioSource | A speaker |
| AudioListener | Headphones |
| ParticleSystem | A flame |
| Spline | A curve |
| CharacterController | A running figure |
| Collider | A square |
| none of these | A dot in a circle |
