#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <functional>

ENUM(ShaderPropertyType, FLOAT, COLOR, VECTOR, TEXTURE);
ENUM(ShaderQueue, GEOMETRY, TRANSLUCENT); // not OPAQUE/TRANSPARENT: wingdi.h defines those

// Declared in the shader source with #pragma lines, e.g.
//   #pragma property Tint color (1, 1, 1, 1)
//   #pragma property Glow float 0.5 range(0, 4)
//   #pragma property Scroll vector (0, 0, 1, 0)
//   #pragma property Albedo texture white
// The engine declares them for the shader: values live in a MaterialBuffer uniform block
// (Tint, Glow, ... are #defines into it) and textures are samplers. Materials set the values.
struct ShaderProperty
{
	String name;
	ShaderPropertyType type = ShaderPropertyType::FLOAT;
	Vec4 value = Vec4(0, 0, 0, 0); // default; textures: (1,1,1,1) white or (0,0,0,0) black
	f32 min = 0.0f;
	f32 max = 0.0f;                // min == max: no range
	u32 slot = 0;                  // index into MaterialParams (not for textures)
};

// Most properties a shader can have, besides textures. Matches MaterialParams[] below.
static constexpr u32 MAX_MATERIAL_PARAMS = 16;

// Most objects one instanced draw covers: its ModelBuffer holds this many entries (176 bytes each,
// inside the 16 KB a uniform block is guaranteed on OpenGL ES 3.0).
static constexpr u32 MAX_DRAW_INSTANCES = 64;

// What a fixed-function GPU (no shaders: PSP, PS2, GameCube/Wii) draws a material as, since it
// can't run the shader. Declared with "#pragma fallback" lines, each naming one part:
//   #pragma fallback texture Albedo    the base texture (a texture property)
//   #pragma fallback color Tint        multiplies it (a color property)
//   #pragma fallback emissive Glow     added, unlit (a color or float property)
//   #pragma fallback lighting vertex   vertex (hardware) lighting, or none: unlit
//   #pragma fallback opacity Fade 0.4  alpha, for blended shaders: a float property or a number,
//                                      times an optional scale
// Programmable GPUs ignore them. A shader without them is drawn as a lit white surface,
// textured by its first texture property.
struct ShaderFallback
{
	String texture;
	String color;
	String emissive;
	bool lit = true;
	bool vertexColor = false;  // multiply by the vertex colour (particles carry theirs in it)
	String opacity;            // a float property; empty: opacityScale alone
	f32 opacityScale = 1.0f;
};

// Shaders in Slang. A .shader whose first lines include "#pragma language slang" is Slang, not
// GLSL: the #pragma lines and #include files work as in GLSL shaders, the entry points are
// vertexMain and pixelMain, and the editor cooks it (editor/core/shader_cook.hpp) into one
// program per stage in the backend's own language (GLSL ES for GL). A packaged game gets the cooked file in place of the source; the editor (and a
// game it runs from the project) cooks it at load, through its cook cache. A cooked shader
// starts with "#pragma cooked <target>" and its stages follow "#pragma stage <name>" lines.
static constexpr u32 SHADER_COOK_VERSION = 1;

class Shader
{
public:
	const String& GetSource() const { return m_source; }
	void SetSource(const String& src) { m_source = src; }

	GraphicsHandle GetVertex() const { return m_vertex; }
	GraphicsHandle GetPixel() const { return m_pixel; }

	// The vertex stage drawing up to MAX_DRAW_INSTANCES objects at once: the shader's ModelBuffer
	// block becomes an array of them, read at gl_InstanceID. Made on first use; invalid when the
	// shader's ModelBuffer isn't the engine's (WorldMtx, MeshMtx, LightIndices, ModelParams,
	// ModelHighlight, or the start of it) declared once, in the vertex stage only.
	GraphicsHandle GetInstancedVertex() const;

