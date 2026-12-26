#pragma once

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/framework/systems/render_context.hpp>

class Material;
class Mesh;
class MeshFilter;
struct ModelData;
class MeshRenderer;
class Light;

class Renderer : public System
{
public:
	void UpdateAnimators();
	void UpdateCameras();
	void UpdateLights();

	void CollectDrawCommands();

	// Asset previews (the editor's Asset Editor): what to draw and its lights come from asset
	// data instead of the scene. Between Begin and End add renderers and lights, then call
	// RenderView with view.preview set. The components must outlive the RenderView call; the
	// next CollectDrawCommands or UpdateLights replaces them.
	void BeginPreview();
	void AddPreviewRenderer(const Mat4& worldMtx, const MeshFilter& mf, const MeshRenderer& mr, GraphicsHandle animResources = INVALID_GRAPHICS_HANDLE);
	void AddPreviewLight(const Vec3& position, const Light& light);
	void EndPreview();

	// One mesh drawn with a material, as a MeshRenderer's would be (mesh particles): call between
	// CollectDrawCommands' start and end (Particles::CollectDraws), or BeginPreview and EndPreview.
	void AppendMesh(const Mat4& worldMtx, const Mesh& mesh, const Material& material, const Vec4& highlight, bool castShadows, u32 layers = 1);
	// Draws now, in the view being rendered: vertices made this frame (Mesh::Vertex, in world
	// space) with a material, lit by the lights near the bounds (particle quads).
	void DrawDynamic(const Material& material, GraphicsHandle vertexBuffer, GraphicsHandle indexBuffer, u32 numIndices, const Vec3& center, f32 radius);

	void DrawCommand(const GraphicsHandle pipeline, u32 numResourceBindings, const GraphicsHandle* pResourcesBindings, u32 numBuffers, const GraphicsHandle* pBuffers, const u64* offset, const GraphicsHandle indexBuffer, u32 count, u32 instances = 1);
	// Opaque geometry; then blended materials and particles.
	void DrawCommands();
	void DrawTransparent(const Mat4& viewMtx, const Mat4& viewProjMtx);

	// Renders torch shadow maps for the lights nearest viewPos. Call after
	// UpdateLights and CollectDrawCommands, before binding the view's target.
	// The steps it takes, which render pipelines can also take themselves (RenderContext):
	void RenderShadows(const Vec3& viewPos, u32 casters, u32 faceSize, bool soft);
	// Binds and clears the shadow atlas (remade if faceSize changed); no light casts yet.
	void BeginShadows(u32 faceSize);
	// The count (at most 4) lights nearest position, nearest first, and how strongly each should
	// cast: shadows fade out as a light nears the distance of the next one, so they never pop.
	u32 FindShadowCasters(const Vec3& position, u32 count, i32* outLights, f32* outStrengths) const;
	// Makes a light cast into atlas row slot: its face cameras, and the draws it can reach.
	void SetShadowCaster(u32 slot, i32 light, f32 strength);
	// Draws one cube face of a slot's light (0..5: +X -X +Y -Y +Z -Z), culled to that face.
	void DrawShadowFace(u32 slot, u32 face);
	// Sends the casters to the lit shaders. soft: 3x3 filtered edges.
	void EndShadows(bool soft);

	void BindConstants(const Mat4& viewMtx, const Mat4& projMtx, const Mat4& viewProjMtx, f32 viewportWidth, f32 viewportHeight);

	// Renders one camera with the project's render pipeline ("Render Pipeline" in the game
	// settings, a Wren class extending RenderPipeline), or the built-in one if there is none.
	// Call after CollectDrawCommands.
	void RenderView(const ::RenderView& view);

	// Where the game's cameras and UI draw: the editor's Game panel sets its texture and size.
	// With no output set (the game runtime) they draw to the window.
	static void SetOutput(GraphicsHandle color, GraphicsHandle depth, u32 width, u32 height);
	static void ClearOutput();

	// Used by RenderContext.
	void SetViewFrustum(const Mat4& viewProjMtx, const Vec3& viewPos); // culling and sorting for DrawRenderers
	// With ownTextures, an override material's shader also gets each renderer's own material
	// textures by name (the editor's unshaded view reads their Albedo).
	void DrawRenderers(RenderQueue queue, u32 layerMask, const Material* overrideMaterial, bool ownTextures = false);
	GraphicsHandle GetGlobalResources() const;
	GraphicsHandle GetMaterialBuffer() const;

private:
	void AppendRenderer(const Mat4& worldMtx, const MeshFilter& mf, const MeshRenderer& mr, GraphicsHandle animResources);
	void AppendMeshDraw(const Mat4& worldMtx, const Mesh& mesh, const Material& material, const HashMap<String, Vec4>* overrides,
		bool receiveShadows, const Vec4& highlight, u32 layers, bool castShadows, bool visible, GraphicsHandle animResources);
	void AssignLights(ModelData& model, const Vec3& center, f32 radius) const;
	void FinishDrawCommands(); // each draw's lights, then one upload of every draw's data
	void AppendLight(const Vec3& position, const Light& light);
	void UploadLights();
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