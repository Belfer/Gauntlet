import "core" for Time, Data, DataTarget
import "device" for Screen, Input, GamepadButton, GamepadAxis, MouseButton, Key
import "math" for Vec2, Vec3, Vec4, Vec4i, Quat, Mat4
import "ecs" for Entity
import "graphics" for Primitive, Graphics

class World {
    static init() {
        __mousePos = Vec2.new(Input.getMouseX(), Input.getMouseY())
        __camPos = Vec3.new(0, 0, -50)
        __camRot = Vec3.new(0, 0, 0)

        __modelShader = Graphics.loadShader("[assets]/Shaders/Model.shader")
        __screenShader = Graphics.loadShader("[assets]/Shaders/Screen.shader")

        __skyboxShader = Graphics.loadShader("[assets]/Shaders/Skybox.shader")
        __skybox = Graphics.loadCubemap([
            "[assets]/Skybox/right.jpg",
            "[assets]/Skybox/left.jpg",
            "[assets]/Skybox/top.jpg",
            "[assets]/Skybox/bottom.jpg",
            "[assets]/Skybox/front.jpg",
            "[assets]/Skybox/back.jpg"])

        __irrConvShader = Graphics.loadShader("[assets]/Shaders/IrrConv.shader")
        __skyboxIrrMap = Graphics.convoluteEnvMap(__irrConvShader, __skybox, 32)

        __prefilterShader = Graphics.loadShader("[assets]/Shaders/Prefilter.shader")
        __skyboxPfMap = Graphics.prefilterEnvMap(__prefilterShader, __skybox, 128)

        __brdfShader = Graphics.loadShader("[assets]/Shaders/Brdf.shader")
        __brdfLut = Graphics.genBrdfLut(__brdfShader, 512)
    }

    static camPos { __camPos }
    static camRot { __camRot }
    static camView { __camView }
    static camProj { __camProj }
    static camViewProj { __camViewProj }

    static modelShader { __modelShader }
    static screenShader { __screenShader }

    static skyboxShader { __skyboxShader }
    static skybox { __skybox }
    
    static irrConvShader { __irrConvShader }
    static skyboxIrrMap { __skyboxIrrMap }
    static prefilterShader { __prefilterShader }
    static skyboxPfMap { __skyboxPfMap }
    static brdfShader { __brdfShader }
    static brdfLut { __brdfLut }

    static update() {
        var mousePos = Vec2.new(Input.getMouseX(), Input.getMouseY())
        var dx = __mousePos.x - mousePos.x
        var dy = __mousePos.y - mousePos.y
        __mousePos = mousePos

        if (Input.getMouseButton(MouseButton.right)) {
            var s = Data.getSetFloat("Camera Look Speed", 0.5)
            __camRot = __camRot + Vec3.new(-dy, dx, 0) * s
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
        var speed = Data.getSetFloat("Camera Move Speed", 50)
        var dz = Data.getSetFloat("Camera Input Dead Zone", 0.1)
        speed = lsq > dz ? speed : 0
        move = move * speed * Time.deltaTime

        var rot = Quat.euler(__camRot.x, __camRot.y, __camRot.z)
        move = rot * move
        __camPos = __camPos + move
        __camView = Mat4.lookAt(__camPos, __camPos + (rot * Vec3.forward), Vec3.up)
        
        if (Screen.height > 0) {
            __camProj = Mat4.perspective(60, Screen.width / Screen.height, 0.1, 1000)
        }
        
        __camViewProj = __camProj * __camView
    }

    static render() {
        Graphics.drawSkybox(__skyboxShader, __skybox, __camView, __camProj)
    }
}