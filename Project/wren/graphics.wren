foreign class Shader {
    construct new() { }
}

foreign class Texture2D {
    construct new() { }
}

foreign class Cubemap {
    construct new() { }
}

foreign class Mesh {
    construct new() { }
}

foreign class Primitive {
    construct new(i) { }
    static none { Primitive.new(0) }
    static points { Primitive.new(1) }
    static lines { Primitive.new(2) }
    static triangles { Primitive.new(3) }
}

class Graphics {
    foreign static createShader(shader)
    foreign static createTexture2D(texture)
    foreign static createCubemap(cubemap)
    foreign static createMesh(mesh)

    foreign static batchBegin()
    foreign static batchInstance(model, material)
    foreign static batchDraw(modelId, count)
    foreign static batchEnd()

    foreign static drawBegin(shaderId)
    foreign static drawSetFloat(loc, v)
    foreign static drawSetVec2(loc, v)
    foreign static drawSetVec3(loc, v)
    foreign static drawSetVec4(loc, v)
    foreign static drawSetMat4(loc, v)
    foreign static drawBindTexture(loc, i, id)
    foreign static drawBindCubemap(loc, i, id)
    foreign static drawEnd(primitive)

    foreign static convoluteEnvMap(shaderId, cubemapId, resolution)
    foreign static prefilterEnvMap(shaderId, cubemapId, resolution)
    foreign static genBrdfLut(shaderId, resolution)

    foreign static drawScreen(shaderId, textureId)
    foreign static drawSkybox(shaderId, cubemapId, view, proj)
}