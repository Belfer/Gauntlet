#pragma once

#include <bx/engine/core/math.hpp>
#include <bx/engine/containers/string.hpp>
#include <bx/engine/containers/list.hpp>
#include <bx/engine/modules/graphics.hpp>

class Shader
{
public:
	const String& GetSource() const { return m_source; }
	void SetSource(const String& src) { m_source = src; }

	GraphicsHandle GetVertex() const { return m_vertex; }
	GraphicsHandle GetPixel() const { return m_pixel; }

	// Set by a "// @blend alpha" or "// @blend additive" line in the shader source.
	// Blended materials draw after opaque geometry and don't cast shadows.
	bool IsBlended() const { return m_blended; }
	PipelineBlend GetBlend() const { return m_blend; }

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
	bool m_blended = false;
	PipelineBlend m_blend = PipelineBlend::ALPHA;
};