---
title: Physics
sidebar_label: Physics
---

Gauntlet uses [Bullet](https://github.com/bulletphysics/bullet3) for collisions. Three components take part:

- a **Collider** gives an object a shape;
- a **RigidBody** makes that shape move under gravity and collisions;
- a **CharacterController** is a capsule that walks, for players and enemies.

The world's gravity is 9.81 m/s² downwards. Physics advances one fixed step of 1/60 s each frame the game runs, so it only runs while you play.

## Colliders

A Collider on its own is static: level geometry that other things bump into. It follows its object's Transform, so a script can still move it (a gate sliding open, a lever turning).

### Shapes

| Shape | Fields | Good for |
|---|---|---|
| `BOX` | Center, Size | Walls, floors, crates, pillars. The cheapest and most reliable shape. |
| `SPHERE` | Center, Radius | Balls, round pickups |
| `CAPSULE` | Center, Radius, Height, Axis | Tall rounded things: barrels, posts, bodies |
| `MESH` | Center, Concave, Scale, Mesh | Shapes a box can't follow: corners, doorways, stairs, rubble |
| `PLANE` | none in the Inspector | |

**Size** is half the box's size along each axis, so the default of 1, 1, 1 is a 2 m cube. A capsule's **Height** is the length between its two rounded ends; **Axis** says which way it points.

### Fit to mesh

Measuring colliders by hand is slow and easy to get wrong. A `BOX` or `MESH` collider can **Fit to mesh** instead:

- A box takes the box around the object's meshes, as they're drawn.
- A mesh collider takes the meshes' own triangles (or their convex hull; see below).

Both are rebuilt when the object's scale changes, so a fitted collider always matches what you see. While it's on, Center, Size, Scale and Mesh are worked out and can't be edited.

Scripts can turn it on too: `collider.fitToMesh = true`.

### Convex and concave mesh colliders

A `MESH` collider is one of two kinds:

- **Convex** (Concave off): the convex hull of the vertices, as if the mesh were shrink-wrapped. It's quick, but it fills in every hollow: a doorway becomes a solid block, and stairs become a ramp.
- **Concave** (Concave on): the exact triangles. Players walk through doorways and up each step. Use it for objects that don't move; Bullet doesn't simulate moving concave shapes.

For a level, fit boxes to walls, pillars and props, and fitted concave meshes to corners, doorways and stairs. That's how the Gilded Sin sample's levels are built.

Without Fit to mesh, a mesh collider is made from the `.mesh` file you drop on its **Mesh** slot, times its **Scale**.

### Scale

Physics doesn't scale shapes with the Transform. A box of size 1 on an object scaled by 2 is still a 2 m cube, a sphere keeps its radius, and so on. Fitted colliders are the exception: they're built at the object's scale. If you scale an object, fit its collider or set its size to match.

## Rigid bodies

Add a RigidBody to an object with a Collider and physics moves it: it falls, lands and is knocked about by collisions, and its Transform follows. A rigid body has no fields; every one has a mass of 1.

Give rigid bodies `BOX`, `SPHERE`, `CAPSULE` or convex `MESH` colliders, not concave ones.

## Character controllers

A CharacterController is a capsule for anything that walks. It slides along walls instead of stopping dead, steps up ledges up to its step height (0.35 m), and falls when there's nothing under it. Its **Width**, **Height** and **Offset** are in the Inspector; see [components](components.md).

A script moves it every frame:

```wren
_cc.moveVector = direction * speed * Time.deltaTime   // this frame's step
_cc.applyImpulse(away * 14)                           // a knock-back
```

The physics step moves the capsule and the object's Transform follows. The controller only exists after the first physics step, so these calls do nothing on the frame the object is created. See the Gilded Sin sample's `Scripts/character.wren` and the [physics API](../scripting/api/physics.md) for the exact calls.

Characters collide with static colliders and with each other.

## Rays and sweeps

To ask what's in a direction, cast a ray or a sphere:

```wren
var hit = Physics.rayCast(origin, direction, 10, CollisionFlags.default, CollisionFlags.all)
if (hit.hasHit) {
    System.print(hit.point)
    var obj = hit.gameObject   // the GameObject it hit
}
```

`rayCastAll`, `sphereCast` and `sphereCastAll` work the same way; the `All` versions return every hit. The last two arguments filter by collision group and mask (`CollisionFlags.default`, `Static`, `kinematic`, `debris`, `trigger`, `character`, `all`). The Gilded Sin sample uses sphere casts for melee hits, for projectiles and for enemies looking for the player. See the [physics API](../scripting/api/physics.md).

There are no trigger volumes or collision events in 1.0. Check for overlaps with casts, or with distances in script, as the Gilded Sin sample's floor seals and pickups do.

## Seeing colliders

The scene view helps in two ways:

- **Outlines.** Objects without a mesh are drawn as an icon with their collider's box outlined in green. The selected object's collider is outlined in yellow, so you can check a fit at a glance.
- **The colliders overlay.** Click **Show physics colliders** in the Scene panel's top-left bar to draw every collider as Bullet sees it: static colliders in green, characters in blue, moving rigid bodies in orange. It's drawn in the scene view whether or not the game is playing.

Saved scenes also record each object's `colliderBounds`, so tools can check collision from the files; see [scenes and GameObjects](scenes-and-gameobjects.md#bounds-in-saved-files).
