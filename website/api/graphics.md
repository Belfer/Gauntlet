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

<!-- api UI -->

```wren
UI.rect(x, y, w, h, Vec4.new(0.03, 0.02, 0.04, 0.72))
UI.text("HEALTH", x + 14, y + 8, 18, Vec4.new(0.95, 0.85, 0.7, 0.9), 0)

var p = UI.worldToScreen(enemy.transform.position + Vec3.up * 2)
if (p.z > 0) UI.rect(p.x - 20, p.y, 40, 4, Vec4.new(0.8, 0.1, 0.1, 1))
```

## Particles

Particles simulated on the CPU. `play` and `playAlong` fire a particle effect (a `.particles` asset made in the editor) once, somewhere in the world; for an effect that stays on an object, such as a torch's flame, give the object a [`ParticleSystem`](framework.md#particlesystem) instead. `emit` is the quick way, with no asset: soft, camera-facing dots. Additive dots glow; the others are alpha blended, so they can be dark (smoke). All members are static. See [Particles](../../guides/particles.md).

<!-- api Particles -->

```wren
// Sparks off a hit, along the hit's normal
Particles.playAlong("[assets]/Effects/Sparks.particles", hitPoint, normal)

// The same without an asset
Particles.emit(pos, dir * 3, 2.5, 16, Vec4.new(1, 0.85, 0.45, 1), Vec4.new(1, 0.25, 0, 0), 0.07, 0.35, -9, true)
```

At most 4096 of `emit`'s dots are alive at once. Effects have their own limit per emitter, its **Max particles**.

## Graphics

All members are static.

<!-- api Graphics -->

## Material

A shader plus values for the properties it declares with `#pragma property` lines. Use one in a render pipeline for a full-screen pass or to draw renderers with; to change a property on one object, use `MeshRenderer.setFloat` and the others in the [framework module](framework.md#meshrenderer).

<!-- api Material -->

```wren
_blur = Material.new("[assets]/Shaders/Post/BloomBlur.shader")
_blur.setVector("Direction", Vec4.new(1, 0, 0, 0))
```

## RenderPipeline

The base class for a render pipeline. Extend it, then put the class's name in the project settings ("Render Pipeline"). The engine creates your class with `new()` once, and calls `render(context, camera)` for every camera, every frame, including the editor's Scene view. If no class has that name, or the pipeline fails, the engine uses its built-in one.

<!-- api RenderPipeline -->

## RenderContext

What a pipeline can do for the camera it's drawing. All members are static; the `context` argument of `render` is this class, so you can write `context.drawSky(material)`.

Render textures are numbers. `null` means the camera's own target. Scenes render into linear HDR, so a pipeline should end with a pass that tonemaps into the camera's target.

### Targets

<!-- api RenderContext: Targets -->

### Drawing

<!-- api RenderContext: Drawing -->

### Shadow steps

`drawShadows` is built from these steps, so a pipeline can run the shadow pass itself: pick which lights cast, skip faces, or use its own rules. The spatial work (finding lights, culling casters per face) runs in C++; a script only makes a few calls per light.

<!-- api RenderContext: Shadow steps -->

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

<!-- api RenderContext: Full-screen passes -->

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

The torch shadow atlas is bound for every blit and material shader, as it is for the lit shaders. A shader reads it by declaring the same uniforms as the lit shaders (`ShadowBuffer` and `ShadowMap` in `Shaders/Framework/Gauntlet.slang`):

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

<!-- api RenderQueue -->

## RenderCamera

The camera a pipeline is drawing. You get one as `render`'s second argument.

<!-- api RenderCamera -->

## Shader, Texture, Mesh

Resource classes. Nothing in the script API returns them yet. `Shader` has one member, `source`, the shader's text.

## Enumerations

These name graphics settings. Only `Graphics.getColorBufferFormat()` and `getDepthBufferFormat()` use one (`TextureFormat`).

<!-- api-values TextureFormat, GeomTopology, FaceCull, ShaderType, ClearFlags, ValueType, UsageFlags, BindFlags, CpuAccessFlags -->
