#include "gauntlet/editor/views/scene_view.hpp"
#include <gauntlet/engine/core/profiler.hpp>

#include "gauntlet/editor/core/selection.hpp"
#include "gauntlet/editor/core/command.hpp"
#include "gauntlet/editor/core/toolbar.hpp"
#include "gauntlet/editor/gizmos/transform_gizmo.hpp"

#include <gauntlet/engine/core/input.hpp>
#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/time.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/inspector.hpp>
#include <gauntlet/engine/modules/window.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/engine/modules/navigation.hpp>
#include <gauntlet/engine/modules/physics.hpp>

#include <gauntlet/engine/modules/graphics/backend/graphics_opengl.hpp>

#include <gauntlet/framework/components/transform.hpp>
#include <gauntlet/framework/components/camera.hpp>
#include <gauntlet/framework/components/mesh_filter.hpp>
#include <gauntlet/framework/components/mesh_renderer.hpp>
#include <gauntlet/framework/components/animator.hpp>
#include <gauntlet/framework/components/collider.hpp>
#include <gauntlet/framework/components/rigidbody.hpp>
#include <gauntlet/framework/components/character_controller.hpp>
#include <gauntlet/framework/components/light.hpp>
#include <gauntlet/framework/components/audio_source.hpp>
#include <gauntlet/framework/components/audio_listener.hpp>
#include <gauntlet/framework/components/spline.hpp>
#include <gauntlet/framework/components/particle_system.hpp>
#include <gauntlet/framework/systems/particles.hpp>
#include <gauntlet/framework/systems/renderer.hpp>
#include <gauntlet/framework/systems/dynamics.hpp>
#include <gauntlet/framework/systems/acoustics.hpp>
#include <gauntlet/framework/gameobject.hpp>

#include <cstring>
#include <fstream>
#include <sstream>

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>
#include <IconsFontAwesome5.h>

#include "gauntlet/editor/views/particle_inspector.hpp"

#include <cmath>
#include <map>
#include <algorithm>
#include <cfloat>
#include <unordered_map>
#include <unordered_set>

#define SCENE_PAYLOAD_HEADER "SCEN"

static Vec2 s_mousePos;
static Transform g_sceneTrx;
static Camera g_sceneCam;
static Vec3 g_eulerAngles;
static Vec3 g_camVelocity;      // smoothed fly-camera velocity (world space)
static f32 g_camSpeedScale = 1.0f; // adjusted with the mouse wheel while flying

static ImVec2 g_sceneSize;

static bool g_navmeshDebugDraw = false;

// ---- View settings -------------------------------------------------------------------------
// How the scene view draws (view modes), which gizmos it shows and the stats overlay; kept
// between sessions.

// New modes go at the end (the saved setting is the number); VIEW_MODE_ORDER is the menu's order.
enum SceneViewMode { VIEW_SHADED, VIEW_SHADED_WIREFRAME, VIEW_WIREFRAME, VIEW_NORMALS, VIEW_UVS, VIEW_UNSHADED, VIEW_COLLIDERS, VIEW_COUNT };
static const char* VIEW_MODE_NAMES[VIEW_COUNT] = { "Shaded", "Shaded wireframe", "Wireframe", "Normals", "UV checker", "Unshaded", "Colliders" };
static const char* VIEW_MODE_ICONS[VIEW_COUNT] = { ICON_FA_CUBE, ICON_FA_DRAW_POLYGON, ICON_FA_PROJECT_DIAGRAM, ICON_FA_ARROW_UP, ICON_FA_CHESS_BOARD, ICON_FA_PALETTE, ICON_FA_VECTOR_SQUARE };
static const char* VIEW_MODE_TIPS[VIEW_COUNT] = {
    "The project's render pipeline, as the game draws it",
    "Shaded, with every mesh's edges on top",
    "Only the meshes' edges, seen through each other",
    "World-space normals as colour (x red, y green, z blue)",
    "A checker over each mesh's UVs, to spot stretching and seams",
    "Each surface's own colour (its material's Albedo texture), with no lighting or effects",
    "Every collider and character as the physics engine sees them, over the meshes in grey" };
static const int VIEW_MODE_ORDER[VIEW_COUNT] = { VIEW_SHADED, VIEW_UNSHADED, VIEW_SHADED_WIREFRAME, VIEW_WIREFRAME, VIEW_COLLIDERS, VIEW_NORMALS, VIEW_UVS };
static int g_viewMode = VIEW_SHADED;

enum MarkerKind { MARKER_CAMERA, MARKER_LIGHT, MARKER_AUDIO, MARKER_LISTENER, MARKER_PARTICLES, MARKER_SPLINE, MARKER_CHARACTER, MARKER_COLLIDER, MARKER_EMPTY, MARKER_COUNT };
static const char* MARKER_NAMES[MARKER_COUNT] = { "Cameras", "Lights", "Audio sources", "Audio listeners", "Particle systems", "Splines", "Characters", "Colliders", "Empty objects" };
static const char* MARKER_KEYS[MARKER_COUNT] = { "Cameras", "Lights", "Audio", "Listeners", "Particles", "Splines", "Characters", "Colliders", "Empties" };
static const char* MARKER_ICONS[MARKER_COUNT] = { ICON_FA_VIDEO, ICON_FA_LIGHTBULB, ICON_FA_VOLUME_UP, ICON_FA_HEADPHONES, ICON_FA_FIRE, ICON_FA_BEZIER_CURVE, ICON_FA_RUNNING, ICON_FA_VECTOR_SQUARE, ICON_FA_DOT_CIRCLE };

struct GizmoSettings
{
    bool show = true;               // everything below at once
    bool icons = true;
    bool kinds[MARKER_COUNT] = { true, true, true, true, true, true, true, true, true };
    f32 iconScale = 1.0f;
    bool colliders = true;          // outlines of objects without a mesh
    bool selection = true;          // the selected object's collider
    bool audioRanges = false;       // every spatial sound's range (the selected one's always shows)
    bool grid = true;
};
static GizmoSettings g_gizmos;
static bool g_showStats = false;

static String GizmoKey(const char* name) { return String("Scene View Gizmo ") + name; }

static void LoadViewSettings()
{
    const DataTarget E = DataTarget::EDITOR;
    Data::Declare<int>("Scene View Mode", VIEW_SHADED, E, "How the scene view draws: shaded, wireframe, normals...");
    Data::Declare<bool>("Scene View Stats", false, E, "Whether the scene view shows its stats overlay.");
    Data::Declare<float>(GizmoKey("Icon Scale"), 1.0f, E, "The size of the scene view's icons.");
    for (const char* key : { "Show", "Icons", "Colliders", "Selection", "Audio Ranges", "Grid" })
        Data::Declare<bool>(GizmoKey(key), String(key) != "Audio Ranges", E, "A scene view gizmo toggle.");
    for (const char* key : MARKER_KEYS)
        Data::Declare<bool>(GizmoKey(key), true, E, "Whether the scene view shows this kind of icon.");

    g_viewMode = Math::Clamp(Data::GetInt("Scene View Mode", VIEW_SHADED, E), 0, VIEW_COUNT - 1);
    g_showStats = Data::GetBool("Scene View Stats", false, E);
    g_navmeshDebugDraw = Data::GetBool("Scene View Navmesh", false, E);
    g_gizmos.iconScale = Data::GetFloat(GizmoKey("Icon Scale"), 1.0f, E);
    g_gizmos.show = Data::GetBool(GizmoKey("Show"), true, E);
    g_gizmos.icons = Data::GetBool(GizmoKey("Icons"), true, E);
    g_gizmos.colliders = Data::GetBool(GizmoKey("Colliders"), true, E);
    g_gizmos.selection = Data::GetBool(GizmoKey("Selection"), true, E);
    g_gizmos.audioRanges = Data::GetBool(GizmoKey("Audio Ranges"), false, E);
    g_gizmos.grid = Data::GetBool(GizmoKey("Grid"), true, E);
    for (int i = 0; i < MARKER_COUNT; ++i)
        g_gizmos.kinds[i] = Data::GetBool(GizmoKey(MARKER_KEYS[i]), true, E);
}

static void SaveViewSettings()
{
    const DataTarget E = DataTarget::EDITOR;
    Data::SetInt("Scene View Mode", g_viewMode, E);
    Data::SetBool("Scene View Stats", g_showStats, E);
    Data::SetBool("Scene View Navmesh", g_navmeshDebugDraw, E);
    Data::SetFloat(GizmoKey("Icon Scale"), g_gizmos.iconScale, E);
    Data::SetBool(GizmoKey("Show"), g_gizmos.show, E);
    Data::SetBool(GizmoKey("Icons"), g_gizmos.icons, E);
    Data::SetBool(GizmoKey("Colliders"), g_gizmos.colliders, E);
    Data::SetBool(GizmoKey("Selection"), g_gizmos.selection, E);
    Data::SetBool(GizmoKey("Audio Ranges"), g_gizmos.audioRanges, E);
    Data::SetBool(GizmoKey("Grid"), g_gizmos.grid, E);
    for (int i = 0; i < MARKER_COUNT; ++i)
        Data::SetBool(GizmoKey(MARKER_KEYS[i]), g_gizmos.kinds[i], E);
}

// What the last scene view frame cost, for the stats overlay.
struct SceneStats
{
    u64 drawCalls = 0;
    u64 triangles = 0;
    u32 wireEdges = 0;
};
static SceneStats g_stats;

static GraphicsHandle g_vertShader = INVALID_GRAPHICS_HANDLE;
static GraphicsHandle g_pixelShader = INVALID_GRAPHICS_HANDLE;
static GraphicsHandle g_pipeline = INVALID_GRAPHICS_HANDLE;

static GraphicsHandle g_constantBuffer = INVALID_GRAPHICS_HANDLE;
static GraphicsHandle g_modelBuffer = INVALID_GRAPHICS_HANDLE;

