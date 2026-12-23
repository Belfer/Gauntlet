---
title: math module
sidebar_label: math
---

```wren
import "math" for Math, Vec2, Vec3, Vec4, Vec4i, Quat, Mat4
```

Number helpers, vectors, rotations and matrices. Angles are in degrees unless a method says otherwise.

The debugger shows `Vec2`, `Vec3`, `Vec4` and `Quat` values with their components, so you can read them while paused.

## Math

Number helpers, written in Wren. All members are static.

<!-- api Math -->

```wren
_height = Math.damp(_height, target, 8, Time.deltaTime)
```

## Vec3

A 3D vector or point. Most of the API takes and returns these.

### Create

<!-- api Vec3: Create -->

Some getters, such as `transform.position` and `transform.scale`, hand back a vector that refers to the component's own value rather than a copy of it. So:

- take a `copy` when you keep one in a field, or it will follow the component: `_home = transform.position.copy`;
- change a component by setting the property, `transform.position = v`, not by changing the components of the vector you read.

Arithmetic (`+`, `-`, `*`, `/`) always makes a new vector.

### Constants

<!-- api Vec3: Constants -->

### Components

<!-- api Vec3: Components -->

### Length

<!-- api Vec3: Length -->

### Operators

<!-- api Vec3: Operators -->

There is no `==` for vectors; compare components, or check that `(a - b).sqrMagnitude` is small.

### Static methods

<!-- api Vec3: Static methods -->

```wren
var to = player.transform.position + Vec3.up * 1 - pos
var dist = to.magnitude
if (dist < 3.5) transform.position = pos + to / dist * Math.min(speed * dt, dist)
```

## Vec2

A 2D vector. It has components and constants only, no arithmetic.

<!-- api Vec2 -->

## Vec4

A four-component vector. Colours are `Vec4`s: (r, g, b, a), usually from 0 to 1. It has components and constants only, no arithmetic.

<!-- api Vec4 -->

```wren
meshRenderer.highlight = Vec4.new(1, 0.9, 0.5, 0.12)
```

## Vec4i

A four-component vector of integers.

<!-- api Vec4i -->

## Quat

A rotation, as a quaternion.

<!-- api Quat -->

```wren
transform.rotation = Quat.euler(0, _spin, 0) * Quat.euler(90, 0, 0)
var forward = transform.rotation * Vec3.forward
```

## Mat4

A 4x4 transformation matrix.

<!-- api Mat4 -->

`Transform.matrix` reads and writes an object's transform as a `Mat4`. Gilded Sin's chest swings its lid this way:

```wren
var hinge = Mat4.trs(_hinge, Quat.euler(angle, 0, 0), Vec3.one)
var unHinge = Mat4.trs(-_hinge, Quat.euler(0, 0, 0), Vec3.one)
_lid.transform.matrix = transform.matrix * _toChest * hinge * unHinge
```

`Mat4` has no components to read from script, and its `toString` doesn't work, so don't print one.
