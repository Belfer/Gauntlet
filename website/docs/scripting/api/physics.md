---
title: physics module
sidebar_label: physics
---

```wren
import "physics" for Physics, CastHitResult, CollisionFlags, ColliderShape, ColliderAxis, ColliderFlags
```

Ray and sphere casts against the physics world. Colliders, rigid bodies and character controllers are components; see the [framework reference](framework.md) for what scripts can do with them, and [Physics](../../guides/physics.md) for how they work.

## Physics

All members are static. Every cast takes:

- `origin`: where it starts, a `Vec3`;
- `direction`: which way it goes, a `Vec3`;
- `distance`: how far it goes;
- `group` and `mask`: `CollisionFlags` that filter what it can hit. `group` is what the cast counts as; `mask` is what it hits.

| Method | Description |
|---|---|
| `Physics.rayCast(origin, direction, distance, group, mask)` | The nearest hit along a ray, as a `CastHitResult`. |
| `Physics.rayCastAll(origin, direction, distance, group, mask)` | Every hit along a ray, as a list of `CastHitResult`. |
| `Physics.sphereCast(origin, direction, distance, radius, group, mask)` | The nearest hit of a sphere of `radius` swept along the ray. |
| `Physics.sphereCastAll(origin, direction, distance, radius, group, mask)` | Every hit of the swept sphere, as a list. |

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

| Member | Description |
|---|---|
| `hasHit` | Whether the cast hit anything. `rayCast` and `sphereCast` return a result either way; check this first. |
| `point` | Where it hit, a `Vec3`. |
| `normal` | The surface normal at the hit, a `Vec3`. |
| `gameObject` | The GameObject that owns the collider that was hit, or `null` if it belongs to none (for example, one spawned this frame). |

## CollisionFlags

Collision groups, for the `group` and `mask` of a cast. Combine them with the operators.

| Value |
|---|
| `CollisionFlags.default` |
| `CollisionFlags.Static` (capitalised because `static` is a Wren keyword) |
| `CollisionFlags.kinematic` |
| `CollisionFlags.debris` |
| `CollisionFlags.trigger` |
| `CollisionFlags.character` (character controllers are in this group) |
| `CollisionFlags.all` (every group) |

| Operator | Description |
|---|---|
| `a \| b` | Either set of flags. |
| `a & b` | Flags in both. |
| `a ^ b` | Flags in one but not both. |

```wren
var mask = CollisionFlags.Static | CollisionFlags.character
```

## ColliderShape, ColliderAxis, ColliderFlags

Values that name a collider's shape, its axis and its body type. Nothing in the script API takes them yet; set these on the Collider in the inspector.

| Class | Values |
|---|---|
| `ColliderShape` | `plane`, `box`, `sphere`, `capsule`, `mesh` |
| `ColliderAxis` | `axisX`, `axisY`, `axisZ` |
| `ColliderFlags` | `dynamic`, `Static`, `kinematic`, `character` |