static GraphicsHandle g_resources = INVALID_GRAPHICS_HANDLE;
static GraphicsHandle g_renderTarget = INVALID_GRAPHICS_HANDLE;
static GraphicsHandle g_renderTargetIDs = INVALID_GRAPHICS_HANDLE;
static GraphicsHandle g_depthStencil = INVALID_GRAPHICS_HANDLE;

struct SceneConstantData
{
    Mat4 viewProjMtx = Mat4::Identity();
};

struct SceneModelData
{
    Mat4 worldMeshMtx = Mat4::Identity();
    EntityId entityId = INVALID_ENTITY_ID;
};

struct SceneDrawCommandData
{
    SceneModelData model;
    
    GraphicsHandle vbuffers = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle ibuffer = INVALID_GRAPHICS_HANDLE;
    u32 numIndices = 0;
};

static List<SceneDrawCommandData> g_drawCmds;

void SceneView::Initialize()
{
    for (const char* axis : { "X", "Y", "Z" })
    {
        Data::Declare<float>(String("Scene View Cam Pos ") + axis, 0.0f, DataTarget::EDITOR, "Where the scene view's camera was left.");
        Data::Declare<float>(String("Scene View Cam Rot ") + axis, 0.0f, DataTarget::EDITOR, "Where the scene view's camera was left looking, in degrees.");
    }
    Data::Declare<float>("Scene View Cam Look Speed", 0.5f, DataTarget::EDITOR, "How fast the fly camera turns with the mouse.");
    Data::Declare<float>("Scene View Cam Move Speed", 25.0f, DataTarget::EDITOR, "How fast the fly camera moves, in metres a second (the mouse wheel scales it while flying).");

    f32 cpx = Data::GetFloat("Scene View Cam Pos X", 0, DataTarget::EDITOR);
    f32 cpy = Data::GetFloat("Scene View Cam Pos Y", 0, DataTarget::EDITOR);
    f32 cpz = Data::GetFloat("Scene View Cam Pos Z", 0, DataTarget::EDITOR);

    g_eulerAngles.x = Data::GetFloat("Scene View Cam Rot X", 0, DataTarget::EDITOR);
    g_eulerAngles.y = Data::GetFloat("Scene View Cam Rot Y", 0, DataTarget::EDITOR);
    g_eulerAngles.z = Data::GetFloat("Scene View Cam Rot Z", 0, DataTarget::EDITOR);

    g_sceneTrx.SetPosition(Vec3(cpx, cpy, cpz));
    g_sceneTrx.SetRotation(Quat::Euler(g_eulerAngles.x, g_eulerAngles.y, g_eulerAngles.z));

    LoadViewSettings();

    // Create shaders
    {
        static const char* vsrc =
            "layout (location = 0) in vec3 Position;\n"
            "layout (std140) uniform ConstantBuffer\n"
            "{\n"
            "   mat4 ViewProjMtx;\n"
            "};\n"
            "layout (std140) uniform ModelBuffer\n"
            "{\n"
            "   mat4 WorldMeshMtx;\n"
            "   uvec2 EntityID; \n"
            "};\n"
            "flat out uvec2 Frag_EntityID;\n"
            "void main()\n"
            "{\n"
            "   gl_Position = ViewProjMtx * WorldMeshMtx * vec4(Position, 1.0);\n"
            "   Frag_EntityID = EntityID;\n"
            "};";

        static const char* psrc =
            "layout (location = 0) out uvec2 Out_Color;\n"
            "flat in uvec2 Frag_EntityID;\n"
            "void main()\n"
            "{\n"
            "   Out_Color = Frag_EntityID;\n"
            "};";

        ShaderInfo info;

        info.shaderType = ShaderType::VERTEX;
        info.source = vsrc;
        g_vertShader = Graphics::CreateShader(info);

        info.shaderType = ShaderType::PIXEL;
        info.source = psrc;
        g_pixelShader = Graphics::CreateShader(info);
    }

    // Create pipeline
    {
        PipelineInfo info;

        info.numRenderTargets = 1;
        info.renderTargetFormats[0] = Graphics::GetColorBufferFormat();
        info.depthStencilFormat = Graphics::GetDepthBufferFormat();

        info.topology = PipelineTopology::TRIANGLES;
        info.faceCull = PipelineFaceCull::CCW;
        info.depthEnable = true;

        LayoutElement layoutElems[] =
        {
            LayoutElement { 0, 0, 3, GraphicsValueType::FLOAT32, false, 0, 0 }
        };

        info.layoutElements = layoutElems;
        info.numElements = 1;

        info.vertShader = g_vertShader;
        info.pixelShader = g_pixelShader;

        g_pipeline = Graphics::CreatePipeline(info);
    }

    // Create buffers
    {
        BufferInfo info;

        info.type = BufferType::UNIFORM_BUFFER;
        info.usage = BufferUsage::DYNAMIC;
        info.access = BufferAccess::WRITE;
        g_constantBuffer = Graphics::CreateBuffer(info);

        info.type = BufferType::UNIFORM_BUFFER;
        info.usage = BufferUsage::DYNAMIC;
        info.access = BufferAccess::WRITE;
        g_modelBuffer = Graphics::CreateBuffer(info);
    }

    // Create resources
    {
        ResourceBindingElement resourceElems[] =
        {
            ResourceBindingElement { ShaderType::VERTEX, "ConstantBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::VERTEX, "ModelBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC }
        };

        ResourceBindingInfo resourceBindingInfo;
        resourceBindingInfo.resources = resourceElems;
        resourceBindingInfo.numResources = 2;

        g_resources = Graphics::CreateResourceBinding(resourceBindingInfo);
        Graphics::BindResource(g_resources, "ConstantBuffer", g_constantBuffer);
        Graphics::BindResource(g_resources, "ModelBuffer", g_modelBuffer);
    }
}

void SceneView::Shutdown()
{
    const auto& cp = g_sceneTrx.GetPosition();

    Data::SetFloat("Scene View Cam Pos X", cp.x, DataTarget::EDITOR);
    Data::SetFloat("Scene View Cam Pos Y", cp.y, DataTarget::EDITOR);
    Data::SetFloat("Scene View Cam Pos Z", cp.z, DataTarget::EDITOR);

    Data::SetFloat("Scene View Cam Rot X", g_eulerAngles.x, DataTarget::EDITOR);
    Data::SetFloat("Scene View Cam Rot Y", g_eulerAngles.y, DataTarget::EDITOR);
    Data::SetFloat("Scene View Cam Rot Z", g_eulerAngles.z, DataTarget::EDITOR);

    SaveViewSettings();
}

static bool g_flying = false; // right mouse held, started over the scene view

// Scene camera, like Unity's and Unreal's: hold the right mouse button to look around and fly
// with WASD / QE (the wheel sets the speed, Shift is faster). Without it, the wheel moves
// forward and back and the middle button pans. It keeps flying when the cursor leaves the
// view, until the button is released.
static void Update(bool hovered)
{
    const ImGuiIO& io = ImGui::GetIO();
    Vec3 targetVelocity = Vec3(0, 0, 0);

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
    {
        g_flying = true;
        ImGui::SetWindowFocus();
        Window::SetCursorMode(CursorMode::DISABLED); // hidden, and the mouse never runs out of room
    }
    if (g_flying && !ImGui::IsMouseDown(ImGuiMouseButton_Right))
    {
        g_flying = false;
        Window::SetCursorMode(CursorMode::NORMAL);
    }

    if (g_flying)
    {
        f32 s = Data::GetFloat("Scene View Cam Look Speed", 0.5f, DataTarget::EDITOR);
        g_eulerAngles += Vec3(io.MouseDelta.y * s, -io.MouseDelta.x * s, 0);
        g_eulerAngles.x = Math::Clamp(g_eulerAngles.x, -89.0f, 89.0f);
        g_eulerAngles.y = std::remainder(g_eulerAngles.y, 360.0f); // keep yaw bounded
        g_sceneTrx.SetRotation(Quat::Euler(g_eulerAngles.x, g_eulerAngles.y, g_eulerAngles.z));

        if (io.MouseWheel != 0.0f)
            g_camSpeedScale = Math::Clamp(g_camSpeedScale * (io.MouseWheel > 0.0f ? 1.2f : 1.0f / 1.2f), 0.1f, 10.0f);

        Vec3 move = Vec3(0, 0, 0);
        if (ImGui::IsKeyDown(ImGuiKey_W) || ImGui::IsKeyDown(ImGuiKey_UpArrow))
            move.z = 1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_S) || ImGui::IsKeyDown(ImGuiKey_DownArrow))
            move.z = -1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_Q))
            move.y = -1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_E))
            move.y = 1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_D) || ImGui::IsKeyDown(ImGuiKey_RightArrow))
            move.x = -1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_A) || ImGui::IsKeyDown(ImGuiKey_LeftArrow))
            move.x = 1.0f;

        f32 lsq = move.SqrMagnitude();
        if (lsq > 1)
            Vec3::Normalize(move);

        f32 speed = Data::GetFloat("Scene View Cam Move Speed", 25.f, DataTarget::EDITOR) * g_camSpeedScale;
        if (io.KeyShift)
            speed *= 3.0f;
        targetVelocity = g_sceneTrx.GetRotation() * (move * speed);
    }
    else if (hovered)
    {
        // Wheel: step forward / back
        if (io.MouseWheel != 0.0f)
        {
            const f32 step = 2.0f * g_camSpeedScale * (io.KeyShift ? 3.0f : 1.0f);
            g_sceneTrx.SetPosition(g_sceneTrx.GetPosition() + g_sceneTrx.GetRotation() * Vec3::Forward() * (io.MouseWheel * step));
        }

        // Middle button: pan
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle))
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            const f32 pan = 0.03f * g_camSpeedScale;
            g_sceneTrx.SetPosition(g_sceneTrx.GetPosition() + g_sceneTrx.GetRotation() * Vec3(io.MouseDelta.x * pan, io.MouseDelta.y * pan, 0));
        }
    }

    // Ease towards the target velocity so starts and stops feel smooth
    // (frame-rate independent exponential smoothing).
    const f32 dt = Time::GetUnscaledDeltaTime(); // not slowed or frozen by the game's Time.scale
    const f32 t = 1.0f - std::exp(-12.0f * dt);
    g_camVelocity = g_camVelocity + (targetVelocity - g_camVelocity) * t;
    g_sceneTrx.SetPosition(g_sceneTrx.GetPosition() + g_camVelocity * dt);

    g_sceneTrx.Update();
    g_sceneCam.SetView(Mat4::LookAt(g_sceneTrx.GetPosition(), g_sceneTrx.GetPosition() + (g_sceneTrx.GetRotation() * Vec3::Forward()), Vec3::Up()));
}

