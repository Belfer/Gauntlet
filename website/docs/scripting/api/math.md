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

| Member | Description |
|---|---|
| `Math.pi` | 3.14159265359 |
| `Math.lerp(a, b, t)` | Linear interpolation: `a` at `t` = 0, `b` at `t` = 1. Not clamped. |
| `Math.damp(a, b, lambda, dt)` | Frame-rate independent easing from `a` towards `b`; a bigger `lambda` is faster. Call it every frame with `Time.deltaTime`. |
| `Math.invLerp(a, b, v)` | Where `v` lies between `a` and `b`, from 0 to 1, clamped. |
| `Math.remap(iF, iT, oF, oT, v)` | Maps `v` from the range `iF`..`iT` to `oF`..`oT`, clamped. |
| `Math.min(l, r)` | The smaller of two numbers. |
| `Math.max(l, r)` | The larger of two numbers. |
| `Math.clamp(a, f, t)` | `a`, kept between `f` and `t`. |
| `Math.radians(deg)` | Degrees to radians. |
| `Math.degrees(rad)` | Radians to degrees. |
| `Math.mod(x, m)` | `x` modulo `m`, always positive for positive `m`. |

```wren
_height = Math.damp(_height, target, 8, Time.deltaTime)
```

## Vec3

A 3D vector or point. Most of the API takes and returns these.

### Create

| Member | Description |
|---|---|
| `Vec3.new(x, y, z)` | A new vector. |
| `Vec3.copy(v)` | A new vector with `v`'s components. |
| `copy` | A copy of this vector. |

Some getters, such as `transform.position` and `transform.scale`, hand back a vector that refers to the component's own value rather than a copy of it. So:

- take a `copy` when you keep one in a field, or it will follow the component: `_home = transform.position.copy`;
- change a component by setting the property, `transform.position = v`, not by changing the components of the vector you read.

Arithmetic (`+`, `-`, `*`, `/`) always makes a new vector.

### Constants

| Member | Value |
|---|---|
| `Vec3.zero` | (0, 0, 0) |
| `Vec3.one` | (1, 1, 1) |
| `Vec3.left`, `Vec3.right` | (-1, 0, 0), (1, 0, 0) |
| `Vec3.down`, `Vec3.up` | (0, -1, 0), (0, 1, 0) |
| `Vec3.back`, `Vec3.forward` | (0, 0, -1), (0, 0, 1) |
| `Vec3.positiveInfinity`, `Vec3.negativeInfinity` | Every component infinite. |

### Components

| Member | Description |
|---|---|
| `x`, `y`, `z` | The components. Each has a setter: `v.y = 0`. |
| `[i]`, `at(i)` | Component 0, 1 or 2. |
| `set(x, y, z)` | Sets all three components. |

### Length

| Member | Description |
|---|---|
| `magnitude` | The length. |
| `sqrMagnitude` | The squared length. Cheaper; use it to compare distances. |
| `normalized` | This vector with a length of 1. |
| `Vec3.normalize(v)` | `v` with a length of 1. |

### Operators

| Operator | Description |
|---|---|
| `a + b` | Adds two vectors. |
| `a - b` | Subtracts `b` from `a`. |
| `-a` | The negated vector (also `a.negate`). |
| `a * n` | Multiplies by a number. |
| `a / n` | Divides by a number. |

There is no `==` for vectors; compare components, or check that `(a - b).sqrMagnitude` is small.

### Static methods

| Method | Description |
|---|---|
| `Vec3.dot(a, b)` | The dot product. |
| `Vec3.cross(a, b)` | The cross product. |
| `Vec3.lerp(a, b, t)` | Linear interpolation between two vectors. |

```wren
var to = player.transform.position + Vec3.up * 1 - pos
var dist = to.magnitude
if (dist < 3.5) transform.position = pos + to / dist * Math.min(speed * dt, dist)
```

## Vec2

A 2D vector. It has components and constants only, no arithmetic.

| Member | Description |
|---|---|
| `Vec2.new(x, y)` | A new vector. |
| `x`, `y` | The components, with setters. |
| `Vec2.zero`, `Vec2.one` | (0, 0), (1, 1) |
| `Vec2.left`, `Vec2.right`, `Vec2.up`, `Vec2.down` | Unit vectors. `up` is (0, 1). |
| `Vec2.positiveInfinity`, `Vec2.negativeInfinity` | Both components infinite. |

## Vec4

A four-component vector. Colours are `Vec4`s: (r, g, b, a), usually from 0 to 1. It has components and constants only, no arithmetic.

| Member | Description |
|---|---|
| `Vec4.new(x, y, z, w)` | A new vector. |
| `x`, `y`, `z`, `w` | The components, with setters. For a colour, x, y, z, w are r, g, b, a. |
| `Vec4.zero`, `Vec4.one` | (0, 0, 0, 0), (1, 1, 1, 1) |
| `Vec4.positiveInfinity`, `Vec4.negativeInfinity` | Every component infinite. |

```wren
meshRenderer.highlight = Vec4.new(1, 0.9, 0.5, 0.12)
```

## Vec4i

A four-component vector of integers.

| Member | Description |
|---|---|
| `Vec4i.new(x, y, z, w)` | A new vector. |
| `x`, `y`, `z`, `w` | The components, with setters. |

## Quat

A rotation, as a quaternion.

| Member | Description |
|---|---|
| `Quat.new(x, y, z, w)` | A quaternion from its components. `Quat.new(0, 0, 0, 1)` is no rotation. |
| `Quat.euler(x, y, z)` | A rotation from Euler angles in degrees. |
| `eulerAngles` | This rotation as Euler angles in degrees, a `Vec3`. |
| `x`, `y`, `z`, `w` | The components, with setters. Leave them alone unless you know quaternions well. |
| `q * r` | Combines two rotations (also `q.mulQuat(r)`). |
| `q * v` | Rotates a `Vec3` (also `q.mulVec3(v)`). |
| `Quat.identity` | Returns `Vec4.new(0, 0, 0, 1)`. It's a `Vec4`, not a `Quat`, so use `Quat.new(0, 0, 0, 1)` for a rotation you'll combine with others. |

```wren
transform.rotation = Quat.euler(0, _spin, 0) * Quat.euler(90, 0, 0)
var forward = transform.rotation * Vec3.forward
```

## Mat4

A 4x4 transformation matrix.

| Member | Description |
|---|---|
| `Mat4.new(x, y, z, w)` | A matrix from four `Vec4`s. |
| `Mat4.identity` | The identity matrix. |
| `Mat4.zero` | All zeros. |
| `Mat4.trs(pos, rot, scl)` | A matrix that scales by `scl` (`Vec3`), rotates by `rot` (`Quat`), then moves to `pos` (`Vec3`). |
| `Mat4.lookAt(eye, center, up)` | A view matrix looking from `eye` at `center`. |
| `Mat4.perspective(fov, aspect, zNear, zFar)` | A perspective projection; `fov` in degrees. |
| `Mat4.ortho(left, right, bottom, top, zNear, zFar)` | An orthographic projection. |
| `a * b` | Multiplies two matrices (also `a.mulMat4(b)`). |

`Transform.matrix` reads and writes an object's transform as a `Mat4`. Gilded Sin's chest swings its lid this way:

```wren
var hinge = Mat4.trs(_hinge, Quat.euler(angle, 0, 0), Vec3.one)
var unHinge = Mat4.trs(-_hinge, Quat.euler(0, 0, 0), Vec3.one)
_lid.transform.matrix = transform.matrix * _toChest * hinge * unHinge
```

`Mat4` has no components to read from script, and its `toString` doesn't work, so don't print one.
