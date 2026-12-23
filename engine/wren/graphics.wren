foreign class TextureFormat {
    construct new(i) {}
    
    foreign static unknown
    foreign static rgba8_unorm
}

foreign class GeomTopology {
    construct new(i) {}
    
    foreign static undefined
    foreign static points
    foreign static lines
    foreign static triangles
}

foreign class FaceCull {
    construct new(i) {}
    
    foreign static none
    foreign static cw
    foreign static ccw
}

foreign class ShaderType {
    construct new(i) {}
    
    foreign static none
    foreign static vertex
    foreign static pixel
    foreign static geometry
    foreign static compute
}

foreign class ClearFlags {
    construct new(i) {}
    
    foreign static none
    foreign static depth
    foreign static stencil
}

foreign class ValueType {
    construct new(i) {}
    
    foreign static undefined
    foreign static int8
    foreign static int16
    foreign static int32
    foreign static uint8
    foreign static uint16
    foreign static uint32
    foreign static float16
    foreign static float32
}

foreign class UsageFlags {
    construct new(i) {}
    
    foreign static immutable
    foreign static default
    foreign static dynamic
}

foreign class BindFlags {
    construct new(i) {}
    
    foreign static vertex
    foreign static index
    foreign static uniform
}

foreign class CpuAccessFlags {
    construct new(i) {}
    
    foreign static none
    foreign static read
    foreign static write
}

class Graphics {
    foreign static deviceName                  // the GPU, as its driver names it
    foreign static getColorBufferFormat()
    foreign static getDepthBufferFormat()
    
    /*foreign static createCubemap(cubemap)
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
    foreign static drawSkybox(shaderId, cubemapId, view, proj)*/

    foreign static debugLine(a, b, color, lifespan)
}

// Screen-space UI on a 720 px high canvas (width follows the aspect ratio). Drawn over the game, not ImGui.
class UI {
    foreign static width
    foreign static height
    foreign static rect(x, y, w, h, color)
    foreign static text(text, x, y, size, color, align) // align: 0 left, 1 centre, 2 right
    foreign static textWidth(text, size)
    // Icon fonts (button prompts and the like): bakes these codepoints of a .ttf into the UI
    // atlas and returns the font's number for icon(). Register icons at start-up.
    foreign static iconFont(path, codepoints)
    // One registered glyph, centred on (x, y), size units tall.
    foreign static icon(font, codepoint, x, y, size, color)
    foreign static worldToScreen(position)              // Vec3(x, y, w), w <= 0 means behind the camera
}

class Particles {
    foreign static emit(position, velocity, spread, count, color, colorEnd, size, life, gravity, additive)
    foreign static clear()
}

foreign class Shader {
    construct new() { }

    foreign source
}

foreign class Texture {
    construct new() { }
}

// A material: a shader plus values for the properties it declares with "#pragma property".
// Material.new(shaderPath) makes one in memory; Material.load(path) opens a .material asset.
foreign class Material {
    construct new(shaderPath) {}
    foreign static load(path)

    foreign setFloat(name, value)
    foreign setColor(name, value)                       // Vec4 rgba
    foreign setVector(name, value)                      // Vec4
    foreign getFloat(name)
    foreign isValid                                     // false if the shader didn't load
}

// Which renderers RenderContext.drawRenderers draws.
class RenderQueue {
    static all { 0 }
    static geometry { 1 }                               // opaque materials
    static translucent { 2 }                            // blended materials, drawn after the sky
}

// The camera a pipeline is rendering.
foreign class RenderCamera {
    foreign width
    foreign height
    foreign position
    foreign isSceneView                                 // the editor's scene view
    foreign isPreview                                   // an Asset Editor preview: one asset, no scene
}

// What a render pipeline can do for one camera. Render textures are numbers; null is the camera's target.
// Scenes render into linear HDR, so a pipeline ends with a pass that tonemaps into the camera's target.
class RenderContext {
    foreign static temporary(scale, hdr)                // a render texture for this camera only
    foreign static width(texture)
    foreign static height(texture)
    foreign static depth(texture)                       // the depth buffer drawing into texture uses (null: the camera's), for setGlobalTexture; null if it can't be read
    foreign static setTarget(texture)                   // also sets the viewport
    foreign static clear(color, depth)
    foreign static clearBackground()                    // the scene's background colour, and depth

    foreign static drawShadows()                        // torch shadow maps; call before drawing lit geometry
    foreign static drawShadows(lights, faceSize, soft)  // the same, for the nearest lights (0 to 4; 0: none), faces 128 to 1024 px, soft or hard edges
    // The shadow pass step by step, for pipelines that pick their own casters:
    //   context.beginShadows(512)
    //   var casters = context.shadowCasters(context.viewPosition, 2) // [light, strength, light, strength...]
    //   for (slot in 0...casters.count / 2) {
    //       context.setShadowCaster(slot, casters[slot * 2], casters[slot * 2 + 1])
    //       for (face in 0...6) context.drawShadowFace(slot, face)
    //   }
    //   context.endShadows(true)
    // Finding the lights and culling what each face draws happen in the engine.
    foreign static viewPosition                         // the camera's position
    foreign static beginShadows(faceSize)               // binds and clears the shadow atlas
    foreign static shadowCasters(position, count)       // the nearest lights (at most 4) and how strongly each casts
    foreign static setShadowCaster(slot, light, strength) // the light that casts into atlas row slot (0 to 3)
    foreign static drawShadowFace(slot, face)           // one cube face (0 to 5: +X -X +Y -Y +Z -Z)
    foreign static endShadows(soft)                     // sends the casters to the lit shaders; rebinds the last target
    foreign static setupCamera()
    foreign static drawRenderers(queue, layerMask, material) // material: null, or one to draw them all with
    foreign static drawSky()
    foreign static drawParticles()
    foreign static drawGizmos()                         // debug lines

    foreign static setGlobalTexture(name, texture)      // sampled by name in blit shaders: a render texture, or a depth buffer from depth()
    foreign static blit(source, target, material)       // fullscreen pass; the shader samples "Source"
}

// Extend this to write a render pipeline, and name the class in the game settings ("Render Pipeline").
// The engine creates it with new() and calls render(context, camera) for every camera, each frame.
class RenderPipeline {
    construct new() {}
    render(context, camera) {}
}

foreign class Mesh {
    construct new() { }
}