// Each mesh's edges, once (shared edges once), as pairs of vertex indices.
static Vec3 TransformPoint(const Mat4& m, const Vec3& p);

static const List<u32>& MeshEdges(const Mesh& mesh)
{
    static std::unordered_map<const Mesh*, List<u32>> s_edges;
    auto it = s_edges.find(&mesh);
    if (it != s_edges.end() && !(it->second.empty() && !mesh.GetTriangles().empty()))
        return it->second;

    List<u32>& edges = s_edges[&mesh];
    edges.clear();
    std::unordered_set<u64> seen;
    const auto& tris = mesh.GetTriangles();
    for (SizeType i = 0; i + 2 < tris.size(); i += 3)
    {
        for (int e = 0; e < 3; ++e)
        {
            u32 a = tris[i + e], b = tris[i + (e + 1) % 3];
            if (a > b) std::swap(a, b);
            if (seen.insert(((u64)a << 32) | b).second)
            {
                edges.push_back(a);
                edges.push_back(b);
            }
        }
    }
    return edges;
}

// The edges of every mesh near enough to matter, as debug lines for this frame.
static void QueueWireframe(bool overShaded)
{
    PROFILE_SCOPE("Scene Wireframe", ProfileCategory::EDITOR);
    const u32 color = overShaded ? 0x59000000 : 0xC8A0D0FF; // ARGB: faint black over shading, light blue alone
    const Vec3 eye = g_sceneTrx.GetPosition();
    const f32 range = 150.0f;
    u32 count = 0;

    static List<Vec3> skinned; // an animated mesh's vertices in its current pose (world space)

    EntityManager::ForEach<Transform, MeshFilter>(
        [&](Entity entity, const Transform& trx, const MeshFilter& mf)
        {
            const Vec3 d = trx.GetPosition() - eye;
            if (Vec3::Dot(d, d) > range * range)
                return;
            const List<Mat4>* pose = entity.HasComponent<Animator>() ? &entity.GetComponent<Animator>().GetSkinMatrices() : nullptr;
            for (const auto& mesh : mf.GetMeshes())
            {
                if (!mesh.IsValid())
                    continue;
                const auto& data = mesh.GetData();
                const auto& verts = data.GetVertices();
                const List<u32>& edges = MeshEdges(data);
                const Mat4 m = trx.GetMatrix() * data.GetMatrix();

                // Skinned on the CPU like the shaders do it (world * bones * mesh), so the edges
                // follow the animation rather than showing the bind pose.
                const auto& bones = data.GetBones();
                const auto& weights = data.GetWeights();
                const bool skin = pose && !pose->empty() && bones.size() == verts.size() && weights.size() == verts.size();
                if (skin)
                {
                    const Mat4 world = trx.GetMatrix();
                    const Mat4 meshMtx = data.GetMatrix();
                    skinned.resize(verts.size());
                    for (SizeType v = 0; v < verts.size(); ++v)
                    {
                        const Vec4& w = weights[v];
                        if (w.x + w.y + w.z + w.w <= 0.01f)
                        {
                            skinned[v] = TransformPoint(m, verts[v]);
                            continue;
                        }
                        const Vec3 local = TransformPoint(meshMtx, verts[v]);
                        Vec3 sum(0, 0, 0);
                        for (int k = 0; k < 4; ++k)
                        {
                            const i32 b = bones[v][k];
                            if (b < 0 || (SizeType)b >= pose->size() || w[k] == 0.0f)
                                continue;
                            const Vec3 p = TransformPoint((*pose)[(SizeType)b], local);
                            sum = Vec3(sum.x + p.x * w[k], sum.y + p.y * w[k], sum.z + p.z * w[k]);
                        }
                        skinned[v] = TransformPoint(world, sum);
                    }
                }

                for (SizeType i = 0; i + 1 < edges.size(); i += 2)
                {
                    if (edges[i] >= verts.size() || edges[i + 1] >= verts.size())
                        continue;
                    if (skin)
                        Graphics::DebugLine(skinned[edges[i]], skinned[edges[i + 1]], color);
                    else
                        Graphics::DebugLine(TransformPoint(m, verts[edges[i]]), TransformPoint(m, verts[edges[i + 1]]), color);
                }
                count += (u32)(edges.size() / 2);
            }
        });
    g_stats.wireEdges = count;
}

// A ground grid at y = 0, in decimal steps picked from the camera's height: as the camera
// rises, the finest lines fade out and the next coarser step fades in, so the spacing on
// screen stays about the same. Each step reaches further than the one below it and fades out
// towards the horizon, and the X and Z axes are tinted red and blue.
// The navigation mesh's polygons, lifted a little off the floor so they don't z-fight with it.
static void QueueNavmesh()
{
    static List<Vec3> inner, outline;
    if (!Navigation::GetDebugLines(inner, outline))
        return;
    const Vec3 lift(0.0f, 0.04f, 0.0f);
    for (size_t i = 0; i + 1 < inner.size(); i += 2)
        Graphics::DebugLine(inner[i] + lift, inner[i + 1] + lift, 0x6020C0E0);
    for (size_t i = 0; i + 1 < outline.size(); i += 2)
        Graphics::DebugLine(outline[i] + lift, outline[i + 1] + lift, 0xFF30E0FF);
}

static void QueueGrid()
{
    const Vec3 eye = g_sceneTrx.GetPosition();
    const f32 height = std::max(std::fabs(eye.y), 1.0f);
    const f32 lod = std::log10(height * 0.4f);
    const f32 level = std::floor(lod);
    const f32 f = lod - level;                  // 0..1 through this decade
    const f32 baseStep = std::pow(10.0f, level);

    const f32 MINOR = 0.10f, MAJOR = 0.22f;     // alpha of the fine and the coarse lines
    const f32 alphas[3] = {
        MINOR * (1.0f - f),
        MINOR + (MAJOR - MINOR) * (1.0f - f),
        std::max(MINOR + (MAJOR - MINOR) * (1.0f - f), MAJOR * f) };

    const f32 far = 900.0f;
    const i32 halfCount = 60;                   // lines each side of the camera, per step
    const i32 segments = 24;                    // per line, so each piece can fade on its own

    // In the shaded views lines are drawn into the linear HDR image before it's tonemapped, and
    // the gamma curve would lift faint lines a lot (alpha 0.1 over black shows at about 37%).
    // Darkening the colour by alpha^0.6 there brings them back to about the intended strength.
    const bool hdr = g_viewMode == VIEW_SHADED || g_viewMode == VIEW_SHADED_WIREFRAME;
    auto argb = [hdr](f32 alpha, u32 rgb)
    {
        alpha = Math::Clamp(alpha, 0.0f, 1.0f);
        if (hdr)
        {
            const f32 k = std::pow(alpha, 0.6f);
            const u32 r = (u32)(((rgb >> 16) & 0xFF) * k), g = (u32)(((rgb >> 8) & 0xFF) * k), b = (u32)((rgb & 0xFF) * k);
            rgb = (r << 16) | (g << 8) | b;
        }
        return ((u32)(alpha * 255.0f) << 24) | rgb;
    };

    for (i32 k = 0; k < 3; ++k)
    {
        const f32 step = baseStep * std::pow(10.0f, (f32)k);
        const f32 coarser = step * 10.0f;
        const f32 radius = std::min(step * halfCount, far);
        if (alphas[k] <= 0.004f || radius < step)
            continue;
        const f32 cx = std::round(eye.x / step) * step, cz = std::round(eye.z / step) * step;
        const i32 count = (i32)(radius / step);

        for (i32 axis = 0; axis < 2; ++axis)
        {
            for (i32 i = -count; i <= count; ++i)
            {
                const f32 c = (axis == 0 ? cx : cz) + i * step;
                // Lines on a coarser step are drawn by that step (k < 2), and brighter.
                if (k < 2 && std::fabs(std::remainder(c, coarser)) < step * 0.01f)
                    continue;
                u32 rgb = 0xFFFFFF;
                f32 alpha = alphas[k];
                if (std::fabs(c) < step * 0.01f)
                {
                    rgb = axis == 0 ? 0x5A8CFF : 0xFF5A5A; // x = 0: the Z axis (blue); z = 0: the X axis (red)
                    alpha = std::max(alpha, 0.35f);
                }

                const f32 from = (axis == 0 ? cz : cx) - radius, length = radius * 2.0f;
                for (i32 sgm = 0; sgm < segments; ++sgm)
                {
                    const f32 a = from + length * sgm / segments, b = from + length * (sgm + 1) / segments;
                    const Vec3 pa = axis == 0 ? Vec3(c, 0, a) : Vec3(a, 0, c);
                    const Vec3 pb = axis == 0 ? Vec3(c, 0, b) : Vec3(b, 0, c);
                    const Vec3 mid = (pa + pb) * 0.5f - eye;
                    const f32 d = std::sqrt(Vec3::Dot(mid, mid));
                    const f32 t = Math::Clamp((d - radius * 0.25f) / (radius * 0.75f), 0.0f, 1.0f);
                    // Fades with distance, and as the view grazes the ground towards the horizon.
                    const f32 g = Math::Clamp((height / std::max(d, 0.001f) - 0.03f) / 0.22f, 0.0f, 1.0f);
                    const f32 fade = (1.0f - t * t * (3.0f - 2.0f * t)) * (g * g * (3.0f - 2.0f * g));
                    if (alpha * fade > 0.004f)
                        Graphics::DebugLine(pa, pb, argb(alpha * fade, rgb));
                }
            }
        }
    }
}

