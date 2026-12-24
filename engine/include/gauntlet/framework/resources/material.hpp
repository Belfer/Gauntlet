#pragma once

#include "gauntlet/framework/resources/shader.hpp"
#include "gauntlet/framework/resources/texture.hpp"

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

class Material
{
public:
	inline const Resource<Shader>& GetShader() const { return m_shader; }
	inline void SetShader(Resource<Shader> shader) { m_shader = shader; BuildPipeline(); m_preparedFrame = ~0ull; }

	inline const Vec4& GetColor() const { return m_color; }
	inline void SetColor(const Vec4& color) { m_color = color; }

	inline Resource<Texture>& GetTexture(const String& name) { m_preparedFrame = ~0ull; return m_textures[name]; }
	inline void RemoveTexture(const String& name) { m_preparedFrame = ~0ull; m_textures.erase(m_textures.find(name)); }
	inline const HashMap<String, Resource<Texture>>& GetTextures() const { return m_textures; }

	// Property values set on this material; properties not set use the shader's default.
	inline const HashMap<String, Vec4>& GetValues() const { return m_values; }
	Vec4 GetValue(const String& name) const;
	inline void SetValue(const String& name, const Vec4& value) { m_values[name] = value; m_preparedFrame = ~0ull; }
	inline void SetValue(const String& name, f32 value) { m_values[name] = Vec4(value, 0, 0, 0); m_preparedFrame = ~0ull; }
	inline bool HasValue(const String& name) const { return m_values.find(name) != m_values.end(); }
	inline void ClearValue(const String& name) { auto it = m_values.find(name); if (it != m_values.end()) m_values.erase(it); m_preparedFrame = ~0ull; }

	// Fills the shader's MaterialParams (MAX_MATERIAL_PARAMS vec4s): defaults, then this material's
	// values, then the per-renderer overrides if any.
	void Pack(Vec4* params, const HashMap<String, Vec4>* overrides = nullptr) const;

	// Points every texture property at its texture, or at white/black when none is set.
	void BindTextures() const;

	// Binds the textures and packs the params (without overrides) at most once per frame, however
	// many renderers share this material. frame: a number that changes every frame.
	inline void PrepareFrame(u64 frame) const
	{
		if (m_preparedFrame == frame)
			return;
		m_preparedFrame = frame;
		BindTextures();
		Pack(m_packed);
		m_blendedPrepared = IsBlended();
	}
	// What PrepareFrame worked out this frame.
	inline const Vec4* GetPackedParams() const { return m_packed; }
	inline bool IsBlendedPrepared() const { return m_blendedPrepared; }

	inline GraphicsHandle GetPipeline() const { return m_pipeline; }
	// The same shader as a fullscreen pass: no vertex input (the vertex shader uses gl_VertexID),
	// no depth test, no culling. Built on first use.
	GraphicsHandle GetBlitPipeline() const;
	// The same fullscreen pass behind what was drawn: tested against the depth buffer, not written
	// to it (RenderContext::DrawSky). Built on first use.
	GraphicsHandle GetSkyPipeline() const;
	// The same pipeline drawing many objects in one call (see Shader::GetInstancedVertex). Built on
	// first use; invalid when the shader can't be instanced.
	GraphicsHandle GetInstancedPipeline() const;
	inline bool IsBlended() const { return m_shader && m_shader.GetData().GetQueue() == ShaderQueue::TRANSLUCENT; }
	inline GraphicsHandle GetResources() const { return m_resources; }

	// Rebuilds the pipeline and bindings, e.g. after the shader changed.
	void BuildPipeline();

	// 1x1 textures used for unset texture properties.
	static GraphicsHandle GetDefaultTexture(bool white);

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Resource;

	template <typename T>
	friend class Inspector;

private:
	GraphicsHandle m_pipeline = INVALID_GRAPHICS_HANDLE;
	GraphicsHandle m_resources = INVALID_GRAPHICS_HANDLE;
	mutable GraphicsHandle m_blitPipeline = INVALID_GRAPHICS_HANDLE;
	mutable GraphicsHandle m_skyPipeline = INVALID_GRAPHICS_HANDLE;
	mutable GraphicsHandle m_instancedPipeline = INVALID_GRAPHICS_HANDLE;
	mutable bool m_instancedTried = false;

	Resource<Shader> m_shader;

	Vec4 m_color = Vec4(1, 1, 1, 1);
	HashMap<String, Resource<Texture>> m_textures;
	HashMap<String, Vec4> m_values;

	mutable u64 m_preparedFrame = ~0ull;
	mutable Vec4 m_packed[MAX_MATERIAL_PARAMS];
	mutable bool m_blendedPrepared = false;
};

// A material's payload inside a .gameobject or .scene (RESOURCE_SYSTEM.md, section 5): the same
// "shader", "textures" and "properties" a .material file holds, as the container's "data".
void SaveMaterialInline(cereal::JSONOutputArchive& ar, const void* material);
bool LoadMaterialInline(const String& dataJson, void* material);
