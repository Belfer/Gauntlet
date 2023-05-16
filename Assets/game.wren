import "random" for Random
import "core" for Timer, Time, File
import "math" for Vec3
import "ecs" for Entity
import "graphics" for ShaderResource, TextureResource, ModelResource, Primitive, Graphics

class Game {
    static config() {
        /*Data.setString("Title", "xs - hello", Data.system)
        Data.setNumber("Width", 640, Data.system)
        Data.setNumber("Height", 360, Data.system)
        Data.setNumber("Multiplier", 1, Data.system)
        Data.setBool("Fullscreen", false, Data.system)*/
    }

    static init() {
        __rng = Random.new()

        var w = 800//Data.getNumber("Width", Data.system)
        var h = 600//Data.getNumber("Height", Data.system)
        __proj = makeProj(60, w / h, 0.1, 1000)

        //__mousePos = [Input.getMouseX(), Input.getMouseY()]
        __camPos = [0, 0, 20]
        __camRot = [0, 0, 0]

        __shader = Graphics.loadShader(ShaderResource.new("[game]/Shaders/Debug.shader"))
        __model = Graphics.loadModel(ModelResource.new("[game]/Models/Primitives/Cube.glb"))

        __transforms = []
        var size = 10
        for (z in 0..size) {
            for (y in 0..size) {
                for (x in 0..size) {
                    var p = [(x - size * 0.5) * 2, (y - size * 0.5) * 2, (z - size * 0.5) * 2]
                    var r = [__rng.float() * 360, __rng.float() * 360, __rng.float() * 360]
                    var s = mul([1, 1, 1], __rng.float())
                    __transforms.add(makeTrx(p, r, s))
                }
            }
        }

        Graphics.batchBegin()
        for (trx in __transforms) {
            Graphics.batchInstance(trx, [1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0])
        }
        Graphics.batchDraw(__model, __transforms.count)
        Graphics.batchEnd()
    }

    static update() {
        /*var dx = __mousePos[0] - Input.getMouseX()
        var dy = __mousePos[1] - Input.getMouseY()
        __mousePos = Input.getMousePosition()

        if (Input.getMouseButton(Input.mouseButtonLeft)) {
            var s = Data.getNumber("Camera Look Speed")
            __camRot = add(__camRot, [dy * dt * s, -dx * dt * s, 0])
        }

        if (Input.getMouseButton(Input.mouseButtonRight)) {
            var s = Data.getNumber("Camera Move Speed")
            __camPos = add(__camPos, [dx * dt * s, dy * dt * s, 0])
        }

        if (Input.getMouseButton(Input.mouseButtonMiddle)) {
            var s = Data.getNumber("Camera Zoom Speed")
            __camPos = add(__camPos, [0, 0, dy * dt * s])
        }
        
        var move = [Input.getAxis(0), 0, -Input.getAxis(1)]
        if (Input.getKey(Input.keyUp)) {
            move[2] = -1.0
        }
        if(Input.getKey(Input.keyDown)) {
            move[2] = 1.0
        }
        if (Input.getKey(Input.keyRight)) {
            move[0] = 1.0
        }
        if (Input.getKey(Input.keyLeft)) {
            move[0] = -1.0
        }
        var lsq = dot(move, move)
        if (lsq > 1) {
            move = mul(move, 1 / lsq.sqrt)
        }
        var speed = Data.getNumber("Player Speed")
        var dz = Data.getNumber("Player Input Dead Zone")
        speed = lsq > dz ? speed : 0
        move = mul(move, speed)

        //move = rotate(move, __camRot)
        __camPos = add(__camPos, move)

        //__view = makeView(__camPos, [0, 0, 0], [0, 1, 0])*/
        __view = makeTrx(mul(__camPos, -1), mul(__camRot, -1), [1, 1, 1])
    }

    static render() {
        Graphics.drawBegin(__shader)
        Graphics.drawSetFloat16(0, __view)
        Graphics.drawSetFloat16(1, __proj)
        Graphics.drawSetFloat3(2, [1, 1, 1])
        Graphics.drawSetFloat3(3, [0.5, -2, -1])
        Graphics.drawEnd(Primitive.triangles)
    }

    // Math utilities

    static add(a, b) { [a[0] + b[0], a[1] + b[1], a[2] + b[2]] }
    static sub(a, b) { [a[0] - b[0], a[1] - b[1], a[2] - b[2]] }
    static mul(a, b) { [a[0] * b, a[1] * b, a[2] * b] }
    static div(a, b) { [a[0] / b, a[1] / b, a[2] / b] }

    static dot(a, b) { a[0] * b[0] + a[1] * b[1] + a[2] * b[2] }
    static cross(a, b) { [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]] }

    static norm(a) { mul(a, dot(a, a).sqrt) }

    static sin(a) { [a[0].sin, a[1].sin, a[2].sin] }
    static cos(a) { [a[0].cos, a[1].cos, a[2].cos] }

    static rad(a) { mul(a, 0.01745329251) }
    static deg(a) { mul(a, 57.2957795131) }

    // Make transform matrix from position, rotation (euler-degrees), and scale.
    static makeTrx(p, r, s) {

        r = rad(r)
        var cr = r.map { |n| n.cos }.toList
        var sr = r.map { |n| n.sin }.toList

        return [s[0] * ( cr[1] * cr[2]),    s[1] * (sr[0] * sr[1] * cr[2] - cr[0] * sr[2]),     s[2] * (cr[0] * sr[1] * cr[2] + sr[0] * sr[2]),     0,
                s[0] * ( cr[1] * sr[2]),    s[1] * (sr[0] * sr[1] * sr[2] + cr[0] * cr[2]),     s[2] * (cr[0] * sr[1] * sr[2] - sr[0] * cr[2]),     0,
                s[0] * (-sr[1]),            s[1] * (sr[0] * cr[1]),                             s[2] * (cr[0] * cr[1]),                             0,
                p[0],                       p[1],                                               p[2],                                               1]
    }

    // Make view matrix from the camera position, view target, and up vector.
    static makeView(p, t, u) {

        var z = norm(sub(t, p))
        var x = norm(cross(z, u))
        var y = cross(x, z)
        z = mul(z, -1)

        var dx = -dot(x, p)
        var dy = -dot(y, p)
        var dz = -dot(z, p)

        return [x[0],       x[1],       x[2],       dx,
                y[0],       y[1],       y[2],       dy,
                z[0],       z[1],       z[2],       dz,
                0,          0,          0,          1]
    }

    // Make projection matrix from field of view (y-degrees), aspect ratio, near plane (z), and far plane (z).
    static makeProj(fy, a, nz, fz) {

        var ys = 1 / (fy * 0.5 * 3.1416 / 180).tan
        var xs = ys / a
        var nf = 1 / (nz - fz)
        var z = -1

        return [xs,     0,      0,                  0,
                0,      ys,     0,                  0,
                0,      0,      (fz + nz) * nf,     z,
                0,      0,      2 * fz * nz * nf,   0]
    }

    static trans(m) {
        [m[0], m[4],  m[8], m[12],
         m[1], m[5],  m[9], m[13],
         m[2], m[6], m[10], m[14],
         m[3], m[7], m[11], m[15]]
    }
}