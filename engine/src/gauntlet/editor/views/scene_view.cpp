#include "gauntlet/editor/views/scene_view.hpp"
#include <gauntlet/engine/core/profiler.hpp>

#include "gauntlet/editor/core/selection.hpp"
#include "gauntlet/editor/core/command.hpp"
#include "gauntlet/editor/gizmos/transform_gizmo.hpp"

#include <gauntlet/engine/core/input.hpp>
#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/time.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/inspector.hpp>
#include <gauntlet/engine/modules/window.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/engine/modules/physics.hpp>

#ifdef GAUNTLET_GRAPHICS_OPENGL_BACKEND
#include <gauntlet/engine/modules/graphics/backend/graphics_opengl.hpp>
#endif

#include <gauntlet/framework/components/transform.hpp>
#include <gauntlet/framework/components/camera.hpp>
#include <gauntlet/framework/components/mesh_filter.hpp>
#include <gauntlet/framework/components/mesh_renderer.hpp>
#include <gauntlet/framework/components/animator.hpp>
#include <gauntlet/framework/components/collider.hpp>
#include <gauntlet/framework/components/rigidbody.hpp>
#include <gauntlet/framework/components/character_controller.hpp>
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

#include <cmath>

#define SCENE_PAYLOAD_HEADER "SCEN"

static Vec2 s_mousePos;
static Transform g_sceneTrx;
static Camera g_sceneCam;
static Vec3 g_eulerAngles;
static Vec3 g_camVelocity;      // smoothed fly-camera velocity (world space)
static f32 g_camSpeedScale = 1.0f; // adjusted with the mouse wheel while flying

static ImVec2 g_sceneSize;

static bool g_physicsDebugDraw = false;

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
            info.flags = TextureFlags::DEPTH_STENCIL;
            g_depthStencil = Graphics::CreateTexture(info);
        }
    }

    g_sceneCam.Update();

    EntityManager::ForEach<Transform>(
        [&](Entity entity, Transform& trx)
        {
            trx.Update();
        });

    EntityManager::ForEach<Transform, Collider>(
        [&](Entity entity, Transform& trx, Collider& coll)
        {
            bool hasRigidBody = entity.HasComponent<RigidBody>();
            coll.Build(!hasRigidBody, trx.GetMatrix());

            if (hasRigidBody)
            {
                auto& rb = entity.GetComponent<RigidBody>();
                if (rb.GetCollider() != coll.GetCollider())
                {
                    rb.SetCollider(coll.GetCollider());
                }

                rb.Build(trx.GetMatrix());
                Physics::SetRigidBodyMatrix(rb.GetRigidBody(), trx.GetMatrix());
            }

            Physics::SetColliderMatrix(coll.GetCollider(), trx.GetMatrix());
        });

    EntityManager::ForEach<Transform, CharacterController>(
        [&](Entity entity, Transform& trx, CharacterController& cc)
        {
            cc.Build(trx.GetMatrix());
            Physics::SetCharacterControllerMatrix(cc.GetCharacterController(), trx.GetMatrix());
        });

    auto& renderer = SystemManager::GetSystem<Renderer>();
    renderer.UpdateAnimators();
    renderer.UpdateCameras();
    renderer.UpdateLights();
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

    // Queue the physics wireframe first: the render pipeline draws debug lines with the scene.
    Physics::DebugDraw();
    Graphics::UpdateDebugLines();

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
    renderer.RenderView(view);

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

