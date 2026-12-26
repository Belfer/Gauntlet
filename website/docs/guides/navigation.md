---
title: Navigation
---

Characters that find their own way around the level, such as enemies chasing the player, walk on a **navigation mesh**: the parts of the level a character of a given size can stand on and reach. Gauntlet builds it for you from the level's static colliders, and scripts ask it for paths with the [`Navigation`](../scripting/api/physics.md#navigation) class.

## What it's built from

The mesh is built from every **static collider**: a Collider with no Rigid Body or Character Controller (see [Physics](physics.md)). Meshes without colliders, moving rigid bodies and characters don't count. Infinite planes don't either, so give a floor a box or mesh collider if characters should walk on it.

It's built in square tiles. When a static collider moves (a gate sliding shut, a bridge lowering), the tiles under it are built again once it has stayed put for a quarter of a second, so paths go around the gate while it's shut and through it once it's open. If the level grows past the mesh's edges, or another scene loads, the whole mesh is built again.

## The agent's size

The project settings (**Settings > Project Settings**) describe the characters that walk the mesh. One mesh serves them all, so set it for your typical character:

| Setting | Default | What it does |
|---|---|---|
| Nav Agent Radius | 0.45 | How wide they are (m). The mesh keeps this far from walls. |
| Nav Agent Height | 1.8 | How tall they are (m). Gaps lower than this aren't walkable. |
| Nav Max Climb | 0.4 | The tallest step they walk up (m). |
| Nav Max Slope | 45 | The steepest slope they walk up (degrees). |
| Nav Cell Size | 0.2 | How finely the level is sampled (m). Smaller follows the level more closely, and takes longer to build. |

Changing them builds the mesh again the next time it's used.

## Saved with the scene

Building a large level's mesh takes a moment, so **saving a scene saves its navigation mesh** in the scene file. When the scene loads, the saved mesh is used as long as the level still matches it: the saved mesh remembers the static colliders and the settings above, and if either changed, the engine builds a fresh one and logs:

```
Navigation mesh: the scene's saved one is out of date, building it
```

Save the scene again (or [resave](../reference/command-line.md#gauntleteditor) it from the command line) to store the new one. The log says where each mesh came from:

```
Navigation mesh: 24 tiles from the scene in 1.3 ms
Navigation mesh: 24 tiles from 18234 triangles in 212.0 ms
```

Without a saved mesh the first query builds it, so a scene that was never saved in the editor still works.

## Seeing it

In the Scene panel's top bar, click the arrow beside the gizmos button (or right-click the button) and tick **Navigation mesh**. The walkable polygons are drawn in light blue just above the floor, with their outer edges brighter. It follows your edits: move a wall and the mesh around it updates. The choice is remembered (the editor setting **Scene View Navmesh**).

Places you expected to be walkable and aren't usually have a gap that's too low for **Nav Agent Height**, a step that's taller than **Nav Max Climb**, or an area narrower than twice **Nav Agent Radius**.

## Using it from scripts

`Navigation` is in the `physics` module. All its members are static:

| Member | What it gives |
|---|---|
| `findPath(from, to)` | The corner points (`Vec3`) of a path from near `from` to near `to`. Walk to each in turn. When `to` can't be reached, the path goes as close as it can; when `from` isn't near the mesh, it's empty. |
| `nearestPoint(position)` | The walkable point nearest `position`, within a couple of metres, or `null`. |
| `canWalk(from, to)` | Whether a straight walk from `from` to `to` stays on walkable ground. |
| `randomPoint(center, radius)` | A random walkable point within `radius` of `center` that can be reached from it, or `null`. |

Points may be up to 2 m to the side and 4 m above or below the mesh, so pass a character's feet or its centre, whichever is easier.

An enemy that chases the player, asking for a new path twice a second and walking it with a Character Controller:

```wren
import "core" for Time
import "math" for Vec3
import "physics" for Navigation
import "framework" for GameObject, Transform, CharacterController

#!components(Transform, CharacterController)
class Chaser is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _cc = component(CharacterController)
        _path = []
        _repath = 0
    }

    target=(t) { _target = t }

    start() {}

    update() {
        if (_target == null) return

        _repath = _repath - Time.deltaTime
        if (_repath <= 0) {
            _repath = 0.5
            _path = Navigation.findPath(_trx.position, _target.transform.position)
        }

        // Drop the corners we've reached
        while (_path.count > 0 && flat(_path[0] - _trx.position).magnitude < 0.3) _path.removeAt(0)
        if (_path.count == 0) return

        var dir = flat(_path[0] - _trx.position).normalized
        _cc.moveVector = dir * 3 * Time.deltaTime
    }

    flat(v) { Vec3.new(v.x, 0, v.z) }
}
```

When there's a straight walk, a character can skip the path and head straight for its target: `if (Navigation.canWalk(from, to))`. To wander, pick `Navigation.randomPoint(home, 8)` and walk a path to it.

The Gilded Sin sample's skeletons (`Scripts/skeleton.wren`, `steerTo` and `pickRoam`) chase with `findPath`, asking again when the player moves more than a metre and a half, and wander to `randomPoint`s when they have nobody to chase.