static void Render(const ImVec2& size)
{
    if (g_sceneSize.x != size.x || g_sceneSize.y != size.y)
    {
        g_sceneSize = size;
        g_sceneSize.x = Math::Max(1.f, g_sceneSize.x);
        g_sceneSize.y = Math::Max(1.f, g_sceneSize.y);

        g_sceneCam.SetFov(60);
        g_sceneCam.SetAspect(g_sceneSize.x / g_sceneSize.y);
        g_sceneCam.SetZNear(0.1f);
        g_sceneCam.SetZFar(1000.0f);

        // Check if there are old render targets
        if (g_renderTargetIDs != INVALID_GRAPHICS_HANDLE)
            Graphics::DestroyTexture(g_renderTargetIDs);

        if (g_renderTarget != INVALID_GRAPHICS_HANDLE)
            Graphics::DestroyTexture(g_renderTarget);

        if (g_depthStencil != INVALID_GRAPHICS_HANDLE)
            Graphics::DestroyTexture(g_depthStencil);

        // Create render targets
        {
            TextureInfo info;
            info.width = (u32)g_sceneSize.x;
            info.height = (u32)g_sceneSize.y;

            info.format = TextureFormat::RG32_UINT;
            info.flags = TextureFlags::SHADER_RESOURCE | TextureFlags::RENDER_TARGET;
            g_renderTargetIDs = Graphics::CreateTexture(info);

            info.format = TextureFormat::RGBA8_UNORM;
            info.flags = TextureFlags::SHADER_RESOURCE | TextureFlags::RENDER_TARGET;
            g_renderTarget = Graphics::CreateTexture(info);

            info.format = TextureFormat::D24_UNORM_S8_UINT;
            info.flags = TextureFlags::DEPTH_STENCIL | TextureFlags::SHADER_RESOURCE; // pipelines may read it (RenderContext::GetDepth)
            g_depthStencil = Graphics::CreateTexture(info);
        }
    }

    g_sceneCam.Update();

    Dynamics::SyncWithScene();

    auto& renderer = SystemManager::GetSystem<Renderer>();
    renderer.UpdateAnimators();
    renderer.UpdateCameras();
    renderer.UpdateLights();
    // While editing, the selected particle system plays (the game's own run plays them all).
    if (!Toolbar::IsPlaying())
    {
        const ObjectRef sel = Selection::GetSelected();
        const EntityId selectedEntity = sel.Is<Entity>() ? sel.As<Entity>()->GetId() : INVALID_ENTITY_ID;
        Particles::SimulateInEditor(selectedEntity, Time::GetUnscaledDeltaTime());
    }
    renderer.CollectDrawCommands();

    g_drawCmds.clear();

    EntityManager::ForEach<Transform, MeshFilter>(
        [&](Entity entity, const Transform& trx, const MeshFilter& mf)
        {
            for (const auto& mesh : mf.GetMeshes())
            {
                if (!mesh) continue;
                const auto& meshData = mesh.GetData();

                SceneDrawCommandData cmd;
                cmd.model.worldMeshMtx = trx.GetMatrix() * meshData.GetMatrix();
                cmd.model.entityId = entity.GetId();
                cmd.vbuffers = meshData.GetVertexBuffers();
                cmd.ibuffer = meshData.GetIndexBuffer();
                cmd.numIndices = static_cast<u32>(meshData.GetTriangles().size());

                g_drawCmds.emplace_back(cmd);
            }
        });

    // Queue the debug lines first: the render pipeline draws them with the scene.
    Physics::SetDebugDraw(g_viewMode == VIEW_COLLIDERS);
    Physics::DebugDraw();
    if (g_navmeshDebugDraw)
        QueueNavmesh();
    g_stats.wireEdges = 0;
    if (g_viewMode == VIEW_WIREFRAME || g_viewMode == VIEW_SHADED_WIREFRAME)
        QueueWireframe(g_viewMode == VIEW_SHADED_WIREFRAME);
    if (g_gizmos.show && g_gizmos.grid)
        QueueGrid();
    Graphics::UpdateDebugLines();
    const GraphicsStats before = Graphics::GetStats();

    // The project's render pipeline draws the scene view too, like the game's cameras.
    RenderView view;
    view.position = g_sceneTrx.GetPosition();
    view.viewMtx = g_sceneCam.GetView();
    view.projMtx = g_sceneCam.GetProjection();
    view.viewProjMtx = g_sceneCam.GetViewProjection();
    view.width = (u32)g_sceneSize.x;
    view.height = (u32)g_sceneSize.y;
    view.target = g_renderTarget;
    view.depth = g_depthStencil;
    view.sceneView = true;
    switch (g_viewMode)
    {
    case VIEW_WIREFRAME: view.debugMode = ViewDebugMode::WIREFRAME; break;
    case VIEW_NORMALS: view.debugMode = ViewDebugMode::NORMALS; break;
    case VIEW_UVS: view.debugMode = ViewDebugMode::UVS; break;
    case VIEW_UNSHADED: view.debugMode = ViewDebugMode::UNSHADED; break;
    case VIEW_COLLIDERS: view.debugMode = ViewDebugMode::COLLIDERS; break;
    default: view.debugMode = ViewDebugMode::NONE; break;
    }
    renderer.RenderView(view);
    g_stats.drawCalls = Graphics::GetStats().drawCalls - before.drawCalls;
    g_stats.triangles = Graphics::GetStats().triangles - before.triangles;

    // Render to the ID render target
    Graphics::SetRenderTarget(g_renderTargetIDs, g_depthStencil);

    Graphics::SetPipeline(g_pipeline);
    const f32 clearIds[] = { 0, 0, 0, 1 };
    Graphics::ClearRenderTarget(g_renderTargetIDs, clearIds);
    Graphics::ClearDepthStencil(g_depthStencil, GraphicsClearFlags::DEPTH, 1.0f, 0);

    BufferData bufferData;
    SceneConstantData constants;
    constants.viewProjMtx = g_sceneCam.GetViewProjection();
    bufferData.dataSize = sizeof(SceneConstantData);
    bufferData.pData = &constants;
    Graphics::UpdateBuffer(g_constantBuffer, bufferData);

    for (auto& cmd : g_drawCmds)
    {
        bufferData.dataSize = sizeof(SceneModelData);
        bufferData.pData = &cmd.model;
        Graphics::UpdateBuffer(g_modelBuffer, bufferData);
        
        const u64 offset = 0;
        renderer.DrawCommand(g_pipeline, 1, &g_resources, 1, &cmd.vbuffers, &offset, cmd.ibuffer, cmd.numIndices);
    }
}

// ---------------------------------------------------------------------------------------------
// Objects without a mesh (lights, cameras, sounds, bare colliders, empties) don't show up in the
// ID target, so the scene view draws an icon for each, outlines their collider, and picks them
// by icon or by ray against that box.

struct SceneMarker
{
    EntityId id = INVALID_ENTITY_ID;
    ImVec2 screen;  // icon centre
    f32 depth = 0;  // clip w: distance along the view
};

static List<SceneMarker> g_markers; // rebuilt every frame, reused (no allocations once grown)

static constexpr f32 MARKER_RADIUS = 11.0f;
static f32 MarkerRadius() { return MARKER_RADIUS * g_gizmos.iconScale; }

static Vec4 ToClip(const Mat4& m, const Vec3& p)
{
    return Vec4(
        m.basis[0].x * p.x + m.basis[1].x * p.y + m.basis[2].x * p.z + m.basis[3].x,
        m.basis[0].y * p.x + m.basis[1].y * p.y + m.basis[2].y * p.z + m.basis[3].y,
        m.basis[0].z * p.x + m.basis[1].z * p.y + m.basis[2].z * p.z + m.basis[3].z,
        m.basis[0].w * p.x + m.basis[1].w * p.y + m.basis[2].w * p.z + m.basis[3].w);
}

static Vec3 TransformPoint(const Mat4& m, const Vec3& p)
{
    return Vec3(
        m.basis[0].x * p.x + m.basis[1].x * p.y + m.basis[2].x * p.z + m.basis[3].x,
        m.basis[0].y * p.x + m.basis[1].y * p.y + m.basis[2].y * p.z + m.basis[3].y,
        m.basis[0].z * p.x + m.basis[1].z * p.y + m.basis[2].z * p.z + m.basis[3].z);
}

static Vec3 TransformDir(const Mat4& m, const Vec3& d)
{
    return Vec3(
        m.basis[0].x * d.x + m.basis[1].x * d.y + m.basis[2].x * d.z,
        m.basis[0].y * d.x + m.basis[1].y * d.y + m.basis[2].y * d.z,
        m.basis[0].z * d.x + m.basis[1].z * d.y + m.basis[2].z * d.z);
}

static ImVec2 ClipToScreen(const Vec4& c, const ImVec2& origin, const ImVec2& size)
{
    return ImVec2(origin.x + (c.x / c.w * 0.5f + 0.5f) * size.x, origin.y + (0.5f - c.y / c.w * 0.5f) * size.y);
}

static MarkerKind GetMarkerKind(Entity e)
{
    if (e.HasComponent<Camera>()) return MARKER_CAMERA;
    if (e.HasComponent<Light>()) return MARKER_LIGHT;
    if (e.HasComponent<AudioSource>()) return MARKER_AUDIO;
    if (e.HasComponent<AudioListener>()) return MARKER_LISTENER;
    if (e.HasComponent<ParticleSystem>()) return MARKER_PARTICLES;
    if (e.HasComponent<Spline>()) return MARKER_SPLINE;
    if (e.HasComponent<CharacterController>()) return MARKER_CHARACTER;
    if (e.HasComponent<Collider>()) return MARKER_COLLIDER;
    return MARKER_EMPTY;
}

