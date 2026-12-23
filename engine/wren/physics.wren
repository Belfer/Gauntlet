/// @values
foreign class ColliderShape {
    construct new(i) {}
    
    foreign static plane
    foreign static box
    foreign static sphere
    foreign static capsule
    foreign static mesh
}

/// @values
foreign class ColliderAxis {
    construct new(i) {}
    
    foreign static axisX
    foreign static axisY
    foreign static axisZ
}

/// @values
foreign class ColliderFlags {
    construct new(i) {}
    
    foreign static dynamic
    foreign static Static
    foreign static kinematic
    foreign static character
}

foreign class CollisionFlags {
    /// @internal
    construct new(i) {}

    //! Groups
    /// The default group.
    foreign static default
    /// Static colliders: the level. Capitalised because `static` is a Wren keyword.
    foreign static Static
    /// Kinematic bodies.
    foreign static kinematic
    /// Debris.
    foreign static debris
    /// Triggers.
    foreign static trigger
    /// Character controllers.
    foreign static character
    /// Every group.
    foreign static all

    //! Operators
    /// Either set of flags.
    foreign |(v)
    /// Flags in both.
    foreign &(v)
    /// Flags in one but not both.
    foreign ^(v)
}

foreign class CastHitResult {
	/// @internal
	construct new() {}

    /// Whether the cast hit anything. `rayCast` and `sphereCast` return a result either way; check this first.
    foreign hasHit
	/// Where it hit, a `Vec3`.
	foreign point
	/// The surface normal at the hit, a `Vec3`.
	foreign normal

	/// The GameObject that owns the collider that was hit, or `null` if it belongs to none (for example, one spawned this frame).
	foreign gameObject
}

class Physics {
	/// The nearest hit along a ray, as a `CastHitResult`.
	foreign static rayCast(origin, direction, distance, group, mask)
	/// Every hit along a ray, as a list of `CastHitResult`.
	foreign static rayCastAll(origin, direction, distance, group, mask)
	/// The nearest hit of a sphere of `radius` swept along the ray.
	foreign static sphereCast(origin, direction, distance, radius, group, mask)
	/// Every hit of the swept sphere, as a list.
	foreign static sphereCastAll(origin, direction, distance, radius, group, mask)
}

// Paths over the level's navigation mesh: the one saved in the scene, or else one built from the
// level's static colliders the first time it's needed. The agent's size is in the project settings
// (Nav Agent Radius, ...).
class Navigation {
    /// Corner points (`Vec3`) from near `from` to near `to` along walkable ground: walk to each in turn. As close as it gets when `to` can't be reached; empty when `from` isn't near the mesh.
    foreign static findPath(from, to)
    /// The walkable point nearest `position` (within a couple of metres), or `null`.
    foreign static nearestPoint(position)
    /// Whether there's a straight walk from `from` to `to` that stays on walkable ground.
    foreign static canWalk(from, to)
    /// A random walkable point within `radius` of `center` that can be reached from it, or `null`.
    foreign static randomPoint(center, radius)
}
