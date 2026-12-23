---
title: physics module
sidebar_label: physics
---

```wren
import "physics" for Physics, Navigation, CastHitResult, CollisionFlags, ColliderShape, ColliderAxis, ColliderFlags
```

Ray and sphere casts against the physics world, and paths over the navigation mesh. Colliders, rigid bodies and character controllers are components; see the [framework reference](framework.md) for what scripts can do with them, and [Physics](../../guides/physics.md) for how they work.

## Physics

All members are static. Every cast takes:

- `origin`: where it starts, a `Vec3`;
- `direction`: which way it goes, a `Vec3`;
- `distance`: how far it goes;
- `group` and `mask`: `CollisionFlags` that filter what it can hit. `group` is what the cast counts as; `mask` is what it hits.

<!-- api Physics -->

Gilded Sin's skeletons look for the player with a wide sphere:

```wren
var hits = Physics.sphereCastAll(origin, Vec3.new(0, 1, 0), 1, seekDistance, CollisionFlags.default, CollisionFlags.character)
for (hit in hits) {
    if (hit.gameObject is Player) {
        target = hit.gameObject
    }
}
```

And the Barbarian's axe sweeps a small sphere along the blade:

```wren
var hit = Physics.sphereCast(pos + wfwd * 0.5, wfwd, 0.8, 0.2, CollisionFlags.default, CollisionFlags.character)
if (hit.hasHit && hit.gameObject is Enemy) {
    enemy = hit.gameObject
}
```

## CastHitResult

One hit from a cast.

<!-- api CastHitResult -->

## CollisionFlags

Collision groups, for the `group` and `mask` of a cast. Combine them with the operators.

<!-- api CollisionFlags: Groups -->

<!-- api CollisionFlags: Operators -->

```wren
var mask = CollisionFlags.Static | CollisionFlags.character
```

## ColliderShape, ColliderAxis, ColliderFlags

Values that name a collider's shape, its axis and its body type. Nothing in the script API takes them yet; set these on the Collider in the inspector.

<!-- api-values ColliderShape, ColliderAxis, ColliderFlags -->

## Navigation

Paths over the level's walkable ground, for enemies and other characters that find their own way. The navigation mesh is the one saved in the scene, or else it's built from the level's static colliders the first time it's needed; its agent size comes from the project settings (**Nav Agent Radius** and the like). All members are static.

<!-- api Navigation -->

```wren
_path = Navigation.findPath(transform.position, hero.transform.position)
// then walk to _path[0], _path[1], ... in turn
```
