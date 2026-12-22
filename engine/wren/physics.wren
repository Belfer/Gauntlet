foreign class ColliderShape {
    construct new(i) {}
    
    foreign static plane
    foreign static box
    foreign static sphere
    foreign static capsule
    foreign static mesh
}

foreign class ColliderAxis {
    construct new(i) {}
    
    foreign static axisX
    foreign static axisY
    foreign static axisZ
}

foreign class ColliderFlags {
    construct new(i) {}
    
    foreign static dynamic
    foreign static Static
    foreign static kinematic
    foreign static character
}

foreign class CollisionFlags {
    construct new(i) {}

    foreign |(v)
    foreign &(v)
    foreign ^(v)
    
    foreign static default
    foreign static Static
    foreign static kinematic
    foreign static debris
    foreign static trigger
    foreign static character
    foreign static all
}

foreign class CastHitResult {
	construct new() {}

    foreign hasHit
	foreign point
	foreign normal

	foreign gameObject
}

class Physics {
	foreign static rayCast(origin, direction, distance, group, mask)
	foreign static rayCastAll(origin, direction, distance, group, mask)
	foreign static sphereCast(origin, direction, distance, radius, group, mask)
	foreign static sphereCastAll(origin, direction, distance, radius, group, mask)
}

// Paths over the level's navigation mesh, built from its static colliders the first time it's
// needed (nothing to bake). The agent's size is in the project settings (Nav Agent Radius, ...).
class Navigation {
    // Corner points from near `from` to near `to` along walkable ground: walk to each in turn.
    // As close as it gets when `to` can't be reached; empty when `from` isn't near the mesh.
    foreign static findPath(from, to)
    // The walkable point nearest `position` (within a couple of metres), or null.
    foreign static nearestPoint(position)
    // Whether there's a straight walk from `from` to `to` that stays on walkable ground.
    foreign static canWalk(from, to)
    // A random walkable point within `radius` of `center` that can be reached from it, or null.
    foreign static randomPoint(center, radius)
}
