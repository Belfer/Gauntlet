---
title: Writing a render pipeline
sidebar_label: Render pipeline
---

In Gauntlet, the steps that draw a frame are a Wren class, in the spirit of Unity's scriptable render pipelines. In this tutorial you write one with a colour-grading pass, switch your project over to it, then write a glowing shader whose material you edit in the inspector and change from a script.

Use your own project for this, such as the one from [Your first project](first-project.md). It needs a scene with a camera, a light and some models. The Gilded Sin sample already has its own pipeline, `ForwardPipeline` in `assets/Scripts/render.wren`, which is worth reading once you've finished.

## How a frame is drawn

The engine reads the project setting **Render Pipeline**, the name of a Wren class that extends `RenderPipeline`. It creates that class once with `new()`, then calls its `render(context, camera)` for every camera, every frame. That includes the editor's Scene view.

If the setting is empty, if no class has that name, or if the pipeline fails, the engine draws with its built-in pipeline instead. A new project starts with the setting empty. The built-in pipeline does this, in Wren terms:

```wren
var hdr = context.temporary(1, true)
context.drawShadows()
context.setTarget(hdr)
context.clearBackground()
context.setupCamera()
context.drawRenderers(RenderQueue.geometry, 0xFFFFFFFF, null)
context.drawRenderers(RenderQueue.translucent, 0xFFFFFFFF, null)
context.drawParticles()
context.drawGizmos()
context.blit(hdr, null, tonemap)
```

