---
title: Building a level
sidebar_label: Building a level
---

This tutorial builds a small room: a floor, walls, a couple of torches, with colliders the player can't walk through. Along the way you save the pieces as `.gameobject` assets so you can reuse them.

It carries on from [your first project](first-project.md): you need the `Prop` and `Lamp` classes from there, and the `Shaders` and `Models/Environment` folders copied from the Gilded Sin sample. The Gilded Sin sample's own levels are built the same way, from the assets in its `GameObjects/Environment` and `GameObjects/Props` folders.

## Lay the floor

1. Drag `Prop.gameobject` into the Scene panel.
2. In the Inspector, give its **Mesh Filter** the mesh `floor_tile_large_floor_tile_large_0.mesh` and its **Mesh Renderer** the material `floor_tile_large_0.material` (click **+**, then drag the file onto the new slot).
3. Name it `FloorTile`.
4. Set its **Position** to whole numbers, such as 0, 0, 0.

Gilded Sin's floor and wall models are 4 metres across, so tiles line up when their positions are multiples of 4. Turn on **Snap** in the gizmo bar and set the step to 4 to place them by dragging.

## Give it a collider

`Prop` has a **Collider**. Its shape starts as a **BOX** of the size you type in. Rather than measure the tile, tick **Fit to mesh**:

- A **BOX** collider then takes the box around the object's meshes.
- A **MESH** collider takes the meshes' own triangles.

Both follow the object's scale. While **Fit to mesh** is on, **Center** and **Size** are worked out for you and greyed out.

Click the **Show physics colliders** button in the Scene panel's top-left bar to see the colliders drawn over the scene. Static colliders are green.

## Save it as a `.gameobject` asset

Now that the tile is set up, keep it:

1. In the asset browser, make a folder for your pieces: right-click an empty space, **New Folder**, then rename it `Level` (double-click its name or press F2). Open it.
2. Drag `FloorTile` from the hierarchy into the asset browser's file area.

That writes `Level/FloorTile.gameobject` with the object's class, components and values. The object in the scene now comes from that asset.

To place more tiles, drag `FloorTile.gameobject` into the scene as many times as you need, or select a tile and press **Ctrl + D** in the Scene panel to duplicate it. Move each copy into place.

## Walls

Make a wall the same way:

1. Drag `Prop.gameobject` into the scene, give it `wall_wall_0.mesh` or any other wall mesh from `Models/Environment`, and the same material as the floor (Gilded Sin's environment models share one texture).
2. Name it `Wall`, tick **Fit to mesh** on its collider, and drag it into the `Level` folder.
3. Place walls around the floor. Rotate them by 90 degrees with **E** and snapping on, or type the angle into **Rotation**.

### Boxes or exact shapes

A fitted box is the cheapest collider and right for straight walls, pillars, crates and floor tiles. Some pieces aren't box-shaped: a corner, a doorway, stairs. For those:

1. Set **Shape** to **MESH**.
2. Keep **Fit to mesh** on.
3. Tick **Concave**.

The collider is then the meshes' exact triangles, so the player can walk through the doorway and up the stairs. Without **Concave**, a mesh collider is the convex hull of the vertices: like shrink-wrapping the mesh, which fills in a doorway.

Concave colliders are for objects that don't move. See [physics](../guides/physics.md) for the details.

### Colliders without a mesh

To block a gap with nothing to see, such as the edge of a drop, use an object with a Collider and no mesh: a `Prop` with no mesh slots will do. The scene view draws such objects as an icon with their collider outlined in green, so you can still click and move them. Untick **Fit to mesh** and type its **Size**.

**Size** is half the box's extent along each axis: a size of 2, 1, 0.5 makes a box 4 m wide, 2 m tall and 1 m deep.

## Light it

1. Drag `Lamp.gameobject` into the scene and lift it to head height near a wall.
2. In its **Light**, set **Color** to a warm orange and raise **Intensity**.
3. **Constant**, **Linear** and **Quadratic** set how the light fades with distance. Lower **Linear** and **Quadratic** to light further.

The scene view shows a light bulb icon for each light. The four lights nearest the camera cast shadows. The renderer uses up to 32 lights; any after the first 32 in the scene are left out.

The Gilded Sin sample's torches are a `Torch` class (in its `Scripts/utils.wren`) that flickers its light, with a ParticleSystem playing `TorchFlame.particles` for the flame (see [particles](../guides/particles.md)). Copy that idea once you've read [your first script](first-script.md).

## Change a piece everywhere

Objects placed from a `.gameobject` asset stay linked to it for the **properties** their script declares (the values under **Script** in the Inspector). Change a property on the asset and every object that hasn't set its own value picks it up. In the Inspector:

- A greyed-out property name means the value comes from the asset or the script.
- The reset button next to a value clears the object's own value.
- **Apply to asset** moves the object's own values into its `.gameobject`.

Components are copied when you place an object, and then saved with the scene. Changing a mesh or a collider on one object doesn't change the asset. To update the asset, drag the changed object back into the same folder: it saves over the file with the same name. Objects already in the scene keep their components; new ones get the change.

See [scenes and GameObjects](../guides/scenes-and-gameobjects.md) for how properties are looked up.

## Save and walk around

Press **Ctrl + S**. To walk around the room you need a player: a GameObject with a **CharacterController** and a script that moves it. See [physics](../guides/physics.md) and the Gilded Sin sample's `Scripts/player.wren`.

## Check a level from its files

Each object in a saved scene records `bounds`, the world-space box around its meshes, and `colliderBounds`, the box around its collider. Tools can check a layout from the files without opening the editor. See [scenes and GameObjects](../guides/scenes-and-gameobjects.md).
