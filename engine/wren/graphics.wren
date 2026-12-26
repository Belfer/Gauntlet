/// @values
foreign class TextureFormat {
    construct new(i) {}
    
    foreign static unknown
    foreign static rgba8_unorm
}

/// @values
foreign class GeomTopology {
    construct new(i) {}
    
    foreign static undefined
    foreign static points
    foreign static lines
    foreign static triangles
}

/// @values
foreign class FaceCull {
    construct new(i) {}
    
    foreign static none
    foreign static cw
    foreign static ccw
}

/// @values
foreign class ShaderType {
    construct new(i) {}
    
    foreign static none
    foreign static vertex
    foreign static pixel
    foreign static geometry
    foreign static compute
}

/// @values
foreign class ClearFlags {
    construct new(i) {}
    
    foreign static none
    foreign static depth
    foreign static stencil
}

/// @values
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

/// @values
foreign class UsageFlags {
    construct new(i) {}
    
    foreign static immutable
    foreign static default
    foreign static dynamic
}

/// @values
foreign class BindFlags {
    construct new(i) {}
    
    foreign static vertex
    foreign static index
    foreign static uniform
}

/// @values
foreign class CpuAccessFlags {
    construct new(i) {}
    
    foreign static none
    foreign static read
    foreign static write
}

class Graphics {
    /// The GPU, as its driver names it, such as `"NVIDIA GeForce RTX 2070"` or `"virgl"`. The demo uses it to pick a quality preset on first launch.
    foreign static deviceName                  // the GPU, as its driver names it
    /// The colour buffer's format, a `TextureFormat`.
    foreign static getColorBufferFormat()
    /// The depth buffer's format, a `TextureFormat`.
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

    /// Draws a line from `a` to `b` (`Vec3`) for `lifespan` seconds. `color` is a packed 32-bit number, such as `0xFFFFFFFF` for white. Pipelines draw debug lines with `RenderContext.drawGizmos()`.
    foreign static debugLine(a, b, color, lifespan)
}

// Screen-space UI on a 720 px high canvas (width follows the aspect ratio). Drawn over the game, not ImGui.
class UI {
    /// The canvas width.
    foreign static width
    /// The canvas height, 720.
    foreign static height
    /// A filled rectangle.
    foreign static rect(x, y, w, h, color)
    /// Text with a soft drop shadow. `align` is 0 for left of `x`, 1 for centred on `x`, 2 for right of `x`.
    foreign static text(text, x, y, size, color, align) // align: 0 left, 1 centre, 2 right
    /// How wide `text` is at `size`.
    foreign static textWidth(text, size)
    // Icon fonts (button prompts and the like): bakes these codepoints of a .ttf into the UI
    // atlas and returns the font's number for icon(). Register icons at start-up.
    /// Bakes the listed codepoints of a TrueType icon font (button prompts and the like) into the UI atlas and returns the font's number, or -1 if it can't be read. Calling it again with the same path adds glyphs. The atlas is rebuilt each time, so register icons at start-up.
    foreign static iconFont(path, codepoints)
    // One registered glyph, centred on (x, y), size units tall.
    /// One registered glyph, centred on `(x, y)` and `size` tall.
    foreign static icon(font, codepoint, x, y, size, color)
    /// Projects a world position with the game camera onto the canvas. Returns a `Vec3(x, y, w)`; `w` of 0 or less means the point is behind the camera.
    foreign static worldToScreen(position)              // Vec3(x, y, w), w <= 0 means behind the camera
}

class Particles {
    /// Spawns `count` particles at `position` (`Vec3`). Each moves at `velocity` (`Vec3`) plus a random offset of up to `spread` in every direction. Colour and alpha fade from `color` to `colorEnd` (`Vec4`), and size shrinks to half over `life` seconds. `gravity` is in m/s², negative pulls down. `additive` is a Bool.
    foreign static emit(position, velocity, spread, count, color, colorEnd, size, life, gravity, additive)
    /// Plays a particle effect (a `.particles` path such as `"[assets]/Effects/Sparks.particles"`) once at `position` (`Vec3`); it goes when it's done. A looping effect plays one cycle.
    foreign static play(effect, position)
    /// The same, turned by `rotation` (`Quat`): a cone shoots along the rotated up axis.
    foreign static play(effect, position, rotation)
    /// The same, turned so the effect's up axis (the way a cone shoots) points along `direction` (`Vec3`): sparks off a hit.
    foreign static playAlong(effect, position, direction)
    /// Removes every particle: the ones `emit` made, the effects `play` started and every `ParticleSystem`'s.
    foreign static clear()
    /// How many particles are alive now, everywhere.
    foreign static liveCount
}

/// @internal
foreign class Shader {
    construct new() { }

    foreign source
}

/// @internal
foreign class Texture {
    construct new() { }
}

// A material: a shader plus values for the properties it declares with "#pragma property".
// Material.new(shaderPath) makes one in memory; Material.load(path) opens a .material asset.
foreign class Material {
    /// A new material in memory for the shader at `shaderPath`, with the shader's default values.
    construct new(shaderPath) {}
    /// Opens a `.material` asset.
    foreign static load(path)

    /// Sets a float property.
    foreign setFloat(name, value)
    /// Sets a colour property, a `Vec4` (r, g, b, a).
    foreign setColor(name, value)
    /// Sets a vector property, a `Vec4`.
    foreign setVector(name, value)
    /// Reads a float property.
    foreign getFloat(name)
    /// `false` if the shader didn't load.
    foreign isValid
}