// A segment of a world-space box edge, clipped against the near side of the camera.
static void DrawClippedLine(ImDrawList* dl, const Mat4& vp, const Vec3& a, const Vec3& b, const ImVec2& origin, const ImVec2& size, ImU32 col, f32 thickness)
{
    Vec4 ca = ToClip(vp, a), cb = ToClip(vp, b);
    const f32 eps = 0.01f;
    if (ca.w < eps && cb.w < eps)
        return;
    if (ca.w < eps || cb.w < eps)
    {
        const f32 t = (eps - ca.w) / (cb.w - ca.w);
        Vec4 cut(ca.x + (cb.x - ca.x) * t, ca.y + (cb.y - ca.y) * t, ca.z + (cb.z - ca.z) * t, eps);
        (ca.w < eps ? ca : cb) = cut;
    }
    dl->AddLine(ClipToScreen(ca, origin, size), ClipToScreen(cb, origin, size), col, thickness);
}

static void DrawBox(ImDrawList* dl, const Mat4& vp, const Mat4& frame, const Vec3& mn, const Vec3& mx, const ImVec2& origin, const ImVec2& size, ImU32 col, f32 thickness)
{
    Vec3 c[8];
    for (i32 i = 0; i < 8; ++i)
        c[i] = TransformPoint(frame, Vec3((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z));
    static const i32 edges[12][2] = { {0,1},{2,3},{4,5},{6,7}, {0,2},{1,3},{4,6},{5,7}, {0,4},{1,5},{2,6},{3,7} };
    for (const auto& e : edges)
        DrawClippedLine(dl, vp, c[e[0]], c[e[1]], origin, size, col, thickness);
}

// Three great circles of a sphere, enough to read its size from any side.
static void DrawSphere(ImDrawList* dl, const Mat4& vp, const Vec3& c, f32 r, const ImVec2& origin, const ImVec2& size, ImU32 col, f32 thickness)
{
    if (r <= 0.0f)
        return;
    const i32 segments = 48;
    for (i32 axis = 0; axis < 3; ++axis)
    {
        Vec3 prev;
        for (i32 i = 0; i <= segments; ++i)
        {
            const f32 a = (f32)i / segments * 6.2831853f;
            const f32 u = std::cos(a) * r, v = std::sin(a) * r;
            const Vec3 p = axis == 0 ? Vec3(c.x + u, c.y + v, c.z) : axis == 1 ? Vec3(c.x + u, c.y, c.z + v) : Vec3(c.x, c.y + u, c.z + v);
            if (i > 0)
                DrawClippedLine(dl, vp, prev, p, origin, size, col, thickness);
            prev = p;
        }
    }
}

// Icons for every object without a mesh, and the outline of its collider; the selected one
// (mesh or not) gets its collider outlined in the selection colour.
static void DrawMarkers(const ImVec2& origin, const ImVec2& size, EntityId selectedId)
{
    PROFILE_SCOPE("Scene Markers", ProfileCategory::EDITOR);
    g_markers.clear();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);

    const Mat4& vp = g_sceneCam.GetViewProjection();
    const ImU32 boxCol = IM_COL32(90, 220, 140, 150);
    const ImU32 selCol = IM_COL32(255, 200, 60, 255);

    const f32 radius = MarkerRadius();
    EntityManager::ForEach<Transform>(
        [&](const Entity& entity, Transform& trx)
        {
            const bool selected = entity.GetId() == selectedId;
            const bool meshless = !GameObjectBase::HasVisibleMesh(entity);

            // A spatial sound's range: where it starts to fade and where it can't be heard.
            if (entity.HasComponent<AudioSource>() && (selected || g_gizmos.audioRanges))
            {
                const AudioSource& src = entity.GetComponent<AudioSource>();
                if (src.GetSpatial())
                {
                    DrawSphere(dl, vp, trx.GetPosition(), src.GetMinDistance(), origin, size, IM_COL32(120, 200, 255, selected ? 200 : 90), 1.0f);
                    DrawSphere(dl, vp, trx.GetPosition(), src.GetMaxDistance(), origin, size, IM_COL32(120, 200, 255, selected ? 110 : 50), 1.0f);
                }
            }

            // The selected particle system's emitter shapes.
            if (selected && entity.HasComponent<ParticleSystem>())
            {
                const ParticleSystem& ps = entity.GetComponent<ParticleSystem>();
                if (ps.GetEffect())
                {
                    List<Vec3> lines;
                    for (const auto& e : ps.GetEffect().GetData().emitters)
                        if (e.enabled)
                            ParticleInspector::ShapeOutline(e, trx.GetMatrix(), lines);
                    for (SizeType i = 0; i + 1 < lines.size(); i += 2)
                        DrawClippedLine(dl, vp, lines[i], lines[i + 1], origin, size, IM_COL32(120, 200, 255, 170), 1.0f);
                }
            }

            if (!meshless && !selected)
                return;

            Mat4 frame;
            Vec3 mn, mx;
            if ((selected ? g_gizmos.selection : g_gizmos.colliders) && GameObjectBase::GetColliderBox(entity, frame, mn, mx))
                DrawBox(dl, vp, frame, mn, mx, origin, size, selected ? selCol : boxCol, selected ? 2.0f : 1.0f);

            if (!meshless || !g_gizmos.icons || !g_gizmos.kinds[GetMarkerKind(entity)])
                return;

            const Vec4 c = ToClip(vp, trx.GetPosition());
            if (c.w <= 0.01f)
                return;
            const ImVec2 p = ClipToScreen(c, origin, size);
            if (p.x < origin.x - radius || p.y < origin.y - radius || p.x > origin.x + size.x + radius || p.y > origin.y + size.y + radius)
                return;

            SceneMarker m;
            m.id = entity.GetId();
            m.screen = p;
            m.depth = c.w;
            g_markers.push_back(m);
        });

    // Far ones first, so near icons draw on top.
    std::sort(g_markers.begin(), g_markers.end(), [](const SceneMarker& a, const SceneMarker& b) { return a.depth > b.depth; });

    ImFont* font = ImGui::GetFont();
    const f32 fontSize = ImGui::GetFontSize() * 1.1f * g_gizmos.iconScale;
    for (const auto& m : g_markers)
    {
        const bool selected = m.id == selectedId;
        const char* icon = MARKER_ICONS[GetMarkerKind(Entity(m.id))];
        const ImVec2 ts = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, icon);
        dl->AddCircleFilled(m.screen, radius, selected ? IM_COL32(120, 90, 20, 220) : IM_COL32(20, 20, 24, 190));
        dl->AddCircle(m.screen, radius, selected ? selCol : IM_COL32(200, 200, 200, 160));
        dl->AddText(font, fontSize, ImVec2(m.screen.x - ts.x * 0.5f, m.screen.y - ts.y * 0.5f), selected ? selCol : IM_COL32(235, 235, 235, 255), icon);
    }

    dl->PopClipRect();
}

// The marker under the mouse, nearest the camera first.
static EntityId PickMarker(const ImVec2& mouse)
{
    for (auto it = g_markers.rbegin(); it != g_markers.rend(); ++it)
    {
        const f32 dx = mouse.x - it->screen.x, dy = mouse.y - it->screen.y;
        if (dx * dx + dy * dy <= MarkerRadius() * MarkerRadius())
            return it->id;
    }
    return INVALID_ENTITY_ID;
}

// Where the ray o + t*d enters the box [mn, mx] in frame (any affine frame: t stays in world
// units of d). False when it misses, or starts inside it.
static bool RayBox(const Vec3& o, const Vec3& d, const Mat4& frame, const Vec3& mn, const Vec3& mx, f32& tEnter)
{
    const Mat4 inv = frame.Inverse();
    const Vec3 lo = TransformPoint(inv, o), ld = TransformDir(inv, d);
    f32 t0 = -FLT_MAX, t1 = FLT_MAX;
    for (i32 i = 0; i < 3; ++i)
    {
        if (std::fabs(ld[i]) < 1e-8f)
        {
            if (lo[i] < mn[i] || lo[i] > mx[i])
                return false;
            continue;
        }
        f32 a = (mn[i] - lo[i]) / ld[i], b = (mx[i] - lo[i]) / ld[i];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        if (t0 > t1)
            return false;
    }
    if (t0 <= 0.0f)
        return false;
    tEnter = t0;
    return true;
}

// The view ray through a point of the scene image (in pixels from its top-left).
static void MouseRay(f32 px, f32 py, const ImVec2& size, Vec3& origin, Vec3& dir)
{
    const f32 nx = px / size.x * 2.0f - 1.0f, ny = 1.0f - py / size.y * 2.0f;
    const Mat4& inv = g_sceneCam.GetInvViewProjection();
    const Vec4 n = ToClip(inv, Vec3(nx, ny, -1.0f));
    const Vec4 f = ToClip(inv, Vec3(nx, ny, 1.0f));
    origin = Vec3(n.x / n.w, n.y / n.w, n.z / n.w);
    dir = Vec3(f.x / f.w, f.y / f.w, f.z / f.w) - origin;
    Vec3::Normalize(dir);
}

// The nearest meshless object whose collider box the ray enters, and how far along.
static EntityId PickMeshlessBox(const Vec3& o, const Vec3& d, f32& bestT)
{
    EntityId best = INVALID_ENTITY_ID;
    bestT = FLT_MAX;
    EntityManager::ForEach<Transform, Collider>(
        [&](const Entity& entity, Transform&, Collider&)
        {
            if (GameObjectBase::HasVisibleMesh(entity))
                return;
            Mat4 frame;
            Vec3 mn, mx;
            f32 t;
            if (GameObjectBase::GetColliderBox(entity, frame, mn, mx) && RayBox(o, d, frame, mn, mx, t) && t < bestT)
            {
                bestT = t;
                best = entity.GetId();
            }
        });
    return best;
}

