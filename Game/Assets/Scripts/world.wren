import "core" for Time, Data, DataTarget
import "device" for Screen, Input, GamepadButton, GamepadAxis, MouseButton, Key
import "math" for Vec2, Vec3, Vec4, Vec4i, Quat, Mat4
import "ecs" for Entity
import "graphics" for Primitive, Graphics

class World {
    static init() {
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

        Data.setInt("ModelShader", __modelShader)
        Data.setInt("ScreenShader", __screenShader)

        Data.setInt("SkyboxShader", __skyboxShader)
        Data.setInt("Skybox", __skybox)

        Data.setInt("IrrConvShader", __irrConvShader)
        Data.setInt("SkyboxIrrMap", __skyboxIrrMap)
        Data.setInt("PreFilterShader", __prefilterShader)
        Data.setInt("SkyboxPfMap", __skyboxPfMap)
        Data.setInt("BrdfShader", __brdfShader)
        Data.setInt("BrdfLut", __brdfLut)
    }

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
}