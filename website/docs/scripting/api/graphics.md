---
title: graphics module
sidebar_label: graphics
---

```wren
import "graphics" for UI, Particles, Graphics, Material, RenderPipeline, RenderContext, RenderQueue
```

The in-game UI, particles, debug lines, materials, and the classes for writing a render pipeline. For a walk-through of a pipeline and a shader, see [Writing a render pipeline](../../tutorials/render-pipeline.md).

## UI

A screen-space overlay for the HUD, health bars and menus, drawn over the game (not with the editor's ImGui). Submit rectangles and text every frame; nothing stays from one frame to the next. All members are static.

Coordinates are on a canvas that is always 720 units high, with (0, 0) at the top left. Its width follows the window's aspect ratio. Colours are `Vec4` (r, g, b, a).

| Method | Description |
|---|---|
| `UI.width` | The canvas width. |
| `UI.height` | The canvas height, 720. |
| `UI.rect(x, y, w, h, color)` | A filled rectangle. |
| `UI.text(text, x, y, size, color, align)` | Text with a soft drop shadow. `align` is 0 for left of `x`, 1 for centred on `x`, 2 for right of `x`. |
| `UI.textWidth(text, size)` | How wide `text` is at `size`. |
| `UI.iconFont(path, codepoints)` | Bakes the listed codepoints of a TrueType icon font (button prompts and the like) into the UI atlas and returns the font's number, or -1 if it can't be read. Calling it again with the same path adds glyphs. The atlas is rebuilt each time, so register icons at start-up. |
| `UI.icon(font, codepoint, x, y, size, color)` | One registered glyph, centred on `(x, y)` and `size` tall. |
| `UI.worldToScreen(position)` | Projects a world position with the game camera onto the canvas. Returns a `Vec3(x, y, w)`; `w` of 0 or less means the point is behind the camera. |

```wren
UI.rect(x, y, w, h, Vec4.new(0.03, 0.02, 0.04, 0.72))
UI.text("HEALTH", x + 14, y + 8, 18, Vec4.new(0.95, 0.85, 0.7, 0.9), 0)

var p = UI.worldToScreen(enemy.transform.position + Vec3.up * 2)
if (p.z > 0) UI.rect(p.x - 20, p.y, 40, 4, Vec4.new(0.8, 0.1, 0.1, 1))
```

## Particles

Soft, camera-facing particles simulated on the CPU. Additive particles glow; the others are alpha blended, so they can be dark (smoke). All members are static.

| Method | Description |
|---|---|
| `Particles.emit(position, velocity, spread, count, color, colorEnd, size, life, gravity, additive)` | Spawns `count` particles at `position` (`Vec3`). Each moves at `velocity` (`Vec3`) plus a random offset of up to `spread` in every direction. Colour and alpha fade from `color` to `colorEnd` (`Vec4`), and size shrinks to half over `life` seconds. `gravity` is in m/s², negative pulls down. `additive` is a Bool. |
| `Particles.clear()` | Removes every particle. |

```wren
// Sparks
Particles.emit(pos, dir * 3, 2.5, 16, Vec4.new(1, 0.85, 0.45, 1), Vec4.new(1, 0.25, 0, 0), 0.07, 0.35, -9, true)
```

At most 4096 particles are alive at once.

## Graphics

All members are static.

| Method | Description |
|---|---|
| `Graphics.debugLine(a, b, color, lifespan)` | Draws a line from `a` to `b` (`Vec3`) for `lifespan` seconds. `color` is a packed 32-bit number, such as `0xFFFFFFFF` for white. Pipelines draw debug lines with `RenderContext.drawGizmos()`. |
| `Graphics.deviceName` | The GPU, as its driver names it, such as `"NVIDIA GeForce RTX 2070"` or `"virgl"`. The demo uses it to pick a quality preset on first launch. |
| `Graphics.getColorBufferFormat()` | The colour buffer's format, a `TextureFormat`. |
| `Graphics.getDepthBufferFormat()` | The depth buffer's format, a `TextureFormat`. |

## Material

A shader plus values for the properties it declares with `#pragma property` lines. Use one in a render pipeline for a full-screen pass or to draw renderers with; to change a property on one object, use `MeshRenderer.setFloat` and the others in the [framework module](framework.md#meshrenderer).

| Member | Description |
|---|---|
| `Material.new(shaderPath)` | A new material in memory for the shader at `shaderPath`, with the shader's default values. |
| `Material.load(path)` | Opens a `.material` asset. |
| `setFloat(name, value)` | Sets a float property. |
| `setColor(name, value)` | Sets a colour property, a `Vec4` (r, g, b, a). |
| `setVector(name, value)` | Sets a vector property, a `Vec4`. |
| `getFloat(name)` | Reads a float property. |
| `isValid` | `false` if the shader didn't load. |

```wren
_blur = Material.new("[assets]/Shaders/Post/BloomBlur.shader")
_blur.setVector("Direction", Vec4.new(1, 0, 0, 0))
```

## RenderPipeline

The base class for a render pipeline. Extend it, then put the class's name in the project settings ("Render Pipeline"). The engine creates your class with `new()` once, and calls `render(context, camera)` for every camera, every frame, including the editor's Scene view. If no class has that name, or the pipeline fails, the engine uses its built-in one.

| Member | Description |
|---|---|
| `construct new()` | Your pipeline needs a constructor with no arguments. Make materials here. |
| `render(context, camera)` | Draws one camera. `context` is the `RenderContext` class; `camera` is a `RenderCamera`. |

## RenderContext

What a pipeline can do for the camera it's drawing. All members are static; the `context` argument of `render` is this class, so you can write `context.drawSky()`.

Render textures are numbers. `null` means the camera's own target. Scenes render into linear HDR, so a pipeline should end with a pass that tonemaps into the camera's target.

### Targets

| Method | Description |
|---|---|
| `RenderContext.temporary(scale, hdr)` | A render texture for this camera only, `scale` times the camera's size (1 is full size, 0.5 half). `hdr` is a Bool. Returns its number. |
| `RenderContext.width(texture)` | A render texture's width. `null` for the camera's target. |
| `RenderContext.height(texture)` | A render texture's height. |
| `RenderContext.depth(texture)` | The depth buffer that drawing into `texture` uses, for `setGlobalTexture`. `null` for the camera's target. Full-size render textures share the camera's depth; smaller ones have their own of the same size, so a scene drawn at a lower render scale still has a depth buffer to read. Returns `null` when there is none to read: the game window's own depth can't be read, so draw the scene into a render texture first. |
| `RenderContext.setTarget(texture)` | Draws into `texture` from now on, and sets the viewport to it. |
| `RenderContext.clear(color, depth)` | Clears the target to `color` (`Vec4`), and its depth too if `depth` is `true`. |
| `RenderContext.clearBackground()` | Clears the target to the scene's background colour, and clears depth. |

### Drawing

| Method | Description |
|---|---|
| `RenderContext.drawShadows()` | Renders the torch shadow maps. Call it before drawing lit geometry. |
| `RenderContext.drawShadows(lights, faceSize, soft)` | The same, at a quality you choose: shadows for the `lights` nearest the camera (0 to 4; 0 turns them off), each cube face `faceSize` pixels square (128 to 1024), with soft or hard edges. The defaults are 4, 512 and `true`. Lower them for slower machines. |
| `RenderContext.setupCamera()` | Sets up the camera's view and projection for drawing the scene. |
| `RenderContext.drawRenderers(queue, layerMask, material)` | Draws the mesh renderers in `queue` (a `RenderQueue` value) whose `layers` share a bit with `layerMask`. `material` is `null` to draw each with its own material, or a `Material` to draw them all with. |
| `RenderContext.drawSky()` | Draws the sky. |
| `RenderContext.drawParticles()` | Draws the particles. |
| `RenderContext.drawGizmos()` | Draws debug lines. |

### Shadow steps

`drawShadows` is built from these steps, so a pipeline can run the shadow pass itself: pick which lights cast, skip faces, or use its own rules. The spatial work (finding lights, culling casters per face) runs in C++; a script only makes a few calls per light.

| Method | Description |
|---|---|
| `RenderContext.viewPosition` | The camera's position, a `Vec3`. |
| `RenderContext.beginShadows(faceSize)` | Sizes the shadow atlas to `faceSize` pixels per cube face (128 to 1024), binds it and clears it. Call it every frame, even with no casters, so last frame's shadows are gone. |
| `RenderContext.shadowCasters(position, count)` | The `count` lights (at most 4) nearest `position` that cast shadows, as a flat list `[light, strength, light, strength, ...]`. `strength` fades a light's shadow out as it leaves the set, so shadows don't pop. |
| `RenderContext.setShadowCaster(slot, light, strength)` | Makes `light` the caster in atlas row `slot` (0 to 3), and finds the renderers in its range. |
| `RenderContext.drawShadowFace(slot, face)` | Draws one cube face (0 to 5: +X, -X, +Y, -Y, +Z, -Z) of the light in `slot`, culling renderers outside that face. |
| `RenderContext.endShadows(soft)` | Sends the casters to the lit shaders, with soft or hard edges, and rebinds the last target. |

```wren
drawShadows(context) {
    context.beginShadows(512)
    var casters = context.shadowCasters(context.viewPosition, 2)
    var slot = 0
    while (slot * 2 < casters.count) {
        context.setShadowCaster(slot, casters[slot * 2], casters[slot * 2 + 1])
        for (face in 0...6) context.drawShadowFace(slot, face)
        slot = slot + 1
    }
    context.endShadows(true)
}
```

### Full-screen passes

| Method | Description |
|---|---|
| `RenderContext.setGlobalTexture(name, texture)` | Makes a render texture, or a depth buffer from `depth`, available to blit shaders under `name`. A shader samples it by declaring `#pragma property <name> texture black`. |
| `RenderContext.blit(source, target, material)` | Draws a full-screen pass with `material` into `target`. The shader samples `source` as `Source`. Does nothing if `material` is `null`. A blit draws without depth, so it can read the depth buffer of the target it draws into. |

#### Reading depth

A depth buffer is sampled without filtering. `.r` holds the stored depth, from 0 at the near plane to 1 at the far plane; where nothing was drawn, it is 1. To turn it into the distance from the camera, use the projection matrix from `ConstantBuffer`:

```glsl
float Distance(vec2 uv)
{
    float d = texture(SceneDepth, uv).r;
    return ProjMtx[3][2] / (d * 2.0 - 1.0 + ProjMtx[2][2]);
}
```

Read it before anything clears that depth (`clear(color, true)` or `clearBackground()` on a texture that shares it). Gilded Sin's ambient occlusion (`Shaders/Post/Ssao.shader`) reads the scene's depth this way and rebuilds normals from it.

#### Reading the shadow atlas

The torch shadow atlas is bound for every blit and material shader, as it is for the lit shaders. A shader reads it by declaring the same uniforms as `Shaders/Include/Lighting.glsl`:

```glsl
layout (std140) uniform ShadowBuffer
{
    mat4 ShadowMtx[4 * 6];
    vec4 ShadowParams; // x: far distance, yz: atlas texel size, w: 1 soft, 0 hard
};
uniform sampler2DShadow ShadowMap;
```

Each light that casts has a row of six cube faces (+X, -X, +Y, -Y, +Z, -Z), and each texel stores the distance to the light divided by `ShadowParams.x`. The atlas is a depth-comparison texture, so sample it with `texture(ShadowMap, vec3(uv, distance / far))`. That returns how lit the point is (0 to 1), not the stored distance. It holds this frame's shadows once `drawShadows` or `endShadows` has run.

## RenderQueue

Which renderers `drawRenderers` draws. A shader is in the translucent queue when it blends (`#pragma blend`), unless it says otherwise with `#pragma queue`.

| Member | Value | Description |
|---|---|---|
| `RenderQueue.all` | 0 | Every renderer. |
| `RenderQueue.geometry` | 1 | Opaque materials. |
| `RenderQueue.translucent` | 2 | Blended materials, drawn after the sky. |

## RenderCamera

The camera a pipeline is drawing. You get one as `render`'s second argument.

| Member | Description |
|---|---|
| `width` | The camera's width in pixels. |
| `height` | The camera's height in pixels. |
| `position` | The camera's position, a `Vec3`. |
| `isSceneView` | Whether this is the editor's Scene view, not the game. |

## Shader, Texture, Mesh

Resource classes. Nothing in the script API returns them yet. `Shader` has one member, `source`, the shader's text.

## Enumerations

These name graphics settings. Only `Graphics.getColorBufferFormat()` and `getDepthBufferFormat()` use one (`TextureFormat`).

| Class | Values |
|---|---|
| `TextureFormat` | `unknown`, `rgba8_unorm` |
| `GeomTopology` | `undefined`, `points`, `lines`, `triangles` |
| `FaceCull` | `none`, `cw`, `ccw` |
| `ShaderType` | `none`, `vertex`, `pixel`, `geometry`, `compute` |
| `ClearFlags` | `none`, `depth`, `stencil` |
| `ValueType` | `undefined`, `int8`, `int16`, `int32`, `uint8`, `uint16`, `uint32`, `float16`, `float32` |
| `UsageFlags` | `immutable`, `default`, `dynamic` |
| `BindFlags` | `vertex`, `index`, `uniform` |
| `CpuAccessFlags` | `none`, `read`, `write` |