	// Set by a "#pragma blend alpha" or "#pragma blend additive" line in the shader source.
	// Blended materials draw after opaque geometry and don't cast shadows.
	bool IsBlended() const { return m_blended; }
	PipelineBlend GetBlend() const { return m_blend; }

	// "#pragma cull none|back|front" (default back), "#pragma queue geometry|transparent" (blended shaders
	// default to transparent), "#pragma depthwrite on|off" (blended shaders default to off).
	PipelineFaceCull GetCull() const { return m_cull; }
	ShaderQueue GetQueue() const { return m_queue; }
	bool GetDepthWrite() const { return m_depthWrite; }

	const List<ShaderProperty>& GetProperties() const { return m_properties; }
	const ShaderProperty* FindProperty(const String& name) const;

	// Reads the #pragma lines, puts in the files #include "file.glsl" lines name (next to path,
	// or an [assets]/... path; each file once) and builds the shader stages.
	bool Build(const String& source, const String& path = "");

	// The shader's file, then each file it included, in the order the compiler numbers them.
	const List<String>& GetSources() const { return m_includes; }

	const ShaderFallback& GetFallback() const { return m_fallback; }
	// True when the shader didn't build for this GPU and draws as the magenta placeholder.
	bool IsPlaceholder() const { return m_placeholder; }

	// The fixed-function preview: every shader is drawn as its fallback (see ShaderFallback), the
	// way a GPU without shaders would draw it, so a game can be checked for that tier on a PC. On
	// when the GAUNTLET_FIXED_FUNCTION environment variable is 1, or after SetFixedFunction(true)
	// before shaders load. Only on backends that take GLSL.
	static bool IsFixedFunction();
	static void SetFixedFunction(bool on);

	// Slang shaders. The target the running backend's programs are cooked for: "gles".
	static const char* GetCookTarget();
	static bool IsSlang(const String& source);
	// A Slang shader made ready to cook: its #pragma lines, then the source with its includes put
	// in and the property declarations in front. Reads the include files, so call it where the
	// asset registry lives (the main thread). Empty when it isn't a Slang shader.
	static String PrepareSlang(const String& source, const String& path);
	// The file name a cooked shader is kept under in a cook cache, from what PrepareSlang made.
	static String CookCacheName(const String& prepared, const String& target);
	// Where cooked shaders are kept for this project (the editor writes them; a game run from the
	// project reads them when it has no cooker).
	static String GetCookCacheDir();
	// The editor's cooker (prepared source and target in, cooked shader out); none in a game.
	using Cooker = std::function<bool(const String& prepared, const String& target, String& cooked, String& error)>;
	static void SetCooker(Cooker cooker);

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Resource;

	List<String> m_includes;
	List<String> m_macros;
	String m_source;
	GraphicsHandle m_vertex = INVALID_GRAPHICS_HANDLE;
	GraphicsHandle m_pixel = INVALID_GRAPHICS_HANDLE;
	String m_compiled; // the full source the stages were built from
	mutable GraphicsHandle m_instancedVertex = INVALID_GRAPHICS_HANDLE;
	mutable bool m_instancedTried = false;
	bool m_blended = false;
	PipelineBlend m_blend = PipelineBlend::ALPHA;
	PipelineFaceCull m_cull = PipelineFaceCull::CCW;
	ShaderQueue m_queue = ShaderQueue::GEOMETRY;
	bool m_depthWrite = true;
	List<ShaderProperty> m_properties;
	ShaderFallback m_fallback;
	bool m_placeholder = false;

	// Reads the #pragma lines (properties, blend, ..., fallback) into this shader and returns the
	// source with its includes put in; lines, if given, gets the #pragma lines as written.
	String ReadDirectives(const String& source, const String& path, bool slang, List<String>* lines = nullptr);
	bool BuildCooked(const String& cooked, const String& path);
	bool BuildPlaceholder(const String& path);
	bool BuildFixedFunction(const String& path);
};