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

## Asset types

| Files | What they are | Made by |
|---|---|---|
| `.scene` | A scene | The editor |
| `.gameobject` | A GameObject class with its own values | The editor |
| `.wren` | A script | You |
| `.shader` | A GLSL shader with property comments | You |
| `.material` | A shader plus values for its properties | Importing a model, or by hand |
| `.mesh` | A mesh: vertices, normals, UVs, bone weights | Importing a model |
| `.skeleton` | A model's bones | Importing a model |
| `.animation` | One animation clip | Importing a model |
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

For example, importing `Barbarian.fbx` gives `Barbarian_1H_Axe_9.mesh`, `Barbarian_0.material`, `Barbarian_0.skeleton` and one `.animation` per clip. Importing again overwrites them.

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
#include "Include/Lighting.glsl"
// ... pixel shader ...
#endif
```

The easiest start is to copy a shader from the Gilded Sin sample's `Shaders` folder, such as `SimpleLit.shader`, and change it. Double-click a shader in the asset browser to edit it in the Script Editor.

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

**`#include "file.glsl"`** puts another file's code in its place, to share code between shaders. The path is next to the file that includes it, or a full `[assets]/...` path. Each included file goes in at most once per stage, so a file can be included in both the `VERTEX` and `PIXEL` parts, and two includes that share a third don't clash. An included file can declare `#pragma property` lines too: Gilded Sin's `Include/Dissolve.glsl` brings its `Dissolve` and `DissolveEdge` properties with it.

Compiler messages name the file and line as `N:line`: `0` is the shader itself and the console lists which file each other number is.

Select a shader in the asset browser to see its queue, whether it writes depth and its properties.

## Materials

A `.material` is a shader plus the values it sets for that shader's properties. Every property it doesn't set takes the shader's default.

Select a material to edit it in the Inspector:

- Drag a `.shader` onto the word **Shader** to set it.
- Each property the shader declares gets a row. A greyed-out name is using the shader's default; change it to set the material's own value.
- Drop a `.texture` on a texture slot. An empty slot shows `(white)` or `(black)`, the shader's default.
- The reset button next to a value goes back to the shader's default.

Changes are saved to the file straight away, and every object using the material shows them.

To make a new material, copy an existing `.material` file and select the copy. The file is JSON:

```json
{
    "material": {
        "shader": { "storage": 1, "filename": "[assets]/Shaders/SimpleLit.shader" },
        "textures": [
            {
                "key": "Albedo",
                "value": { "storage": 1, "filename": "[assets]/Models/Environment/Textures/dungeon_texture.texture" }
            }
        ],
        "properties": []
    }
}
```

### Changing values per object

Scripts can change a property on one object without touching its material, through its Mesh Renderer:

```wren
meshRenderer.setFloat("Dissolve", t)
meshRenderer.setColor("DissolveEdge", Vec4.new(1, 0.4, 0.1, 1))
```

The Gilded Sin sample's skeletons dissolve this way when they die. These values aren't saved. See the [graphics API](../scripting/api/graphics.md) and the [framework API](../scripting/api/framework.md).

If a shader change doesn't show after reloading with Ctrl + R, reopen the project.

## Particles

Particles come from scripts, not from a component or an asset: `Particles.emit(...)` fires a burst of soft, camera-facing quads that move, fade and shrink. Additive particles glow; the others are alpha blended, so they can be dark, like smoke. A render pipeline draws them with `drawParticles()`. The Gilded Sin sample's torch flames, embers, spell trails and lava smoke are all particles. See the [graphics API](../scripting/api/graphics.md).

## Audio

Sound and music clips are Ogg Vorbis (`.ogg`) files. Select one in the asset browser and click **Play** to hear it. See [audio](audio.md).