`clearBackground()` clears to the project setting **Background Color**. The built-in pipeline draws no sky: what nothing covers stays that colour. A pipeline of your own can draw one with `context.drawSky(material)` after the opaque geometry (see [A sky](#a-sky)).

The scene is drawn into an HDR render texture, in linear colour. The last step, `blit`, runs a full-screen shader that tonemaps that texture into the camera's own target (`null`). Your pipeline has to end the same way, or the picture will look washed out and too bright.

## Write the grading shader

Shaders are plain text files with a `.shader` extension. One file holds both stages: the vertex shader between `#ifdef VERTEX` and `#endif`, the pixel shader between `#ifdef PIXEL` and `#endif`. `#pragma` lines tell the engine about the shader; `#pragma property` lines declare the values a material can set.

Create `assets/Shaders/Post/Grade.shader` in your project with your text editor (make the `Post` folder too):

```glsl
// Colour grading and tonemapping: the last pass of GradedPipeline.
#pragma property Source texture black
#pragma property Exposure float 1.3 range(0.2, 4)
#pragma property Saturation float 1 range(0, 2)
#pragma property Tint color (1, 1, 1, 1)

#ifdef VERTEX
out vec2 Frag_UV;

void main()
{
    // One triangle that covers the screen.
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    Frag_UV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
#endif

#ifdef PIXEL
in vec2 Frag_UV;
layout (location = 0) out vec4 Out_Color;

vec3 Tonemap(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }

void main()
{
    vec3 color = texture(Source, Frag_UV).rgb * Exposure * Tint.rgb;
    float grey = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = max(mix(vec3(grey), color, Saturation), 0.0);
    Out_Color = vec4(pow(Tonemap(color), vec3(1.0 / 2.2)), 1.0);
}
#endif
```

You don't declare `Source`, `Exposure`, `Saturation` or `Tint` yourself. The engine reads the `#pragma property` lines and adds the declarations before your code: a `sampler2D` for each texture, and a name for each value. `blit` binds the texture you pass it as `Source`.

The tonemap is the same curve the built-in pipeline uses, so with `Saturation` at 1 and a white `Tint` the picture looks as it did.

## Make a material for it

A material is a shader plus values for its properties. Saved as a `.material` asset, you can edit it in the inspector. Create `assets/Materials/Grade.material` with this text:

```json
{
    "material": {
        "shader": {
            "uuid": "",
            "path": "[assets]/Shaders/Post/Grade.shader"
        },
        "textures": [],
        "properties": []
    }
}
```

An empty `uuid` is fine: the shader is found by its path, and the editor writes its id when it saves the material. A shader's id comes from its file name, so moving it to another folder later doesn't break the pipeline.

An empty `properties` list means every property has the shader's default.

## Write the pipeline

Create `assets/Scripts/pipeline.wren`:

```wren
import "graphics" for RenderPipeline, RenderQueue, Material

// The project's render pipeline: the built-in steps, then a colour grade.
class GradedPipeline is RenderPipeline {
    construct new() {
        _grade = Material.load("[assets]/Materials/Grade.material")
    }

    render(context, camera) {
        var hdr = context.temporary(1, true)

        context.drawShadows()
        context.setTarget(hdr)
        context.clearBackground()
        context.setupCamera()
        context.drawRenderers(RenderQueue.geometry, 0xFFFFFFFF, null)
        context.drawRenderers(RenderQueue.translucent, 0xFFFFFFFF, null)
        context.drawParticles()
        context.drawGizmos()

        context.blit(hdr, null, _grade)
    }
}
```

Things to know:

- The class needs a `construct new()` with no arguments. Make materials there, not in `render`, which runs every frame for every camera.
- `context` is the `RenderContext` class, so its static methods read naturally: `context.drawParticles()`.
- Render textures are numbers. `context.temporary(scale, hdr)` gives you one for this camera only; `null` stands for the camera's own target.
- `drawRenderers(queue, layerMask, material)` draws the mesh renderers in a queue. `RenderQueue.geometry` is opaque materials and `RenderQueue.translucent` is blended ones, drawn after any sky. The mask is matched against each renderer's `layers`; `0xFFFFFFFF` takes them all. Passing a material instead of `null` draws them all with that material.
- Call `drawShadows()` before you draw lit geometry. `drawShadows(lights, faceSize, soft)` sets the quality: `drawShadows(1, 256, false)` is cheap, `drawShadows(0, 512, false)` turns shadows off. The demo's `ForwardPipeline` keeps these as settings its Settings menu changes. To run the shadow pass yourself (choose the casters, skip faces), use the [shadow steps](../scripting/api/graphics.md#shadow-steps): `beginShadows`, `shadowCasters`, `setShadowCaster`, `drawShadowFace` and `endShadows`; the demo's pipeline does.

Press **Ctrl + R** in the editor (or File > Reload scripts) to compile the new script. The Types panel (View > Types) lists `GradedPipeline` under RenderPipeline.

## Switch the project to it

1. Open the Settings panel with View > Settings.
2. Under **Project**, find **Render Pipeline**.
3. Type `GradedPipeline`, the class name.

The Scene view and the Game panel switch to your pipeline straight away; the console logs "Render pipeline: GradedPipeline". If you mistype the name, the console warns that no class extends `RenderPipeline` with that name, and the built-in pipeline carries on.

## Grade the picture in the inspector

Select `Materials/Grade.material` in the asset browser. The inspector shows the shader and one row per property: sliders for `Exposure` and `Saturation`, a colour picker for `Tint`, and a texture slot for `Source`, which you leave alone.

Drag `Saturation` towards 0 and the scene loses its colour in both views. Give `Tint` a little blue for a cold look. A property you've set shows its name in full; one still at the shader's default is greyed out, and the reset button puts it back. The material saves as you edit it.

The pipeline loaded this same asset by its path, so it draws with the values you set.

## A shader for objects

Now a shader for meshes: an unlit surface that glows and pulses. Create `assets/Shaders/Glow.shader`:

```glsl
// An unlit surface that glows and pulses.
#pragma property GlowColor color (1, 0.5, 0.1, 1)
#pragma property Brightness float 2 range(0, 10)
#pragma property Pulse float 0.5 range(0, 1)
#pragma property PulseSpeed float 3 range(0, 20)

#ifdef VERTEX
layout (location = 0) in vec3 Position;
layout (location = 1) in vec4 Color;
layout (location = 2) in vec3 Normal;
layout (location = 3) in vec3 Tangent;
layout (location = 4) in vec2 UV;

layout (std140) uniform ConstantBuffer
{
    mat4 ViewMtx;
    mat4 ProjMtx;
    mat4 ViewProjMtx;
    vec4 FrameParams; // x: time (s), y: viewport width, z: viewport height
};

layout (std140) uniform ModelBuffer
{
    mat4 WorldMtx;
    mat4 MeshMtx;
};

out float Frag_Time;

void main()
{
    vec4 WorldPosition = WorldMtx * MeshMtx * vec4(Position, 1.0);
    Frag_Time = FrameParams.x;
    gl_Position = ViewProjMtx * WorldPosition;
}
#endif

#ifdef PIXEL
layout (location = 0) out vec4 Out_Color;

in float Frag_Time;

void main()
{
    float wave = sin(Frag_Time * PulseSpeed) * 0.5 + 0.5;
    float strength = Brightness * mix(1.0, wave, Pulse);
    Out_Color = vec4(DisplayToHdr(GlowColor.rgb) * strength, 1.0);
}
#endif
```

`ConstantBuffer` and `ModelBuffer` are filled by the engine for every mesh; this shader uses the first members of each, as Gilded Sin's shield shader does. Objects that share a mesh and a material are drawn together in one instanced draw: the engine compiles a second vertex stage in which `ModelBuffer` is an array and `WorldMtx` and the rest read the object being drawn. That works when `ModelBuffer` is declared once, in the `VERTEX` part, with the engine's members in order (`WorldMtx`, `MeshMtx`, `LightIndices`, `ModelParams`, `ModelHighlight`, or the first few of them). Pass what the pixel stage needs through `out` variables, as here; a shader that declares `ModelBuffer` differently is simply drawn one object at a time. `DisplayToHdr` is a helper the engine adds to every shader: it turns a colour you picked into the linear HDR the scene renders in, so after the tonemap it looks as you picked it.

Make a material for it, `assets/Materials/Glow.material`:

```json
{
    "material": {
        "shader": {
            "storage": 1,
            "filename": "[assets]/Shaders/Glow.shader"
        },
        "textures": [],
        "properties": []
    }
}
```

Give it to an object: select one in the scene, and drag `Glow.material` from the asset browser onto the Material row of its **Mesh Renderer**. Then select `Glow.material` and change its colour and brightness in the inspector. Every object with this material changes together.

## Change it from a script

A material's values are shared by every object that uses it. To change one object only, a script sets the property on that object's `MeshRenderer`; the name is the one in the `#pragma property` line. This GameObject class makes an object flare up when the player presses Space:

```wren
import "core" for Time
import "device" for Input, Key
import "math" for Math, Vec4
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer

#!components(Transform, MeshFilter, MeshRenderer)
class Beacon is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
    }

    meshRenderer { _mr }

    start() {
        _flare = 0
    }

    update() {
        if (Input.getKeyOnce(Key.space)) _flare = 1
        _flare = Math.max(0, _flare - Time.deltaTime)

        meshRenderer.setFloat("Brightness", 2 + _flare * 8)
        meshRenderer.setColor("GlowColor", Vec4.new(1, 0.5 + _flare * 0.5, 0.1 + _flare * 0.9, 1))
    }
}
```

Place a Beacon (right-click in the asset browser, New GameObject > Beacon, then drag the asset into the scene), give it a mesh and `Glow.material` as before, and play.

The values a script sets on a renderer win over the material's until it clears them with `meshRenderer.clearProperty("Brightness")` or `meshRenderer.clearProperties()`. Gilded Sin does the same thing to dissolve dying skeletons (`meshRenderer.setFloat("Dissolve", amount)`) and to fade the Wizard's shield.

A pipeline can change its own materials too, with `Material.setFloat`, `setColor` and `setVector`. Gilded Sin's bloom sets the blur direction before each of its two passes:

```wren
_blur.setVector("Direction", Vec4.new(1, 0, 0, 0))
context.blit(half, across, _blur)
_blur.setVector("Direction", Vec4.new(0, 1, 0, 0))
context.blit(across, down, _blur)
```

## Shader comments

Every line the engine reads starts with `#pragma`. It removes them before compiling, and `#include "file.glsl"` puts a shared file's code in place (see [shaders](../guides/assets-and-materials.md#includes)).

| Comment | What it does |
|---|---|
| `#pragma property Name float 0.5` | A number. Add `range(0, 1)` at the end for a slider; without it you get a drag field. |
| `#pragma property Name color (1, 1, 1, 1)` | A colour, with a colour picker. Missing parts default to 1. |
| `#pragma property Name vector (0, 0, 1, 0)` | Four numbers. Missing parts default to 0. |
| `#pragma property Name texture white` | A texture slot; `white` or `black` is what it samples when no texture is set. |
| `#pragma blend alpha` or `#pragma blend additive` | The shader blends. Blended materials go in the translucent queue, don't write depth and don't cast shadows. |
| `#pragma cull none`, `back` or `front` | Which faces are culled. `back` by default. |
| `#pragma queue geometry` or `transparent` | Overrides the queue that `blend` picks. |
| `#pragma depthwrite on` or `off` | Overrides whether the shader writes depth. Blended shaders default to `off`. |

In the shader's code, a `float` property is a float, `color` and `vector` properties are `vec4`s, and a `texture` property is a `sampler2D`. A shader can have up to 16 properties besides its textures.

The editor loads a shader the first time something uses it. If you change a shader after that and the change doesn't show, restart the editor.

## A sky

The engine has no sky of its own. A pipeline draws one with `context.drawSky(material)` after the opaque geometry: the material's shader covers the screen behind everything already drawn (it is tested against the scene's depth and doesn't write it). Its vertex shader places one big triangle from `gl_VertexID`, just in front of the far plane, and works out each pixel's view direction from the camera in `ConstantBuffer`:

```glsl
#pragma property Horizon color (0.6, 0.7, 0.8, 1)
#pragma property Zenith color (0.2, 0.35, 0.7, 1)

layout (std140) uniform ConstantBuffer
{
    mat4 ViewMtx;
    mat4 ProjMtx;
    mat4 ViewProjMtx;
    vec4 FrameParams; // x: time (s), y: viewport width, z: viewport height
};

#ifdef VERTEX
out vec3 Frag_Dir;

void main()
{
    vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    gl_Position = vec4(pos, 0.99999, 1.0);
    vec4 far = inverse(ViewProjMtx) * vec4(pos, 1.0, 1.0);
    Frag_Dir = far.xyz / far.w - inverse(ViewMtx)[3].xyz;
}
#endif

#ifdef PIXEL
in vec3 Frag_Dir;
layout (location = 0) out vec4 Out_Color;

void main()
{
    float up = clamp(normalize(Frag_Dir).y, 0.0, 1.0);
    Out_Color = vec4(DisplayToHdr(mix(Horizon.rgb, Zenith.rgb, up)), 1.0);
}
#endif
```

Make the material in the pipeline's `construct new()` (`Material.new("Sky.shader")`: a shader is found by its file name) and call `context.drawSky(_sky)` between the geometry and translucent queues. `DisplayToHdr` turns a colour as you'd pick it into the HDR value that tonemaps back to it. Gilded Sin's night sky, with stars and a moon, is `demo/assets/Shaders/Sky.shader`.

## Going further

- Render textures can be smaller than the camera: Gilded Sin's bloom works at half and quarter size with `context.temporary(0.5, true)` and `context.temporary(0.25, true)`.
- `context.setGlobalTexture(name, texture)` lets a later `blit` shader sample a render texture by name. Declare it in that shader as a texture property with the same name.
- `context.depth(texture)` is the depth buffer the scene was drawn with, at whatever size `texture` is. Pass it to `setGlobalTexture` to read depth in a blit, for effects like ambient occlusion, fog or edge outlines. Gilded Sin's ambient occlusion does this. See [Reading depth](../scripting/api/graphics.md#reading-depth); the torch shadow atlas can be read too.
- Use `MeshRenderer.layers` to pick out objects: Gilded Sin gives the object you can use an extra layer bit, draws just that layer into a mask with `drawRenderers(RenderQueue.all, Layers.outline, _outlineMask)`, and outlines it in its last pass.
- `camera.isSceneView` tells you when you're drawing the editor's Scene view, if you want it to look different from the game.

See the [graphics reference](../scripting/api/graphics.md) for every `RenderContext` method, and [Assets and materials](../guides/assets-and-materials.md) for materials in the editor.
