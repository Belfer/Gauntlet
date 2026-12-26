---
title: Assets and materials
sidebar_label: Assets and materials
---

Everything a game loads lives under its project's `assets/` folder. The asset browser shows that folder; the [editor tour](../getting-started/tour.md#assets) covers finding, renaming and moving files.

## Paths

Paths in scenes, materials, settings and scripts start with a wildcard that the engine swaps for a real folder:

| Wildcard | Folder |
|---|---|
| `[assets]` | The project's `assets/` folder (in a packaged game, the `assets/` next to the executable) |
| `[project]` | The folder with the `.project` file |
| `[save]` | The save folder: `user/` in the editor, the per-user folder in a game (see [files](../reference/files.md)) |
| `[editor]` | The editor's own resources, `engine/resources` (editor only) |

Use `[assets]` for anything the game ships with, so the project still works when it's moved or packaged:

```wren
Audio.play("[assets]/Audio/Combat/hit_0.ogg", 1, 1)
```

## Asset ids

Every file of Gauntlet's own (scenes, `.gameobject`s, materials, shaders, meshes, skeletons, animations, textures, input maps, data assets) has an id in a header at its top, a `"meta"` entry in JSON. A reference to it saves the id and the path, and the id decides. So moving or renaming a file in the asset browser keeps everything that uses it working, and a file moved outside the editor is still found.

Code (`.shader`, `.glsl`, `.wren`) has no header: it's found by its file name, so every shader, include and script needs a name of its own in the project (the Resources view lists two with one name as a problem). Moving one to another folder changes nothing; renaming one in the asset browser updates what refers to it. Other tools' files (`.fbx`, `.png`, `.ogg`, `.ttf`) have no header either and are found by their path. A file the importer made names the file it came from.

A project from before asset ids still loads. **File > Convert to asset ids...** gives its files ids and rewrites its references; `GauntletEditor <project> --migrate-assets` does the same from the command line.

**View > Resources** shows what the engine knows about its assets:

| Tab | What's in it |
|---|---|
| Loaded | Every resource in memory: type, who holds it, load time, size |
| Registry | Every asset and its id, what it uses and what uses it |
| Problems | Missing files and references, duplicate ids, imported files whose source is gone, failed loads |
| History | The last 4096 loads, unloads, failures, reloads and saves |

The Inspector shows a selected file's id, its source and how many assets use it, with **Show in Resources**.

## Asset types

