#pragma once

#include <bx/engine/core/ecs.hpp>
#include <bx/engine/core/math.hpp>
#include <bx/engine/modules/graphics.hpp>

class Renderer : public System
{
public:
	Vec4i GetLightIndices(const Vec3& pos);

	void UpdateAnimators();
	void UpdateCameras();
	void UpdateLights();

	void CollectDrawCommands();

	void DrawCommand(const GraphicsHandle pipeline, u32 numResourceBindings, const GraphicsHandle* pResourcesBindings, u32 numBuffers, const GraphicsHandle* pBuffers, const u64* offset, const GraphicsHandle indexBuffer, u32 count);
	// Opaque geometry, then the sky, then blended materials and particles.
	void DrawCommands();
	void DrawSky(const Vec3& cameraPos, const Mat4& viewProjMtx);
	void DrawTransparent(const Mat4& viewMtx, const Mat4& viewProjMtx);

	// Renders torch shadow maps for the lights nearest viewPos. Call after
	// UpdateLights and CollectDrawCommands, before binding the view's target.
	void RenderShadows(const Vec3& viewPos);

	void BindConstants(const Mat4& viewMtx, const Mat4& projMtx, const Mat4& viewProjMtx, f32 viewportWidth, f32 viewportHeight);

	// Background colour used by every view; matches the fog colour of the lit shaders.
	static const f32* GetClearColor();

private:
	void DrawCommandList(bool blended);

	void Initialize() override;
	void Shutdown() override;

	void Update() override;
	void Render() override;

private:
	class Impl;
	Impl* m_impl = nullptr;
};