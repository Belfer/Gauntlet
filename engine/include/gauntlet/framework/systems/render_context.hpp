#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/core/type.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

class Material;
class Renderer;

// The scene view's debug views: they replace the render pipeline for that view.
ENUM(ViewDebugMode, NONE, NORMALS, UVS, WIREFRAME, UNSHADED, COLLIDERS);

// One camera being rendered.
struct RenderView
{
	Vec3 position = Vec3(0, 0, 0);
	Mat4 viewMtx = Mat4::Identity();
	Mat4 projMtx = Mat4::Identity();
	Mat4 viewProjMtx = Mat4::Identity();
	u32 width = 1;
	u32 height = 1;
	GraphicsHandle target = INVALID_GRAPHICS_HANDLE; // the camera's colour target; INVALID: the window
	GraphicsHandle depth = INVALID_GRAPHICS_HANDLE;  // its depth buffer, when it can be attached to other targets
	bool sceneView = false;                          // the editor's scene view
	bool preview = false;                            // an asset preview: no scene particles or gizmo lines
	ViewDebugMode debugMode = ViewDebugMode::NONE;
};

ENUM(RenderQueue, ALL, GEOMETRY, TRANSLUCENT);

// Scenes render into linear HDR and the pipeline tonemaps at the end. Shaders that pick display
// colours (sky, particles, effects) convert them with this: the inverse of the built-in tonemap
// (ACES fit at exposure 1.3, then gamma 2.2), so they still look as picked. Shaders made from
// .shader files get it automatically.
inline constexpr const char* DISPLAY_TO_HDR_GLSL = R"(
vec3 DisplayToHdr(vec3 c)
{
    vec3 y = min(pow(max(c, vec3(0.0)), vec3(2.2)), vec3(0.98));
    vec3 a = 2.43 * y - 2.51;
    vec3 b = 0.59 * y - 0.03;
    vec3 k = 0.14 * y;
    return (-b - sqrt(b * b - 4.0 * a * k)) / (2.0 * a) / 1.3;
}
)";

// What a render pipeline can do for one camera, in the spirit of Unity's ScriptableRenderContext.
// Wren pipelines extend RenderPipeline and get this as `context` in render(context, camera);
// the engine's built-in pipeline uses the same calls from C++.
class RenderContext
{
public:
	static const RenderView& GetView();

	// A render texture that lives until this camera is done. scale: of the camera size, hdr: 16-bit float.
	static GraphicsHandle GetTemporary(f32 scale, bool hdr);
	static u32 GetWidth(GraphicsHandle texture);  // INVALID_GRAPHICS_HANDLE: the camera target
	static u32 GetHeight(GraphicsHandle texture);
	// The depth buffer drawing into texture uses (INVALID_GRAPHICS_HANDLE: the camera target's),
	// for SetGlobalTexture: shaders read its stored depth (0..1) in .r. Full-size textures share
	// the camera's depth; smaller ones have their own, the same size. INVALID_GRAPHICS_HANDLE when
	// there is none to read (the window's own).
	static GraphicsHandle GetDepth(GraphicsHandle texture);

	// INVALID_GRAPHICS_HANDLE: the camera's own target. Also sets the viewport.
	static void SetTarget(GraphicsHandle target);
	static void Clear(const Vec4& color, bool depth);
	// Clears to the project's "Background Color" (and depth), in the linear HDR space the lit shaders write.
	static void ClearBackground();
	// The "Background Color" setting, as the display colour it is (0..1).
	static Vec4 GetBackgroundColor();

	// Torch shadow maps for the nearest lights (at most 4; 0 turns them off), each cube face
	// faceSize pixels square (128 to 1024), with soft (PCF) or hard edges.
	static void DrawShadows(u32 lights = 4, u32 faceSize = 512, bool soft = true);
	// The same, step by step, for pipelines that choose their own casters (see Renderer):
	// BeginShadows, then per caster SetShadowCaster and DrawShadowFace for its faces, then EndShadows.
	static void BeginShadows(u32 faceSize);
	static u32 FindShadowCasters(const Vec3& position, u32 count, i32* outLights, f32* outStrengths);
	static void SetShadowCaster(u32 slot, i32 light, f32 strength);
	static void DrawShadowFace(u32 slot, u32 face);
	static void EndShadows(bool soft); // also binds the target that was bound before
	static void SetupCamera();
	// Mesh renderers whose layers share a bit with layerMask; overrideMaterial replaces their materials.
	static void DrawRenderers(RenderQueue queue, u32 layerMask, const Material* overrideMaterial);
	// A sky: the material's shader drawn on one screen-covering triangle (its vertex shader places it
	// from gl_VertexID, at the far plane) behind what is already in the current target, tested
	// against its depth and not written to it. It reads the camera from ConstantBuffer.
	static void DrawSky(const Material& material);
	static void DrawParticles();
	static void DrawGizmos();

	// Textures every blit can sample by name, e.g. a bloom chain for the final composite, or a
	// depth buffer from GetDepth. Blits draw without depth, so they can read the one they target.
	static void SetGlobalTexture(const String& name, GraphicsHandle texture);
	// Draws a fullscreen triangle with the material into target. The shader samples source as "Source".
	static void Blit(GraphicsHandle source, GraphicsHandle target, const Material& material);

	// Maps a display colour (what the old tonemapped shaders wrote) to the HDR value that tonemaps back to it.
	static Vec3 DisplayToHdr(const Vec3& color);

private:
	friend class Renderer;

	static void Begin(Renderer* renderer, const RenderView& view);
	static void End();
	static void Shutdown();
};