| Files | What they are | Made by |
|---|---|---|
| `.scene` | A scene | The editor |
| `.gameobject` | A GameObject class with its own values | The editor |
| `.data` | Values for a `DataAsset` class (see [GameObjects](../scripting/gameobjects.md#data-assets)) | The editor |
| `.inputmap` | Input actions and their bindings (see [input](input.md)) | The editor |
| `.wren` | A script | You |
| `.shader` | A GLSL shader with property comments | You |
| `.material` | A shader plus values for its properties | Importing a model, or by hand |
| `.particles` | A particle effect: its emitters (see [particles](particles.md)) | The editor |
| `.mesh` | A mesh: vertices, normals, UVs, bone weights | Importing a model |
| `.skeleton` | A model's bones, and the sockets added to them | Importing a model |
| `.animation` | One animation clip, and the events added to it | Importing a model |
| `.texture` | An image, ready for the GPU | Importing a PNG, or a model with embedded images |
| `.ogg` | A sound or music clip | You |
| `.fbx`, `.glb`, `.obj` | Source models | You (import them) |
| `.png` | Source images | You (import them) |

Each type has its own icon and colour in the asset browser. Select a file to see what the editor can tell about it in the Inspector: a mesh's vertex and triangle counts and size, a texture's preview, an animation's length and channels, a skeleton's bones, a script's classes, a shader's properties.

The game never loads `.fbx` or `.png` files. They're left out of packages by default; see [packaging](../tutorials/packaging.md).

## Importing models

Right-click a `.fbx`, `.glb` or `.obj` file in the asset browser and choose **Import**. Right-click a folder and choose **Import** to import every model and PNG directly inside it. Models are read with [Assimp](https://github.com/assimp/assimp).

The importer writes these next to the model, named `<model>_<name>_<number>`:

| Output | One for each |
|---|---|
| `.mesh` | Mesh in the model, placed where the model puts it |
| `.material` | Material in the model |
| `.skeleton` | Model with bones |
| `.animation` | Animation in the model |
| `.texture` | Image embedded in the model |

For example, importing `Barbarian.fbx` gives `Barbarian_1H_Axe_9.mesh`, `Barbarian_0.material`, `Barbarian_0.skeleton` and one `.animation` per clip. Importing again overwrites them, keeping their ids and the sockets and events added in the [Asset Editor](scenes-and-gameobjects.md#the-asset-editor).

Skeletons and clips are JSON text unless you choose binary, which is about a quarter of the size: select the model and set **Animations as**, or select one file and use **Save as binary**. The project setting **Binary Imported Animations** picks the form for a model's first import.

The materials it makes have no shader yet. Select each one and give it a shader and textures (see below).

## Importing images

Right-click a `.png` and choose **Import**. It writes a `.texture` with the same name next to it. Only PNG files can be imported.

## Shaders

A `.shader` file is GLSL ES. One file holds both stages: the engine compiles it twice, with `VERTEX` defined for the vertex shader and `PIXEL` for the pixel shader, after a `#version 320 es` line it adds itself (`310 es` or `300 es` on devices without OpenGL ES 3.2; `GAUNTLET_GLSL_ES` says which).

```glsl
#pragma property Albedo texture white
#pragma property Tint color (1, 1, 1, 1)

#ifdef VERTEX
// ... vertex shader ...
#endif

#ifdef PIXEL
#include "Common.glsl"
// ... pixel shader ...
#endif
```

The Gilded Sin sample's shaders are Slang, on its shader framework (see [Slang shaders](#slang-shaders)): the easiest start is to copy one, such as `SimpleLit.shader`, and change it. Double-click a shader in the asset browser to edit it in the Script Editor.

### Shader directives

`#pragma` lines set up the shader. The engine reads and removes them before compiling, so they stay valid GLSL for other tools; other pragmas go to the compiler as usual.

**`#pragma property <Name> <type> [default] [range(min, max)]`** declares a value that materials can set and the Inspector can edit.

| Type | Default when none is given | In the shader | In the Inspector |
|---|---|---|---|
| `float` | `0` | a `float` called Name | A slider with `range(min, max)`, else a number to drag |
| `color` | `(1, 1, 1, 1)` | a `vec4` | A colour picker (HDR) |
| `vector` | `(0, 0, 0, 0)` | a `vec4` | Four numbers |
| `texture` | `white`, or `black` | a `sampler2D` | A slot to drop a `.texture` on |

```glsl
#pragma property Albedo texture white
#pragma property Glow float 0 range(0, 4)
#pragma property Tint color (1, 0.45, 0.15, 1)
```

The engine declares the uniforms for you, so use the names directly in your code. A shader can have up to 16 properties besides its textures. An unknown type is skipped with a warning in the console.

**`#pragma blend alpha`** or **`#pragma blend additive`** draws the shader blended. A blended shader goes in the translucent queue and doesn't write depth, unless you say otherwise.

**`#pragma queue geometry`** or **`#pragma queue transparent`** sets which queue it's drawn in. A render pipeline draws each queue with `drawRenderers(RenderQueue.geometry, ...)` and `drawRenderers(RenderQueue.translucent, ...)`; see [writing a render pipeline](../tutorials/render-pipeline.md).

**`#pragma depthwrite off`** stops it writing depth (`on` turns it back on).

**`#pragma cull none`** draws both sides of each triangle. **`#pragma cull front`** culls the front faces instead of the back ones.

Older shaders used `// @property` comments for these. They aren't read any more: the console warns when it finds one.

### Includes

**`#include "file.glsl"`** puts another file's code in its place, to share code between shaders. A bare name is the file of that name wherever it is in the project; a path with a folder is next to the file that includes it, or a full `[assets]/...` path. Each included file goes in at most once per stage, so a file can be included in both the `VERTEX` and `PIXEL` parts, and two includes that share a third don't clash. An included file can declare `#pragma property` lines too: Gilded Sin's `Gauntlet.slang` brings its `Dissolve` and `DissolveEdge` properties with it.

Compiler messages name the file and line as `N:line`: `0` is the shader itself and the console lists which file each other number is.

Select a shader in the asset browser to see its queue, whether it writes depth and its properties.

**`#pragma fallback <part> <name>`** says what a GPU without shaders draws the material as. Fixed-function GPUs (PSP, PS2, GameCube and Wii) can't run a shader, so they draw a material from a few of its properties instead: `texture` names the base texture, `color` a colour that multiplies it, `emissive` one that's added unlit, `lighting vertex` or `lighting none` says whether hardware lights it, `opacity` gives a blended material its alpha (a float property or a number, then an optional scale), and `vertexcolor on` multiplies the colour by the mesh's vertex colours, which particle shaders need: a particle's colour reaches the shader as its vertex colour. Other GPUs ignore these lines. Without them, the material is drawn lit with its first texture.

```glsl
#pragma fallback texture Albedo
#pragma fallback color Tint
#pragma fallback lighting none
#pragma fallback opacity Fade 0.35
```

To see a game as a GPU without shaders draws it, run the editor or the game with the environment variable `GAUNTLET_FIXED_FUNCTION=1`. Every material then draws as its fallback: lit per vertex by up to four of the object's lights, in display colours with per-vertex fog, the texture multiplied by the colour with the emissive part added. `RenderContext.fixedFunction` is true, so a render pipeline can draw the plain path: Gilded Sin's draws the scene straight to the screen, with no HDR, sky, shadows or post effects. The preview runs on the OpenGL backend.

### Slang shaders

A shader can be written in [Slang](https://shader-slang.org) instead of GLSL, so that one source runs on every GPU the engine supports: the editor cooks it into each backend's own shader language (GLSL ES for OpenGL ES). Its first lines include `#pragma language slang`. The `#pragma` lines and `#include` work as they do in GLSL shaders, properties are declared for you the same way, and the two stages are the entry points `vertexMain` and `pixelMain`:

```hlsl
#pragma language slang
#pragma property Albedo texture white
#include "Gauntlet.slang"

struct MySurface : ISurface
{
    static Surface evaluate(SurfaceInput i) { return MakeSurface(Albedo.Sample(i.uv)); }

    static float3 finish(SurfaceInput i, Surface s, float3 lit) { return lit; }
};

[shader("vertex")]
Interpolants vertexMain(StaticVertex v) { return TransformStatic(v); }

[shader("fragment")]
float4 pixelMain(Interpolants v) : SV_Target { return ShadeLit<MySurface>(v); }
```

`Gauntlet.slang` is the shader framework, in Gilded Sin's `Shaders/Framework` folder: copy it into your project to use it. A shader built on it writes only a *surface*, what the material looks like at a point (`evaluate`) and a last touch on the lit colour (`finish`, for rims and sheens). The framework does the rest: the engine's buffers and vertex, static and skinned transforms (`TransformStatic`, `TransformSkinned`), the lights and their shadows, ambient, fog, highlight and dissolve. It also holds the platform-specific code, so a shader built on it has none of its own. Every one of Gilded Sin's shaders is written on it.

A `Surface` comes from `MakeSurface(colour)`; then `tint` multiplies the albedo once it is linear (scorched rock in `LavaRock.shader`) and `emission` adds light of its own after lighting (its glow). Shaders that aren't lit surfaces use the framework's pieces on their own:

- `TransformStatic` / `TransformSkinned` for the vertex, then a pixel stage of their own on the `Interpolants` they return (`Shield.shader`, `Spell.shader`); `SkinMatrix` for just the pose (`Post/OutlineMask.shader`).
- `Blit` and `BlitInput` for a pass over the whole target (the post shaders), `BlitCorner` for the corner alone (`Sky.shader`). On the GPU the vertex comes from its id; where there are no vertex ids (Shader Model 3) the backend sends the corner.
- `TexelSize(Texture)`, 1 / a texture's size: declare `TEXEL_SIZE_UNIFORM(Texture)` after the include, for the GPUs that can't ask a texture its size (there the backend fills a `Texture_TexelSize` uniform).
- `Time()`, `CameraForward()`, `CameraPosition()`, `Inverse(matrix)`, `DepthToDistance(depth)`, `DisplayToHdr(colour)` and `ToLinear(colour)`.

You don't have to use it. A Slang shader that doesn't include the framework declares what it uses itself, the engine's uniform blocks by their names (`cbuffer ModelBuffer { float4x4 WorldMtx; ... }`). Code for one kind of GPU goes in `#if` blocks on the defines the cook sets for it, such as `GAUNTLET_TIER_SM3` for Shader Model 3 class GPUs (no integer operations, a pixel program can't index its constants by a variable, little constant space); the framework and Gilded Sin's shaders already have those paths. Cooking for OpenGL ES sets none of them.

The editor cooks a Slang shader when it loads it. Cooked shaders are kept in the project's `user/shader_cache` folder, so a shader is only cooked again when it, a file it includes or the cooker changes. A packaged game gets the cooked shader in place of its source (see [packaging](../tutorials/packaging.md#shaders)). If a shader can't be cooked, the console shows Slang's messages with the file and line, and the shader draws flat magenta until it's fixed. A shader that a GPU can't run at all draws magenta too.

Only the editor cooks. The player (`Gauntlet`), run on a project, uses what the editor cooked into `user/shader_cache`, so open the project in the editor after changing a shader before you play it that way. A shader it finds no cooked copy of draws magenta, and the log says `it isn't cooked for gles (open the project in the editor, or package the game)`.

Cooking uses two programs, Slang's compiler (`slangc`) and SPIRV-Cross, and the editor comes with both, in its `tools` folder: there is nothing to install. To use other copies, set `GAUNTLET_SLANGC` and `GAUNTLET_SPIRV_CROSS` to the programs. A build of the engine from source gets its copies by itself, as [Building from source](../getting-started/build-from-source.md#shader-tools) describes. To cook one shader from the command line:

```
GauntletEditor <project> --cook-shader SimpleLit.shader --target gles --out SimpleLit.cooked
```

`--target` is `gles`, the default.

## Materials

A `.material` is a shader plus the values it sets for that shader's properties. Every property it doesn't set takes the shader's default.

Select a material to edit it in the Inspector:

- Drop a `.shader` on the **Shader** slot, or click the slot to pick one.
- Each property the shader declares gets a row. A greyed-out name is using the shader's default; change it to set the material's own value.
- Drop a `.texture` on a texture slot. An empty slot shows `(white)` or `(black)`, the shader's default.
- The reset button next to a value goes back to the shader's default.

Changes are saved to the file straight away, and every object using the material shows them.

To make a new material, use ▾ > **New Material** on a Mesh Renderer's material slot. That material is built in to the scene (or the `.gameobject`) and edited right there in the slot; ▾ > **Save as File** turns it into a `.material` file other objects can use. **Make Unique** gives one object its own copy of a shared material. Don't copy a `.material` file to make a new one: the copy has the same id (the Resources view lists it under Problems).

The file is JSON:

```json
{
    "meta": { "format": 2, "uuid": "33ee52ba-...", "type": "Material", "version": 1 },
    "material": {
        "shader": { "uuid": "7b2fafe3-...", "path": "[assets]/Shaders/SimpleLit.shader" },
        "textures": [
            {
                "key": "Albedo",
                "value": { "uuid": "...", "path": "[assets]/Models/Environment/Textures/dungeon_texture.texture" }
            }
        ],
        "properties": []
    }
}
```

A reference written by hand can leave `uuid` empty: it's then found by its path.

### Changing values per object

Scripts can change a property on one object without touching its material, through its Mesh Renderer:

```wren
meshRenderer.setFloat("Dissolve", t)
meshRenderer.setColor("DissolveEdge", Vec4.new(1, 0.4, 0.1, 1))
```

The Gilded Sin sample's skeletons dissolve this way when they die. These values aren't saved. See the [graphics API](../scripting/api/graphics.md) and the [framework API](../scripting/api/framework.md).

If a shader change doesn't show after reloading with Ctrl + R, reopen the project.

## Particles

Particle effects are `.particles` assets made in the editor (**New Asset > Particle Effect**). Each emitter draws its particles with a material, so its shader decides whether they're lit and how they blend. A ParticleSystem component plays an effect on an object, and scripts fire one-off effects with `Particles.play`. The Gilded Sin sample's torch flames, sparks and coin bursts are effects; its spell trails and lava smoke still use `Particles.emit`, the quick way with no asset. See [Particles](particles.md).

## Audio

Sound and music clips are Ogg Vorbis (`.ogg`) files. Select one in the asset browser and click **Play** to hear it. See [audio](audio.md).
