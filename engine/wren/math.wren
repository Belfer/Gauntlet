import "random" for Random

class Math {
    /// 3.14159265359
    static pi { 3.14159265359 }
    /// Linear interpolation: `a` at `t` = 0, `b` at `t` = 1. Not clamped.
    static lerp(a, b, t) { (a * (1.0 - t)) + (b * t) }
    /// Frame-rate independent easing from `a` towards `b`; a bigger `lambda` is faster. Call it every frame with `Time.deltaTime`.
    static damp(a, b, lambda, dt) { lerp(a, b, 1.0 - (-lambda * dt).exp) }    
    /// The smaller of two numbers.
    static min(l, r) { l < r ? l : r }
    /// The larger of two numbers.
    static max(l, r) { l > r ? l : r }

    /// Where `v` lies between `a` and `b`, from 0 to 1, clamped.
    static invLerp(a, b, v) {
	    var  t = (v - a) / (b - a)
	    t = max(0.0, min(t, 1.0))
	    return t
    }

    /// Maps `v` from the range `iF`..`iT` to `oF`..`oT`, clamped.
    static remap(iF, iT, oF, oT, v) {
	    var t = invLerp(iF, iT, v)
	    return lerp(oF, oT, t)
    }

    /// Degrees to radians.
    static radians(deg) { deg / 180.0 * 3.14159265359 }
    /// Radians to degrees.
    static degrees(rad) { rad * 180.0 / 3.14159265359 }
    /// `x` modulo `m`, always positive for positive `m`.
    static mod(x, m)    { (x % m + m) % m }   
    /// `a`, kept between `f` and `t`.
    static clamp(a, f, t) { max(min(a, t), f) }
    /*static slerp(a,  b,  t) {
	    var CS = (1 - t) * (a.cos) + t * (b.cos)
	    var SN = (1 - t) * (a.sin) + t * (b.sin)
	    return Vec2.new(CS, SN).atan2
    }
    static sdamp(a, b, lambda, dt) { slerp(a, b, 1.0 - (-lambda * dt).exp) }    
    */
}

/*class Bits {
    static switchOnBitFlag(flags, bit) { flags | bit }
    static switchOffBitFlag(flags, bit) { flags & (~bit) }
    static checkBitFlag(flags, bit) { (flags & bit) == bit }
    static checkBitFlagOverlap(flag0, flag1) { (flag0 & flag1) != 0 }
}

class Color {
    construct new(r, g, b, a) {
        _r = r
        _g = g
        _b = b
        _a = a
    }
    construct new(r, g, b) {
        _r = r
        _g = g
        _b = b
        _a = 255
    }

    a { _a }
    r { _r }
    g { _g }
    b { _b }
    a=(v) { _a = v }
    r=(v) { _r = v }
    g=(v) { _g = v }
    b=(v) { _b = v }

    toNum { r << 24 | g << 16 | b << 8 | a }
    static fromNum(v) {
        var a = v & 0xFF
        var b = (v >> 8) & 0xFF
        var g = (v >> 16) & 0xFF
        var r = (v >> 24) & 0xFF
        return Color.new(r, g, b, a)
    }

    // Based on https://gist.github.com/983/e170a24ae8eba2cd174f
    static fromHsv(h, s, v) {
        var kx = 1.0
        var ky = 2.0 / 3.0
        var kz = 1.0 / 3.0
        var kw = 3.0

        var px = ((h + kx).fraction * 6.0 - kw).abs
        var py = ((h + ky).fraction * 6.0 - kw).abs
        var pz = ((h + kz).fraction * 6.0 - kw).abs

        var rr = v * Math.lerp(kx, Math.clamp(px - kx, 0.0, 1.0), s)
        var rg = v * Math.lerp(kx, Math.clamp(py - kx, 0.0, 1.0), s)
        var rb = v * Math.lerp(kx, Math.clamp(pz - kx, 0.0, 1.0), s)
        
        return Color.new(rr * 255, rg * 255, rb * 255)
    }

    static mix(a, b, t) {
        var cr = Math.lerp(a.r, b.r, t)
        var cg = Math.lerp(a.g, b.g, t)
        var cb = Math.lerp(a.b, b.b, t)
        var ca = Math.lerp(a.a, b.a, t)
        return Color.new(cr, cg, cg, ca)
    }

    toString { "[r:%(_r) g:%(_g) b:%(_b) a:%(_a)]" }
}

class Geom {
    
    // Based on https://stackoverflow.com/questions/1073336/circle-line-segment-collision-detection-algorithm        
    static distanceSegmentToPoint(a, b, c) {
        // Compute vectors AC and AB
        var ac = c - a
        var ab = b - a

        // Get point D by taking the projection of AC onto AB then adding the offset of A
        var d = Vec2.project(ac, ab) + a

        var ad = d - a
        // D might not be on AB so calculate k of D down AB (aka solve AD = k * AB)
        // We can use either component, but choose larger value to reduce the chance of dividing by zero
        var k = ab.x.abs > ab.y.abs ? ad.x / ab.x : ad.y / ab.y

        // Check if D is off either end of the line segment
        if (k <= 0.0) {
            return Vec2.distance(c,a)
        } else if (k >= 1.0) {
            return Vec2.distance(c, b)
        }

        return Vec2.distance(c, d)
    }
}*/

