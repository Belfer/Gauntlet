import "random" for Random
import "core" for Time, Data, DataTarget
import "device" for GamepadButton, GamepadAxis, MouseButton, Key, Input
import "math" for Vec2, Vec3, Vec4, Quat, Mat4
import "ecs" for Entity
import "graphics" for Primitive, Graphics

class Game {
    static config() {
        //Data.setString("Title", "Guantlet", DataTarget.system)
        //Data.setInt("Width", 800, DataTarget.system)
        //Data.setInt("Height", 600, DataTarget.system)
        //Data.setBool("Fullscreen", false, DataTarget.system)
        //Data.setFloat("TestFloat", 0, DataTarget.system)
    }

    static init() {
        __rng = Random.new()

        var w = Data.getInt("Width", DataTarget.system)
        var h = Data.getInt("Height", DataTarget.system)
        __proj = Mat4.perspective(60, w / h, 0.1, 1000)

        __mousePos = Vec2.new(Input.getMouseX(), Input.getMouseY())
        __camPos = Vec3.new(0, 0, -50)
        __camRot = Vec3.new(0, 0, 0)

        __shader = Graphics.loadShader("[game]/Shaders/Debug.shader")
        __model = Graphics.loadModel("[game]/Models/Primitives/Cube.glb")

        __transforms = []
        var size = 10
        for (z in 0..size) {
            for (y in 0..size) {
                for (x in 0..size) {
                    var p = Vec3.new((x - size * 0.5) * 2, (y - size * 0.5) * 2, (z - size * 0.5) * 2)
                    var r = Vec3.new(__rng.float() * 360, __rng.float() * 360, __rng.float() * 360)
                    var s = Vec3.one * __rng.float()
                    __transforms.add(Mat4.trs(p, Quat.euler(r.x, r.y, r.z), s))
                }
            }
        }

        Graphics.batchBegin()
        for (trx in __transforms) {
            Graphics.batchInstance(trx, Mat4.new(Vec4.new(1, 1, 1, 1), Vec4.new(0, 0, 0, 0), Vec4.new(0, 0, 0, 0), Vec4.new(0, 0, 0, 0)))
        }
        Graphics.batchDraw(__model, __transforms.count)
        Graphics.batchEnd()
    }

    static update() {
        var mousePos = Vec2.new(Input.getMouseX(), Input.getMouseY())
        var dx = __mousePos.x - mousePos.x
        var dy = __mousePos.y - mousePos.y
        __mousePos = mousePos

        if (Input.getMouseButton(MouseButton.left)) {
            var s = 10//Data.getNumber("Camera Look Speed")
            __camRot = __camRot + Vec3.new(-dy, dx, 0) * s * Time.deltaTime
        }

        /*if (Input.getMouseButton(MouseButton.right)) {
            var s = 1//Data.getNumber("Camera Move Speed")
            __camPos = __camPos + Vec3.new(dx, dy, 0) * s * Time.deltaTime
        }

        if (Input.getMouseButton(MouseButton.middle)) {
            var s = 1//Data.getNumber("Camera Zoom Speed")
            __camPos = __camPos + Vec3.new(0, 0, dy) * s * Time.deltaTime
        }*/
        
        var move = Vec3.new(Input.getAxis(GamepadAxis.leftStickX), 0, -Input.getAxis(GamepadAxis.leftStickY))
        if (Input.getKey(Key.up)) {
            move.z = 1.0
        }
        if(Input.getKey(Key.down)) {
            move.z = -1.0
        }
        if (Input.getKey(Key.right)) {
            move.x = -1.0
        }
        if (Input.getKey(Key.left)) {
            move.x = 1.0
        }
        var lsq = move.sqrMagnitude
        if (lsq > 1) {
            Vec3.normalize(move)
        }
        var speed = 1//Data.getNumber("Player Speed")
        var dz = 0//Data.getNumber("Player Input Dead Zone")
        speed = lsq > dz ? speed : 0
        move = move * speed

        var rot = Quat.euler(__camRot.x, __camRot.y, __camRot.z)
        move = rot * move
        __camPos = __camPos + move
        __view = Mat4.lookAt(__camPos, __camPos + (rot * Vec3.forward), Vec3.up)

        //System.print("Pos: %(__camPos)")
        //System.print("Rot: %(__camRot)")
    }

    static render() {
        Graphics.drawBegin(__shader)
        Graphics.drawSetMat4(0, __view)
        Graphics.drawSetMat4(1, __proj)
        Graphics.drawSetVec3(2, Vec3.new(1, 1, 1))
        Graphics.drawSetVec3(3, Vec3.new(0.5, -2, -1))
        Graphics.drawEnd(Primitive.triangles)
    }
}