// Which renderers RenderContext.drawRenderers draws.
class RenderQueue {
    /// Every renderer.
    static all { 0 }
    /// Opaque materials.
    static geometry { 1 }
    /// Blended materials, drawn after the sky.
    static translucent { 2 }
}

// The camera a pipeline is rendering.
foreign class RenderCamera {
    /// The camera's width in pixels.
    foreign width
    /// The camera's height in pixels.
    foreign height
    /// The camera's position, a `Vec3`.
    foreign position
    /// Whether this is the editor's Scene view, not the game.
    foreign isSceneView
    /// Whether this is an Asset Editor preview: one asset and a studio light rig, no scene.
    foreign isPreview
}

// What a render pipeline can do for one camera. Render textures are numbers; null is the camera's target.
// Scenes render into linear HDR, so a pipeline ends with a pass that tonemaps into the camera's target.
class RenderContext {
    //! Targets
    /// A render texture for this camera only, `scale` times the camera's size (1 is full size, 0.5 half). `hdr` is a Bool. Returns its number.
    foreign static temporary(scale, hdr)
    /// A render texture's width. `null` for the camera's target.
    foreign static width(texture)
    /// A render texture's height.
    foreign static height(texture)
    /// The depth buffer that drawing into `texture` uses, for `setGlobalTexture`. `null` for the camera's target. Full-size render textures share the camera's depth; smaller ones have their own of the same size, so a scene drawn at a lower render scale still has a depth buffer to read. Returns `null` when there is none to read: the game window's own depth can't be read, so draw the scene into a render texture first.
    foreign static depth(texture)
    /// True in the fixed-function preview (the `GAUNTLET_FIXED_FUNCTION` environment variable): every material draws as its shader's fallback, the way a GPU without shaders would draw it. A pipeline draws the plain path then: no HDR, sky, shadows or post effects.
    foreign static fixedFunction
    /// Draws into `texture` from now on, and sets the viewport to it.
    foreign static setTarget(texture)
    /// Clears the target to `color` (`Vec4`), and its depth too if `depth` is `true`.
    foreign static clear(color, depth)
    /// Clears the target to the project's **Background Color** setting, and clears depth.
    foreign static clearBackground()

    //! Drawing
    /// Renders the torch shadow maps. Call it before drawing lit geometry.
    foreign static drawShadows()
    /// The same, at a quality you choose: shadows for the `lights` nearest the camera (0 to 4; 0 turns them off), each cube face `faceSize` pixels square (128 to 1024), with soft or hard edges. The defaults are 4, 512 and `true`. Lower them for slower machines.
    foreign static drawShadows(lights, faceSize, soft)
    /// Sets up the camera's view and projection for drawing the scene.
    foreign static setupCamera()
    /// Draws the mesh renderers in `queue` (a `RenderQueue` value) whose `layers` share a bit with `layerMask`. `material` is `null` to draw each with its own material, or a `Material` to draw them all with.
    foreign static drawRenderers(queue, layerMask, material)
    /// Draws a sky with `material` (a `Material`) behind what is already drawn: its shader covers the screen from `gl_VertexID` at the far plane (`z` just under `w`), is tested against the scene's depth and doesn't write it. It can read the camera from `ConstantBuffer` (`inverse(ViewProjMtx)` gives each pixel's view direction). Call it after the opaque geometry.
    foreign static drawSky(material)
    /// Draws the particles.
    foreign static drawParticles()
    /// Draws debug lines.
    foreign static drawGizmos()

    //! Shadow steps
    // drawShadows() step by step, for pipelines that pick their own casters. Finding the lights
    // and culling what each face draws happen in the engine.
    /// The camera's position, a `Vec3`.
    foreign static viewPosition
    /// Sizes the shadow atlas to `faceSize` pixels per cube face (128 to 1024), binds it and clears it. Call it every frame, even with no casters, so last frame's shadows are gone.
    foreign static beginShadows(faceSize)
    /// The `count` lights (at most 4) nearest `position` that cast shadows, as a flat list `[light, strength, light, strength, ...]`. `strength` fades a light's shadow out as it leaves the set, so shadows don't pop.
    foreign static shadowCasters(position, count)
    /// Makes `light` the caster in atlas row `slot` (0 to 3), and finds the renderers in its range.
    foreign static setShadowCaster(slot, light, strength)
    /// Draws one cube face (0 to 5: +X, -X, +Y, -Y, +Z, -Z) of the light in `slot`, culling renderers outside that face.
    foreign static drawShadowFace(slot, face)
    /// Sends the casters to the lit shaders, with soft or hard edges, and rebinds the last target.
    foreign static endShadows(soft)

    //! Full-screen passes
    /// Makes a render texture, or a depth buffer from `depth`, available to blit shaders under `name`. A shader samples it by declaring `#pragma property <name> texture black`.
    foreign static setGlobalTexture(name, texture)
    /// Draws a full-screen pass with `material` into `target`. The shader samples `source` as `Source`. Does nothing if `material` is `null`. A blit draws without depth, so it can read the depth buffer of the target it draws into.
    foreign static blit(source, target, material)
}

// Extend this to write a render pipeline, and name the class in the game settings ("Render Pipeline").
// The engine creates it with new() and calls render(context, camera) for every camera, each frame.
class RenderPipeline {
    /// Your pipeline needs a constructor with no arguments, `construct new()`. Make materials here.
    construct new() {}
    /// Draws one camera. `context` is the `RenderContext` class; `camera` is a `RenderCamera`.
    render(context, camera) {}
}

/// @internal
foreign class Mesh {
    construct new() { }
}