// Representation of 2D vectors and points.
foreign class Vec2 {
    /// A new vector.
    construct new(x, y) {}

    /// The components, with setters.
    foreign x
    foreign x=(v)
    foreign y
    foreign y=(v)

    //sqrMagnitude { x * x + y * y }
    //magnitude { sqrMagnitude.sqrt }
    //normalized { this / this.magnitude }

    //+(other) { Vec2.new(x + other.x, y + other.y) }
    //-{ Vec2.new(-x, -y)}
    //-(other) { this + -other }
    //*(v) { Vec2.new(x * v, y * v) }
    ////(v) { Vec2.new(x / v, y / v) }
    //==(other) { (other != null) && (x == other.x) && (y == other.y) }
    //!=(other) { !(this == other) }

    /// Unit vectors. `up` is (0, 1).
    static left { Vec2.new(-1, 0) }
    static right { Vec2.new(1, 0) }
    static up { Vec2.new(0, 1) }
    static down { Vec2.new(0, -1) }

    /// (1, 1) and (0, 0).
    static one { Vec2.new(1, 1) }
    static zero { Vec2.new(0, 0) }

    /// Both components infinite.
    static positiveInfinity { Vec2.new(Num.infinity, Num.infinity) }
    static negativeInfinity { Vec2.new(-Num.infinity, -Num.infinity) }

    //static dot(a, b) { a.x * b.x + a.y * b.y }
    //static distance(a, b) { (a - b).magnitude }
    //static normalize(v) { Vec2.new(v.x, v.y).normalized }
    //static scale(a, b) { Vec2.new(a.x * b.x, a.y * b.y) }
    //static min(a, b) { Vec2.new(a.x.min(b.x), a.y.min(b.y)) }
    //static max(a, b) { Vec2.new(a.x.max(b.x), a.y.max(b.y)) }

    toString { "[%(x), %(y)]" }
}

// Representation of 3D vectors and points.
foreign class Vec3 {
    //! Create

    /// A new vector.
    construct new(x, y, z) {}

    /// A new vector with `v`'s components.
    static copy(v) { Vec3.new(v.x, v.y, v.z) }

    /// A copy of this vector.
    copy { Vec3.new(x, y, z) }

    //! Components

    /// The components. Each has a setter: `v.y = 0`.
    foreign x
    foreign x=(v)
    foreign y
    foreign y=(v)
    foreign z
    foreign z=(v)

    /// Component 0, 1 or 2.
    foreign at(i)
    [i] { at(i) }

    /// Sets all three components.
    foreign set(x, y, z)

    //! Length

    /// The length.
    foreign magnitude

    /// The squared length. Cheaper; use it to compare distances.
    foreign sqrMagnitude

    /// This vector with a length of 1.
    foreign normalized

    /// `v` with a length of 1.
    foreign static normalize(v)

    //! Operators

    /// Adds two vectors.
    foreign +(rhs)

    /// Subtracts `b` from `a`.
    foreign -(rhs)

    /// The negated vector.
    - { negate }
    foreign negate

    /// Multiplies `a` by the number `b`.
    foreign *(rhs)

    /// Divides `a` by the number `b`.
    foreign /(rhs)

    //==(rhs) { (other != null) && (x == other.x) && (y == other.y) && (z == other.z) }
    //!=(rhs) { !(this == other) }

    //! Constants

    /// (0, 0, 0) and (1, 1, 1).
    static zero { Vec3.new(0, 0, 0) }
    static one { Vec3.new(1, 1, 1) }

    /// (-1, 0, 0) and (1, 0, 0).
    static left { Vec3.new(-1, 0, 0) }
    static right { Vec3.new(1, 0, 0) }

    /// (0, -1, 0) and (0, 1, 0).
    static down { Vec3.new(0, -1, 0) }
    static up { Vec3.new(0, 1, 0) }

    /// (0, 0, -1) and (0, 0, 1).
    static back { Vec3.new(0, 0, -1) }
    static forward { Vec3.new(0, 0, 1) }

    /// Every component infinite.
    static positiveInfinity { Vec3.new(Num.infinity, Num.infinity, Num.infinity) }
    static negativeInfinity { Vec3.new(-Num.infinity, -Num.infinity, -Num.infinity) }

    //! Static methods

    /// The dot product.
    foreign static dot(a, b)

    /// The cross product.
    foreign static cross(a, b)

    /// Linear interpolation between two vectors.
    foreign static lerp(a, b, t)

    //static distance(a, b) { (a - b).magnitude }
    //static scale(a, b) { Vec3.new(a.x * b.x, a.y * b.y, a.z * b.z) }
    //static min(a, b) { Vec3.new(a.x.min(b.x), a.y.min(b.y), a.z.min(b.z)) }
    //static max(a, b) { Vec3.new(a.x.max(b.x), a.y.max(b.y), a.z.max(b.z)) }

    toString { "[%(x), %(y), %(z)]" }
}