// How far along the ray the picked mesh object's meshes start (their boxes, so a bit early).
static f32 MeshDistance(Entity entity, const Vec3& o, const Vec3& d)
{
    f32 best = FLT_MAX;
    if (!entity.IsValid() || !entity.HasComponent<MeshFilter>() || !entity.HasComponent<Transform>())
        return best;
    const Mat4& world = entity.GetComponent<Transform>().GetMatrix();
    for (const auto& mesh : entity.GetComponent<MeshFilter>().GetMeshes())
    {
        if (!mesh.IsValid())
            continue;
        const auto& data = mesh.GetData();
        const auto& verts = data.GetVertices();
        if (verts.empty())
            continue;
        Vec3 mn = verts[0], mx = verts[0];
        for (const auto& v : verts)
        {
            mn = Vec3(std::min(mn.x, v.x), std::min(mn.y, v.y), std::min(mn.z, v.z));
            mx = Vec3(std::max(mx.x, v.x), std::max(mx.y, v.y), std::max(mx.z, v.z));
        }
        f32 t;
        if (RayBox(o, d, world * data.GetMatrix(), mn, mx, t))
            best = std::min(best, t);
        else
            best = std::min(best, 0.0f); // the ray starts inside its box: it's right here
    }
    return best;
}

static void CopySceneClipboard()
{
    auto selected = Selection::GetSelected();
    if (!selected.Is<Entity>())
        return;

    EntityId id = selected.As<Entity>()->GetId();

    static char buff[21];
    std::sprintf(buff, "%s%016llx", SCENE_PAYLOAD_HEADER, id);

    ImGui::SetClipboardText(buff);
}

static void PasteSceneClipboard()
{
    const char* clipboard = ImGui::GetClipboardText();
    if (clipboard == nullptr || strlen(clipboard) < 20)
        return;

    static char buff[21];
    std::strncpy(buff, clipboard, 20);
    buff[20] = '\0';

    static char header[5];
    std::strncpy(header, buff, 4);
    header[4] = '\0';
    if (std::strcmp(header, SCENE_PAYLOAD_HEADER) != 0)
        return;

    try
    {
        EntityId id = INVALID_ENTITY_ID;
        id = std::stoull(std::string(buff + 4, 16), nullptr, 16);
        if (id != INVALID_ENTITY_ID)
        {
            const auto& copy = GameObject::Duplicate(GameObject::Find(Scene::GetCurrent(), id));
            Selection::SetSelected(Object<Entity>(copy.GetEntity()));
            SceneUndo::MarkChanged(("Paste " + copy.GetName()).c_str());
        }
    }
    catch (...) {}
}

static void LoadGameObject(const char* path)
{
    if (path == nullptr)
        return;

    // Dropping a .gameobject asset places an object whose values stay linked to it.
    try
    {
        const auto* data = GameObject::GetAssetData(path);
        if (data == nullptr || !GameObject::IsRegistered(data->className))
        {
            GAUNTLET_LOGW("Can't place {}: its script class isn't loaded.", path);
            return;
        }

        auto& obj = GameObject::Load(Scene::GetCurrent(), path);
        if (obj.GetEntity().HasComponent<Transform>())
        {
            auto& trx = obj.GetEntity().GetComponent<Transform>();
            trx.SetPosition(g_sceneTrx.GetPosition() + g_sceneTrx.GetRotation() * Vec3(0, 0, 5));
        }
        Selection::SetSelected(Object<Entity>(obj.GetEntity()));
        SceneUndo::MarkChanged(("Place " + obj.GetName()).c_str());
    }
    catch (std::exception& e)
    {
        GAUNTLET_LOGW("Can't place {}: {}", path, e.what());
    }
}

// A button that shows as pressed while active.
static bool OverlayToggle(const char* label, const char* tooltip, bool active)
{
    if (active)
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    const bool pressed = ImGui::Button(label);
    if (active)
        ImGui::PopStyleColor();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s", tooltip);
    return pressed;
}

static void ViewModeMenu()
{
    const String label = String(VIEW_MODE_ICONS[g_viewMode]) + "  " + VIEW_MODE_NAMES[g_viewMode] + "  " ICON_FA_CARET_DOWN "##ViewMode";
    if (ImGui::Button(label.c_str()))
        ImGui::OpenPopup("##ViewModePopup");
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("View mode");
    if (ImGui::BeginPopup("##ViewModePopup"))
    {
        for (int k = 0; k < VIEW_COUNT; ++k)
        {
            const int i = VIEW_MODE_ORDER[k];
            const String item = String(VIEW_MODE_ICONS[i]) + "  " + VIEW_MODE_NAMES[i];
            if (ImGui::Selectable(item.c_str(), g_viewMode == i))
                g_viewMode = i;
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("%s", VIEW_MODE_TIPS[i]);
        }
        ImGui::EndPopup();
    }
}

static void GizmosMenu()
{
    if (OverlayToggle(ICON_FA_SHAPES "##Gizmos", "Gizmos (right-click or the arrow for which)", g_gizmos.show))
        g_gizmos.show = !g_gizmos.show;
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
        ImGui::OpenPopup("##GizmosPopup");
    ImGui::SameLine(0.0f, 1.0f);
    if (ImGui::Button(ICON_FA_CARET_DOWN "##GizmosMore"))
        ImGui::OpenPopup("##GizmosPopup");
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("Which gizmos to show");

    if (ImGui::BeginPopup("##GizmosPopup"))
    {
        ImGui::Checkbox("Show gizmos", &g_gizmos.show);
        ImGui::Separator();
        ImGui::BeginDisabled(!g_gizmos.show);

        ImGui::TextDisabled("Scene");
        ImGui::Checkbox("Grid", &g_gizmos.grid);
        ImGui::Checkbox("Selection outline", &g_gizmos.selection);
        ImGui::Checkbox("Collider outlines", &g_gizmos.colliders);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("The colliders of objects without a mesh");
        ImGui::Checkbox("Audio ranges", &g_gizmos.audioRanges);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("Every spatial sound's min and max distance (the selected one's always shows)");
        ImGui::Checkbox("Navigation mesh", &g_navmeshDebugDraw);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("Where enemies can walk, built from the static colliders (it follows edits)");

        ImGui::Spacing();
        ImGui::TextDisabled("Icons");
        ImGui::Checkbox("Show icons", &g_gizmos.icons);
        ImGui::BeginDisabled(!g_gizmos.icons);
        ImGui::Indent();
        for (int i = 0; i < MARKER_COUNT; ++i)
        {
            const String item = String(MARKER_ICONS[i]) + "  " + MARKER_NAMES[i];
            ImGui::Checkbox(item.c_str(), &g_gizmos.kinds[i]);
        }
        ImGui::Unindent();
        ImGui::SetNextItemWidth(140.0f);
        ImGui::SliderFloat("Icon size", &g_gizmos.iconScale, 0.5f, 2.0f, "%.1fx");
        ImGui::EndDisabled();

        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
}

static void ShowOverlayBar()
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.05f, 0.05f, 0.06f, 0.80f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
    ImGui::BeginChild("##SceneOverlay", ImVec2(0, 0),
        ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);

    ViewModeMenu();
    ImGui::SameLine();
    GizmosMenu();
    ImGui::SameLine();
    if (OverlayToggle(ICON_FA_CHART_BAR "##Stats", "Stats: frame time, draw calls, triangles", g_showStats))
        g_showStats = !g_showStats;

    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
}

