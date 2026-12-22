#pragma once

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/framework/systems/render_context.hpp>

class Material;

class Renderer : public System
{
public:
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
	void RenderShadows(const Vec3& viewPos, u32 casters, u32 faceSize, bool soft);

	void BindConstants(const Mat4& viewMtx, const Mat4& projMtx, const Mat4& viewProjMtx, f32 viewportWidth, f32 viewportHeight);

	// Background colour used by every view; matches the fog colour of the lit shaders.
	static const f32* GetClearColor();

	// Renders one camera with the project's render pipeline ("Render Pipeline" in the game
	// settings, a Wren class extending RenderPipeline), or the built-in one if there is none.
	// Call after CollectDrawCommands.
	void RenderView(const ::RenderView& view);

	// Where the game's cameras and UI draw: the editor's Game panel sets its texture and size.
	// With no output set (the game runtime) they draw to the window.
	static void SetOutput(GraphicsHandle color, GraphicsHandle depth, u32 width, u32 height);
	static void ClearOutput();

	// Used by RenderContext.
	void DrawRenderers(RenderQueue queue, u32 layerMask, const Material* overrideMaterial);
	GraphicsHandle GetGlobalResources() const;
	GraphicsHandle GetMaterialBuffer() const;

private:
	void DrawCommandList(bool blended);
	void RenderBuiltinPipeline();
	void RenderDebugView(ViewDebugMode mode);

	void Initialize() override;
	void Shutdown() override;

	void Update() override;
	void Render() override;

private:
	class Impl;
	Impl* m_impl = nullptr;
};