static void ShowOverlayBar()
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.05f, 0.05f, 0.06f, 0.80f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
    ImGui::BeginChild("##SceneOverlay", ImVec2(0, 0),
        ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);

    // Scene name without the "[assets]/" prefix and extension.
    String scene = Data::GetString("Current Scene", "", DataTarget::EDITOR);
    const SizeType slash = scene.find_last_of("\\/");
    if (slash != String::npos)
        scene = scene.substr(slash + 1);
    const SizeType dot = scene.find_last_of('.');
    if (dot != String::npos)
        scene = scene.substr(0, dot);

    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled(ICON_FA_MAP " %s", scene.c_str());

    ImGui::SameLine(0.0f, 10.0f);
    // Pop what was pushed: clicking flips the toggle in between.
    const bool highlighted = g_physicsDebugDraw;
    if (highlighted)
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    if (ImGui::Button(ICON_FA_DRAW_POLYGON))
    {
        g_physicsDebugDraw = !g_physicsDebugDraw;
        Physics::SetDebugDraw(g_physicsDebugDraw);
    }
    if (highlighted)
        ImGui::PopStyleColor();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("Show physics colliders");

    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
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

    Render(contentRegionAvail);
    ImGui::Image((void*)(intptr_t)GraphicsOpenGL::GetTextureHandle(g_renderTarget), contentRegionAvail, ImVec2(0, 1), ImVec2(1, 0));
    ImGui::SetCursorScreenPos(gizmoPos);

    // Overlay bar in the top-left corner: scene name and view toggles. The transform
    // gizmo draws its own bar right after this one, on the same row.
    ImGui::SetCursorScreenPos(ImVec2(gizmoPos.x + 10.0f, gizmoPos.y + 8.0f));
    ShowOverlayBar();
    ImGui::SameLine(0.0f, 0.0f);
    
    const bool sceneHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    bool sceneActive = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) || sceneHovered;
    Update(sceneHovered);

    // Use transform gizmo if selected
    bool usingGizmo = false;
    if (selected.Is<Entity>())
    {
        Entity entity = *selected.As<Entity>();
        if (entity.IsValid())
        {
            auto& trx = entity.GetComponent<Transform>();

            f32 rect[] = { gizmoPos.x, gizmoPos.y, contentRegionAvail.x, contentRegionAvail.y };
            usingGizmo = TransformGizmo::Edit(rect, g_sceneCam, trx, true, sceneActive && !ImGui::IsMouseDown(ImGuiMouseButton_Right));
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
        if (pixelData != 0)
        {
            Selection::SetSelected(Object<Entity>(pixelData));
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

    if (ImGui::BeginDragDropTargetCustom(ImGui::GetCurrentWindow()->ContentRegionRect, ImGui::GetCurrentWindow()->ID))
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("gameobject"))
        {
            auto path = (const char*)payload->Data;
            LoadGameObject(path);
        }

        ImGui::EndDragDropTarget();
    }

    if (ImGui::IsItemClicked())
    {
        Selection::ClearSelection();
    }

    for (const auto gameObj : Scene::GetCurrent().GetGameObjects())
    {
        bool isParent = false; // TODO
        bool isSelected = selected.Is<Entity>() ? gameObj->GetEntity() == *selected.As<Entity>() : false;

        ImGuiTreeNodeFlags flags =
            ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanFullWidth
            | (!isParent ? ImGuiTreeNodeFlags_Leaf : 0)
            | (isSelected ? ImGuiTreeNodeFlags_Selected : 0);

        EntityId entityId = gameObj->GetEntity().GetId();
        ImGui::PushID((int)entityId);
        if (ImGui::TreeNodeEx(gameObj->GetName().c_str(), flags))
        {
            if (ImGui::IsItemClicked())
            {
                Selection::SetSelected(Object<Entity>(gameObj->GetEntity()));
            }

            if (ImGui::BeginPopupContextItem())
            {
                if (ImGui::MenuItem("Duplicate", "Ctrl+D"))
                {
                    const auto& copy = GameObject::Duplicate(*gameObj);
                    Selection::SetSelected(Object<Entity>(copy.GetEntity()));
                    SceneUndo::MarkChanged(("Duplicate " + copy.GetName()).c_str());
                }

                if (ImGui::MenuItem("Delete", "Del"))
                {
                    deletedId = gameObj->GetEntity().GetId();
                }

                ImGui::EndPopup();
            }

            ImGui::TreePop();
        }

        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
        {
            ImGui::SetDragDropPayload("entity", &entityId, sizeof(EntityId), ImGuiCond_Once);
            ImGui::Text(gameObj->GetName().c_str());
            ImGui::EndDragDropSource();
        }

        ImGui::PopID();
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