// Frame time, what the scene view drew and what's in the scene, in the top-right corner.
static void ShowStats(const ImVec2& origin, const ImVec2& size)
{
    // Averaged over half a second, so the numbers can be read.
    static f32 s_accum = 0.0f, s_frames = 0.0f, s_ms = 0.0f, s_fps = 0.0f;
    s_accum += Time::GetUnscaledDeltaTime();
    s_frames += 1.0f;
    if (s_accum >= 0.5f)
    {
        s_ms = s_accum / s_frames * 1000.0f;
        s_fps = s_frames / s_accum;
        s_accum = s_frames = 0.0f;
    }

    u32 objects = 0, lights = 0, sounds = 0;
    EntityManager::ForEach<Transform>([&](const Entity& e, Transform&) { ++objects; });
    EntityManager::ForEach<Light>([&](const Entity& e, Light&) { ++lights; });
    EntityManager::ForEach<AudioSource>([&](const Entity& e, AudioSource&) { ++sounds; });

    auto number = [](u64 n) -> String
    {
        char buf[32];
        if (n >= 1000000) snprintf(buf, sizeof(buf), "%.2fM", n / 1000000.0);
        else if (n >= 10000) snprintf(buf, sizeof(buf), "%.1fk", n / 1000.0);
        else snprintf(buf, sizeof(buf), "%llu", (unsigned long long)n);
        return buf;
    };

    const f32 width = ImGui::GetFontSize() * 13.0f;
    ImGui::SetCursorScreenPos(ImVec2(origin.x + size.x - width - 10.0f, origin.y + 8.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.05f, 0.05f, 0.06f, 0.80f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));
    ImGui::BeginChild("##SceneStats", ImVec2(width, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoInputs);

    if (ImGui::BeginTable("##StatsTable", 2, ImGuiTableFlags_SizingStretchProp))
    {
        auto row = [](const char* name, const String& value)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", name);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(value.c_str());
        };
        char buf[64];
        snprintf(buf, sizeof(buf), "%.0f fps  %.2f ms", s_fps, s_ms);
        row("Frame", buf);
        row("Draw calls", number(g_stats.drawCalls));
        row("Triangles", number(g_stats.triangles));
        if (g_stats.wireEdges > 0)
            row("Edges", number(g_stats.wireEdges));
        row("Objects", number(objects));
        row("Lights", number(lights));
        row("Sounds", number(sounds));
        snprintf(buf, sizeof(buf), "%.0f x %.0f", size.x, size.y);
        row("View", buf);
        ImGui::EndTable();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

// ---- Hierarchy folders ---------------------------------------------------------------------
// Objects carry a folder path ("Level/Walls"); the hierarchy shows them as a tree. Folders
// with no objects live in the scene's empty-folder list so they survive saving.

struct HierarchyFolder
{
    String path;
    std::map<String, HierarchyFolder> children;
    List<GameObjectBase*> objects;
};

static String g_renamingFolder;      // the folder being renamed, empty for none
static char g_renameBuffer[128] = {};
static bool g_renameFocus = false;
static String g_revealFolder;        // opened on the next frame (a new folder, the selection's)
static EntityId g_lastRevealed = INVALID_ENTITY_ID;

static String FolderParent(const String& path)
{
    const size_t slash = path.find_last_of('/');
    return slash == String::npos ? String() : path.substr(0, slash);
}

static String FolderLeaf(const String& path)
{
    const size_t slash = path.find_last_of('/');
    return slash == String::npos ? path : path.substr(slash + 1);
}

static String FolderJoin(const String& parent, const String& leaf)
{
    return parent.empty() ? leaf : parent + "/" + leaf;
}

static bool InFolder(const String& path, const String& folder)
{
    return path == folder || (path.size() > folder.size() && path.compare(0, folder.size(), folder) == 0 && path[folder.size()] == '/');
}

static HierarchyFolder& EnsureFolder(HierarchyFolder& root, const String& path)
{
    HierarchyFolder* node = &root;
    size_t start = 0;
    while (start < path.size())
    {
        size_t end = path.find('/', start);
        if (end == String::npos)
            end = path.size();
        const String leaf = path.substr(start, end - start);
        HierarchyFolder& child = node->children[leaf];
        child.path = path.substr(0, end);
        node = &child;
        start = end + 1;
    }
    return *node;
}

// Before a change: every folder in use goes on the empty list, so one that loses its last
// object is kept. After it: entries that hold objects (or other folders) come off again.
static void RememberFolders(Scene& scene)
{
    auto& empty = scene.GetEmptyFolders();
    for (const auto* obj : scene.GetGameObjects())
        if (!obj->GetFolder().empty())
            empty.push_back(obj->GetFolder());
}

static void TidyFolders(Scene& scene)
{
    auto& empty = scene.GetEmptyFolders();
    std::sort(empty.begin(), empty.end());
    empty.erase(std::unique(empty.begin(), empty.end()), empty.end());
    List<String> kept;
    for (const auto& folder : empty)
    {
        if (folder.empty())
            continue;
        bool used = false;
        for (const auto* obj : scene.GetGameObjects())
            used |= InFolder(obj->GetFolder(), folder);
        for (const auto& other : empty)
            used |= other != folder && InFolder(other, folder);
        if (!used)
            kept.push_back(folder);
    }
    empty = kept;
}

// Moves a folder (and everything in it) so its path starts with to instead of from.
static void RepathFolder(Scene& scene, const String& from, const String& to)
{
    if (from == to || InFolder(to, from))
        return; // into itself
    RememberFolders(scene);
    const auto repath = [&](const String& path) { return to + path.substr(from.size()); };
    for (auto* obj : scene.GetGameObjects())
        if (InFolder(obj->GetFolder(), from))
            obj->SetFolder(repath(obj->GetFolder()));
    for (auto& folder : scene.GetEmptyFolders())
        if (InFolder(folder, from))
            folder = repath(folder);
    TidyFolders(scene);
}

// Deletes a folder: what was in it moves up into its parent.
static void DeleteFolder(Scene& scene, const String& path)
{
    const String parent = FolderParent(path);
    RememberFolders(scene);
    const auto up = [&](const String& p) { return p == path ? parent : FolderJoin(parent, p.substr(path.size() + 1)); };
    for (auto* obj : scene.GetGameObjects())
        if (InFolder(obj->GetFolder(), path))
            obj->SetFolder(up(obj->GetFolder()));
    auto& empty = scene.GetEmptyFolders();
    for (auto& folder : empty)
        if (InFolder(folder, path))
            folder = up(folder);
    TidyFolders(scene);
}

static void MoveObjectToFolder(Scene& scene, GameObjectBase& obj, const String& folder)
{
    if (obj.GetFolder() == folder)
        return;
    RememberFolders(scene);
    obj.SetFolder(folder);
    TidyFolders(scene);
    SceneUndo::MarkChanged(("Move " + obj.GetName() + (folder.empty() ? String(" out of its folder") : " to " + folder)).c_str());
}

static String NewFolder(Scene& scene, const String& parent)
{
    HierarchyFolder root;
    for (const auto* obj : scene.GetGameObjects())
        EnsureFolder(root, obj->GetFolder());
    for (const auto& folder : scene.GetEmptyFolders())
        EnsureFolder(root, folder);
    const HierarchyFolder& at = parent.empty() ? root : EnsureFolder(root, parent);

    String leaf = "New Folder";
    for (int i = 2; at.children.count(leaf); ++i)
        leaf = "New Folder " + std::to_string(i);
    const String path = FolderJoin(parent, leaf);
    scene.GetEmptyFolders().push_back(path);
    TidyFolders(scene);
    SceneUndo::MarkChanged(("New folder " + path).c_str());

    g_renamingFolder = path;
    strncpy(g_renameBuffer, leaf.c_str(), sizeof(g_renameBuffer) - 1);
    g_renameFocus = true;
    g_revealFolder = path;
    return path;
}

static GameObjectBase* FindObject(Scene& scene, EntityId id)
{
    for (auto* obj : scene.GetGameObjects())
        if (obj->GetEntity().GetId() == id)
            return obj;
    return nullptr;
}

// A folder or the panel background accepts objects and folders dropped on it.
static void FolderDropTarget(Scene& scene, const String& folder)
{
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("entity"))
    {
        if (GameObjectBase* obj = FindObject(scene, *(const EntityId*)payload->Data))
            MoveObjectToFolder(scene, *obj, folder);
    }
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("hierarchy_folder"))
    {
        const String from = (const char*)payload->Data;
        const String to = FolderJoin(folder, FolderLeaf(from));
        if (to != from && !InFolder(to, from))
        {
            RepathFolder(scene, from, to);
            SceneUndo::MarkChanged(("Move folder " + FolderLeaf(from)).c_str());
        }
    }
}

static void DrawHierarchyObject(GameObjectBase* gameObj, const ObjectRef& selected, EntityId& deletedId)
{
    const bool isSelected = selected.Is<Entity>() ? gameObj->GetEntity() == *selected.As<Entity>() : false;
    const ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_SpanFullWidth
        | (isSelected ? ImGuiTreeNodeFlags_Selected : 0);

    EntityId entityId = gameObj->GetEntity().GetId();
    ImGui::PushID((int)entityId);
    if (ImGui::TreeNodeEx(gameObj->GetName().c_str(), flags))
    {
        if (ImGui::IsItemClicked())
            Selection::SetSelected(Object<Entity>(gameObj->GetEntity()));

        if (ImGui::BeginPopupContextItem())
        {
            if (ImGui::MenuItem("Duplicate", "Ctrl+D"))
            {
                const auto& copy = GameObject::Duplicate(*gameObj);
                Selection::SetSelected(Object<Entity>(copy.GetEntity()));
                SceneUndo::MarkChanged(("Duplicate " + copy.GetName()).c_str());
            }
            if (!gameObj->GetFolder().empty() && ImGui::MenuItem("Move out of folder"))
                MoveObjectToFolder(Scene::GetCurrent(), *gameObj, FolderParent(gameObj->GetFolder()));
            if (ImGui::MenuItem("Delete", "Del"))
                deletedId = gameObj->GetEntity().GetId();
            ImGui::EndPopup();
        }
        ImGui::TreePop();
    }

    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
    {
        ImGui::SetDragDropPayload("entity", &entityId, sizeof(EntityId), ImGuiCond_Once);
        ImGui::Text("%s", gameObj->GetName().c_str());
        ImGui::EndDragDropSource();
    }
    ImGui::PopID();
}

