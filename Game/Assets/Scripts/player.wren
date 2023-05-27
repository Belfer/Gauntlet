import "random" for Random
import "core" for Time, Data, DataTarget
import "device" for Screen, Input, GamepadButton, GamepadAxis, MouseButton, Key
import "math" for Vec2, Vec3, Vec4, Vec4i, Quat, Mat4
import "ecs" for Entity
import "graphics" for Primitive, Graphics

class Player {
    construct new() {}

    start() {
        __rng = Random.new()

        _mousePos = Vec2.new(Input.getMouseX(), Input.getMouseY())
        _camPos = Vec3.new(0, 0, -50)
        _camRot = Vec3.new(0, 0, 0)

        _shader = Graphics.loadShader("[assets]/Shaders/Debug.shader")
        _models = []
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Arrow00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Axe00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Bow00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Knife00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Mace00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Shield00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Staff00.glb"))
        _models.add(Graphics.loadModel("[assets]/Models/Weapons/Sword00.glb"))

        _transforms = []
        var size = 16//Data.getSetInt("Size", 10)
        for (z in 0...size) {
            for (y in 0...size) {
                for (x in 0...size) {
                    var p = Vec3.new((x - size * 0.5) * 2, (y - size * 0.5) * 2, (z - size * 0.5) * 2)
                    var r = Vec3.new(__rng.float() * 360, __rng.float() * 360, __rng.float() * 360)
                    var s = Vec3.one * 10 * __rng.float()
                    _transforms.add(Mat4.trs(p, Quat.euler(r.x, r.y, r.z), s))
                }
            }
        }

        Graphics.batchBegin()
        var count = _transforms.count / _models.count
        var i = 0
        var texId = 0
        for (trx in _transforms) {
            Graphics.batchInstance(trx, Vec4.new(1, 1, 1, 1), Vec4.new(0.1, 0.9, 0.5, 0), Vec4i.new(texId, 0, 0, 0), Vec4i.new(0, 0, 0, 0))
            i = i + 1
            if (i >= count) {
                i = 0
                texId = texId + 1
            }
        }

        //var i = 0
        //for (trx in _transforms) {
        //    var texId = i % count
        //    i = i + 1
        //    Graphics.batchInstance(trx, Vec4.new(1, 1, 1, 1), Vec4.new(0.1, 0.9, 0.5, 0), Vec4i.new(texId, 0, 0, 0), Vec4i.new(0, 0, 0, 0))
        //}

        for (model in _models) {
            Graphics.batchDraw(model, count)
        }
        Graphics.batchEnd()

        System.print("object count = %(_transforms.count), model count = %(_models.count), count = %(count)")
    }

    update() {
        var mousePos = Vec2.new(Input.getMouseX(), Input.getMouseY())
        var dx = _mousePos.x - mousePos.x
        var dy = _mousePos.y - mousePos.y
        _mousePos = mousePos

        if (Input.getMouseButton(MouseButton.right)) {
            var s = Data.getSetFloat("Camera Look Speed", 0.5)
            _camRot = _camRot + Vec3.new(-dy, dx, 0) * s
        }
        
        var move = Vec3.new(Input.getAxis(GamepadAxis.leftStickX), 0, -Input.getAxis(GamepadAxis.leftStickY))
        if (Input.getKey(Key.w)) {
            move.z = 1.0
        }
        if(Input.getKey(Key.s)) {
            move.z = -1.0
        }
        if (Input.getKey(Key.q)) {
            move.y = -1.0
        }
        if(Input.getKey(Key.e)) {
            move.y = 1.0
        }
        if (Input.getKey(Key.d)) {
            move.x = -1.0
        }
        if (Input.getKey(Key.a)) {
            move.x = 1.0
        }
        var lsq = move.sqrMagnitude
        if (lsq > 1) {
            Vec3.normalize(move)
        }
        var speed = Data.getSetFloat("Player Speed", 50)
        var dz = Data.getSetFloat("Player Input Dead Zone", 0.1)
        speed = lsq > dz ? speed : 0
        move = move * speed * Time.deltaTime

        var rot = Quat.euler(_camRot.x, _camRot.y, _camRot.z)
        move = rot * move
        _camPos = _camPos + move
        _view = Mat4.lookAt(_camPos, _camPos + (rot * Vec3.forward), Vec3.up)

        _proj = Mat4.perspective(60, Screen.width / Screen.height, 0.1, 1000)
    }

    render() {
        Graphics.drawBegin(_shader)
        Graphics.drawSetMat4(0, _view)
        Graphics.drawSetMat4(1, _proj)
        Graphics.drawSetVec3(2, Vec3.new(1, 1, 1))
        Graphics.drawSetVec3(3, Vec3.new(0.5, -2, 1))
        Graphics.drawEnd(Primitive.triangles)
    }
}