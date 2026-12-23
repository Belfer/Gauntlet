#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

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
};