static void DrawHierarchyFolder(Scene& scene, const HierarchyFolder& node, const ObjectRef& selected, EntityId& deletedId)
{
    for (const auto& [leaf, child] : node.children)
    {
        ImGui::PushID(child.path.c_str());
        if (!g_revealFolder.empty() && InFolder(g_revealFolder, child.path))
            ImGui::SetNextItemOpen(true);

        bool open = false;
        if (g_renamingFolder == child.path)
        {
            // Rename in place: Enter or clicking away keeps the name, Escape cancels.
            open = ImGui::TreeNodeEx("##folder", ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_AllowOverlap, ICON_FA_FOLDER_OPEN);
            ImGui::SameLine();
            if (g_renameFocus)
            {
                ImGui::SetKeyboardFocusHere();
                g_renameFocus = false;
            }
            ImGui::SetNextItemWidth(-FLT_MIN);
            const bool done = ImGui::InputText("##name", g_renameBuffer, sizeof(g_renameBuffer), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
            if (ImGui::IsKeyPressed(ImGuiKey_Escape))
                g_renamingFolder.clear();
            else if (done || ImGui::IsItemDeactivated())
            {
                String name = g_renameBuffer;
                name.erase(std::remove(name.begin(), name.end(), '/'), name.end());
                const String to = FolderJoin(FolderParent(child.path), name);
                const String from = child.path;
                g_renamingFolder.clear();
                if (!name.empty() && to != from && !node.children.count(name))
                {
                    RepathFolder(scene, from, to);
                    SceneUndo::MarkChanged(("Rename folder " + FolderLeaf(from) + " to " + name).c_str());
                }
            }
        }
        else
        {
            const char* icon = ImGui::GetStateStorage()->GetInt(ImGui::GetID("##folder"), 0) ? ICON_FA_FOLDER_OPEN : ICON_FA_FOLDER;
            open = ImGui::TreeNodeEx("##folder", ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanFullWidth,
                "%s  %s", icon, leaf.c_str());

            if (ImGui::BeginDragDropSource())
            {
                ImGui::SetDragDropPayload("hierarchy_folder", child.path.c_str(), child.path.size() + 1, ImGuiCond_Once);
                ImGui::Text(ICON_FA_FOLDER "  %s", leaf.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget())
            {
                FolderDropTarget(scene, child.path);
                ImGui::EndDragDropTarget();
            }
            if (ImGui::BeginPopupContextItem())
            {
                if (ImGui::MenuItem(ICON_FA_FOLDER_PLUS "  New folder inside"))
                    NewFolder(scene, child.path);
                if (ImGui::MenuItem("Rename", "F2"))
                {
                    g_renamingFolder = child.path;
                    strncpy(g_renameBuffer, leaf.c_str(), sizeof(g_renameBuffer) - 1);
                    g_renameFocus = true;
                }
                if (ImGui::MenuItem("Delete folder"))
                {
                    DeleteFolder(scene, child.path);
                    SceneUndo::MarkChanged(("Delete folder " + leaf).c_str());
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Its objects and folders move up a level; nothing is deleted.");
                ImGui::EndPopup();
            }
            if (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_F2))
            {
                g_renamingFolder = child.path;
                strncpy(g_renameBuffer, leaf.c_str(), sizeof(g_renameBuffer) - 1);
                g_renameFocus = true;
            }
        }

        if (open)
        {
            DrawHierarchyFolder(scene, child, selected, deletedId);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    for (auto* gameObj : node.objects)
        DrawHierarchyObject(gameObj, selected, deletedId);
}

void SceneView::Present(bool& show)
{
    PROFILE_SECTION("Scene View");
    ObjectRef selected = Selection::GetSelected();
    EntityId deletedId = INVALID_ENTITY_ID;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin(ICON_FA_CUBES "  Scene###Scene", &show, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(1);

    if (ImGui::BeginDragDropTargetCustom(ImGui::GetCurrentWindow()->ContentRegionRect, ImGui::GetCurrentWindow()->ID))
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("gameobject"))
        {
            auto path = (const char*)payload->Data;
            LoadGameObject(path);
        }

        ImGui::EndDragDropTarget();
    }

    ImVec2 windowPos = ImGui::GetWindowPos();
    ImVec2 cursorPos = ImGui::GetCursorPos();
    ImVec2 contentRegionAvail = ImGui::GetContentRegionAvail();
    ImVec2 gizmoPos = ImVec2(windowPos.x + cursorPos.x, windowPos.y + cursorPos.y);

    // Move the camera before drawing: the scene, markers and transform handles then all use
    // this frame's camera (the handles lagged a frame behind the scene while flying).
    const bool sceneHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    Update(sceneHovered);

    Render(contentRegionAvail);
    ImGui::Image((void*)(intptr_t)GraphicsOpenGL::GetTextureHandle(g_renderTarget), contentRegionAvail, ImVec2(0, 1), ImVec2(1, 0));
    DrawMarkers(gizmoPos, contentRegionAvail, selected.Is<Entity>() ? selected.As<Entity>()->GetId() : INVALID_ENTITY_ID);
    ImGui::SetCursorScreenPos(gizmoPos);

    // Overlay bar in the top-left corner: scene name and view toggles. The transform
    // gizmo draws its own bar right after this one, on the same row.
    ImGui::SetCursorScreenPos(ImVec2(gizmoPos.x + 10.0f, gizmoPos.y + 8.0f));
    ShowOverlayBar();
    ImGui::SameLine(0.0f, 10.0f);

    bool sceneActive = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) || sceneHovered;
    TransformGizmo::Controls(sceneActive && !ImGui::IsMouseDown(ImGuiMouseButton_Right) && !g_flying);
    if (g_showStats)
        ShowStats(gizmoPos, contentRegionAvail);

    // The transform handles on the selected object
    bool usingGizmo = false;
    if (selected.Is<Entity>())
    {
        Entity entity = *selected.As<Entity>();
        if (entity.IsValid() && entity.HasComponent<Transform>())
        {
            auto& trx = entity.GetComponent<Transform>();

            f32 rect[] = { gizmoPos.x, gizmoPos.y, contentRegionAvail.x, contentRegionAvail.y };
            usingGizmo = TransformGizmo::Edit(rect, g_sceneCam, trx);
        }
    }

    if (!usingGizmo && ImGui::IsMouseClicked(0) && ImGui::IsWindowHovered()) // Left mouse button
    {
        // Pick in image space (the ID target is flipped vertically).
        ImVec2 mousePos = ImGui::GetMousePos();
        f32 px = mousePos.x - gizmoPos.x;
        f32 py = gizmoPos.y + contentRegionAvail.y - mousePos.y;
        px = Math::Clamp(px, 0.0f, Math::Max(0.0f, contentRegionAvail.x - 1.0f));
        py = Math::Clamp(py, 0.0f, Math::Max(0.0f, contentRegionAvail.y - 1.0f));

        u64 pixelData = 0;
        Graphics::ReadPixels((u32)px, (u32)py, 1, 1, &pixelData, g_renderTargetIDs);

        // An icon under the mouse wins; then whichever is nearer along the ray: the mesh in
        // the ID target or the collider box of an object without a mesh.
        EntityId picked = PickMarker(mousePos);
        if (picked == INVALID_ENTITY_ID)
        {
            Vec3 o, d;
            MouseRay(mousePos.x - gizmoPos.x, mousePos.y - gizmoPos.y, contentRegionAvail, o, d);
            f32 boxT;
            const EntityId boxId = PickMeshlessBox(o, d, boxT);
            picked = (EntityId)pixelData;
            if (boxId != INVALID_ENTITY_ID && (pixelData == 0 || boxT < MeshDistance(Entity((EntityId)pixelData), o, d)))
                picked = boxId;
        }

        if (picked != 0 && picked != INVALID_ENTITY_ID)
        {
            Selection::SetSelected(Object<Entity>(picked));
        }
        else
        {
            Selection::ClearSelection();
        }
    }

    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows))
    {
        if (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) && ImGui::IsKeyPressed(ImGuiKey_C))
        {
            CopySceneClipboard();
        }

        if (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) && ImGui::IsKeyPressed(ImGuiKey_V))
        {
            PasteSceneClipboard();
        }

        // F frames the selected object
        if (ImGui::IsKeyPressed(ImGuiKey_F, false) && !ImGui::GetIO().KeyCtrl && Selection::GetSelected().Is<Entity>())
        {
            Entity entity = *Selection::GetSelected().As<Entity>();
            if (entity.IsValid() && entity.HasComponent<Transform>())
            {
                const Vec3 target = entity.GetComponent<Transform>().GetPosition();
                g_sceneTrx.SetPosition(target - g_sceneTrx.GetRotation() * Vec3::Forward() * 8.0f);
            }
        }

        // Ctrl+D duplicates the selected object
        if (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) && ImGui::IsKeyPressed(ImGuiKey_D, false) && Selection::GetSelected().Is<Entity>())
        {
            const auto& copy = GameObject::Duplicate(GameObject::Find(Scene::GetCurrent(), Selection::GetSelected().As<Entity>()->GetId()));
            Selection::SetSelected(Object<Entity>(copy.GetEntity()));
            SceneUndo::MarkChanged(("Duplicate " + copy.GetName()).c_str());
        }

        if (ImGui::IsKeyPressed(ImGuiKey_Delete))
        {
            if (Selection::GetSelected().Is<Entity>())
            {
                deletedId = Selection::GetSelected().As<Entity>()->GetId();
            }
        }
    }
    
    ImGui::End();

	ImGui::Begin(ICON_FA_LIST "  Hierarchy###Hierarchy", &show, ImGuiWindowFlags_NoCollapse);
    ImGui::BeginChild("panel", ImVec2(0, 0), true);

    Scene& scene = Scene::GetCurrent();
    if (ImGui::BeginDragDropTargetCustom(ImGui::GetCurrentWindow()->ContentRegionRect, ImGui::GetCurrentWindow()->ID))
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("gameobject"))
        {
            auto path = (const char*)payload->Data;
            LoadGameObject(path);
        }
        FolderDropTarget(scene, String()); // objects and folders dropped on the background go to the top

        ImGui::EndDragDropTarget();
    }

    if (ImGui::IsItemClicked())
    {
        Selection::ClearSelection();
    }

    // Open the folders of an object selected elsewhere (the scene view), once.
    if (selected.Is<Entity>())
    {
        const EntityId id = selected.As<Entity>()->GetId();
        if (id != g_lastRevealed)
        {
            g_lastRevealed = id;
            if (GameObjectBase* obj = FindObject(scene, id))
                g_revealFolder = obj->GetFolder();
        }
    }
    else
    {
        g_lastRevealed = INVALID_ENTITY_ID;
    }

    HierarchyFolder root;
    for (auto* gameObj : scene.GetGameObjects())
        EnsureFolder(root, gameObj->GetFolder()).objects.push_back(gameObj);
    for (const auto& folder : scene.GetEmptyFolders())
        EnsureFolder(root, folder);

    DrawHierarchyFolder(scene, root, selected, deletedId);
    g_revealFolder.clear();

    // Right-click on empty space: a new folder at the top.
    if (ImGui::BeginPopupContextWindow("##HierarchyBackground", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
    {
        if (ImGui::MenuItem(ICON_FA_FOLDER_PLUS "  New folder"))
            NewFolder(scene, String());
        ImGui::EndPopup();
    }

    ImGui::EndChild();
	ImGui::End();

    if (deletedId != INVALID_ENTITY_ID)
    {
        if (selected.Is<Entity>() && selected.As<Entity>()->GetId() == deletedId)
        {
            Selection::ClearSelection();
        }

        String name = "object";
        for (const auto* gameObj : Scene::GetCurrent().GetGameObjects())
            if (gameObj->GetEntity().GetId() == deletedId)
                name = gameObj->GetName();

        Entity(deletedId).Destroy();
        SceneUndo::MarkChanged(("Delete " + name).c_str());
    }
}