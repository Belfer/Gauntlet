foreign class ShaderResource {
    construct new(filename) { }
    foreign filename
    //foreign hash
    foreign isValid
    foreign isLoaded
    //foreign data
    foreign load()
    foreign unload()
}

foreign class TextureResource {
    construct new(filename) { }
    foreign filename
    //foreign hash
    foreign isValid
    foreign isLoaded
    //foreign data
    foreign load()
    foreign unload()
}

foreign class ModelResource {
    construct new(filename) { }
    foreign filename
    //foreign hash
    foreign isValid
    foreign isLoaded
    //foreign data
    foreign load()
    foreign unload()
}

foreign class Primitive {
    construct new(i) { }
    static none { Primitive.new(0) }
    static points { Primitive.new(1) }
    static lines { Primitive.new(2) }
    static triangles { Primitive.new(3) }
}

class Graphics {
    foreign static loadShader(res)
    foreign static loadTexture(res)
    foreign static loadModel(res)

    foreign static batchBegin()
    foreign static batchInstance(m, e)
    foreign static batchDraw(modelId, count)
    foreign static batchEnd()

    foreign static drawBegin(shaderId)
    foreign static drawSetFloat(i, v)
    foreign static drawSetVec2(i, v)
    foreign static drawSetVec3(i, v)
    foreign static drawSetVec4(i, v)
    foreign static drawSetMat4(i, v)
    foreign static drawEnd(primitive)
}