// Representation of four-dimensional vectors; colours are Vec4s (r, g, b, a).
foreign class Vec4 {
    /// A new vector.
    construct new(x, y, z, w) {}

    /// The components, with setters. For a colour, x, y, z, w are r, g, b, a.
    foreign x
    foreign x=(v)
    foreign y
    foreign y=(v)
    foreign z
    foreign z=(v)
    foreign w
    foreign w=(v)

    /// (0, 0, 0, 0) and (1, 1, 1, 1).
    static zero { Vec4.new(0, 0, 0, 0) }
    static one { Vec4.new(1, 1, 1, 1) }

    /// Every component infinite.
    static positiveInfinity { Vec4.new(Num.infinity, Num.infinity, Num.infinity, Num.infinity) }
    static negativeInfinity { Vec4.new(-Num.infinity, -Num.infinity, -Num.infinity, -Num.infinity) }

    toString { "[%(x), %(y), %(z), %(w)]" }
}

// A four-component vector of integers.
foreign class Vec4i {
    /// A new vector.
    construct new(x, y, z, w) {}

    /// The components, with setters.
    foreign x
    foreign x=(v)
    foreign y
    foreign y=(v)
    foreign z
    foreign z=(v)
    foreign w
    foreign w=(v)
}

// Quaternions are used to represent rotations.
foreign class Quat {
    /// A quaternion from its components. `Quat.new(0, 0, 0, 1)` is no rotation.
    construct new(x, y, z, w) {}

    /// A rotation from Euler angles in degrees: z around the z axis, x around the x axis, then y around the y axis.
    foreign static euler(x, y, z)

    /// This rotation as Euler angles in degrees, a `Vec3`.
    foreign eulerAngles

    /// The components, with setters. Leave them alone unless you know quaternions well.
    foreign x
    foreign x=(v)
    foreign y
    foreign y=(v)
    foreign z
    foreign z=(v)
    foreign w
    foreign w=(v)

    /// Combines two rotations (`a` and `b` both `Quat`s), or rotates a `Vec3` `b` by `a`.
    *(o) {
        if (o is Vec3) {
            return mulVec3(o)
        }
        return mulQuat(o)
    }
    foreign mulQuat(o)
    foreign mulVec3(o)

    /// Returns `Vec4.new(0, 0, 0, 1)`. It's a `Vec4`, not a `Quat`, so use `Quat.new(0, 0, 0, 1)` for a rotation you'll combine with others.
    static identity { Vec4.new(0, 0, 0, 1) }

    toString { "[%(x), %(y), %(z), %(w)]" }
}

// A standard 4x4 transformation matrix.
foreign class Mat4 {
    /// A matrix from four `Vec4`s.
    construct new(x, y, z, w) {}

    /// The identity matrix.
    static identity { Mat4.new(Vec4.new(1, 0, 0, 0), Vec4.new(0, 1, 0, 0), Vec4.new(0, 0, 1, 0), Vec4.new(0, 0, 0, 1)) }

    /// All zeros.
    static zero { Mat4.new(Vec4.new(0, 0, 0, 0), Vec4.new(0, 0, 0, 0), Vec4.new(0, 0, 0, 0), Vec4.new(0, 0, 0, 0)) }

    /// A matrix that scales by `scl` (`Vec3`), rotates by `rot` (`Quat`), then moves to `pos` (`Vec3`).
    foreign static trs(pos, rot, scl)

    /// A view matrix looking from `eye` at `center`.
    foreign static lookAt(eye, center, up)

    /// A perspective projection; `fov` in degrees.
    foreign static perspective(fov, aspect, zNear, zFar)

    /// An orthographic projection.
    foreign static ortho(left, right, bottom, top, zNear, zFar)

    /// Multiplies two matrices.
    *(o) {
        return mulMat4(o)
    }
    foreign mulMat4(o)

    //foreign determinant
    //foreign inverse
    //foreign transpose
    //foreign getColumn(i)
    //foreign multiplyPoint(p)
    //foreign multiplyVector(v)

    toString { "[%(x), %(y), %(z), %(w)]" }
}
