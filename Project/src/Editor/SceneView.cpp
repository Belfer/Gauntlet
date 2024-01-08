#include "Editor/SceneView.hpp"
#include "Editor/Selection.hpp"

#include "Engine/Core/Input.hpp"
#include "Engine/Core/Ecs.hpp"
#include "Engine/Core/Time.hpp"
#include "Engine/Core/Data.hpp"

#include "Engine/Modules/Window.hpp"

#include "Framework/Components/Transform.hpp"

#include <imgui.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui_internal.h>
#include <ImGuizmo.h>
#include <IconsFontAwesome5.h>

static Vec2 s_mousePos;
static Vec3 s_cameraPos = Vec3(1, 1, -3);
static Vec3 s_cameraRot = Vec3(20, -2, 0);
static Mat4 s_cameraView;
static Mat4 s_cameraProj;
static Mat4 s_cameraViewProj;

static ImGuizmo::OPERATION currentGizmoOperation = ImGuizmo::TRANSLATE;

Vec3 SceneView::GetCameraPos() { return s_cameraPos; }
Mat4 SceneView::GetCameraView() { return s_cameraView; }
Mat4 SceneView::GetCameraProj() { return s_cameraProj; }
Mat4 SceneView::GetCameraViewProj() { return s_cameraViewProj; }

static void EditTransform(float* cameraView, float* cameraProjection, float* matrix, bool editTransformDecomposition)
{
    static ImGuizmo::MODE currentGizmoMode = ImGuizmo::LOCAL;
    static bool useSnap = false;
    static float snap[3] = { 1.f, 1.f, 1.f };
    static float bounds[] = { -0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f };
    static float boundsSnap[] = { 0.1f, 0.1f, 0.1f };
    static bool boundSizing = false;
    static bool boundSizingSnap = false;

    if (editTransformDecomposition)
    {
        if (!Input::GetMouseButton(MouseButton::MOUSE_BUTTON_RIGHT))
        {
            if (ImGui::IsKeyPressed(ImGuiKey_W))
                currentGizmoOperation = ImGuizmo::TRANSLATE;
            if (ImGui::IsKeyPressed(ImGuiKey_E))
                currentGizmoOperation = ImGuizmo::ROTATE;
            if (ImGui::IsKeyPressed(ImGuiKey_R))
                currentGizmoOperation = ImGuizmo::SCALE;
        }

        ImGui::Begin("##GizmoControls", 0, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoDocking);

        if (ImGui::RadioButton("Translate", currentGizmoOperation == ImGuizmo::TRANSLATE))
            currentGizmoOperation = ImGuizmo::TRANSLATE;
        ImGui::SameLine();
        if (ImGui::RadioButton("Rotate", currentGizmoOperation == ImGuizmo::ROTATE))
            currentGizmoOperation = ImGuizmo::ROTATE;
        ImGui::SameLine();
        if (ImGui::RadioButton("Scale", currentGizmoOperation == ImGuizmo::SCALE))
            currentGizmoOperation = ImGuizmo::SCALE;

        if (ImGui::RadioButton("Universal", currentGizmoOperation == ImGuizmo::UNIVERSAL))
            currentGizmoOperation = ImGuizmo::UNIVERSAL;

        float matrixTranslation[3], matrixRotation[3], matrixScale[3];
        ImGuizmo::DecomposeMatrixToComponents(matrix, matrixTranslation, matrixRotation, matrixScale);
        ImGui::InputFloat3("Tr", matrixTranslation);
        ImGui::InputFloat3("Rt", matrixRotation);
        ImGui::InputFloat3("Sc", matrixScale);
        ImGuizmo::RecomposeMatrixFromComponents(matrixTranslation, matrixRotation, matrixScale, matrix);

        if (currentGizmoOperation != ImGuizmo::SCALE)
        {
            if (ImGui::RadioButton("Local", currentGizmoMode == ImGuizmo::LOCAL))
                currentGizmoMode = ImGuizmo::LOCAL;
            ImGui::SameLine();
            if (ImGui::RadioButton("World", currentGizmoMode == ImGuizmo::WORLD))
                currentGizmoMode = ImGuizmo::WORLD;
        }

        //if (ImGui::IsKeyPressed(ImGuiKey_S))
        //    useSnap = !useSnap;
        
        ImGui::Checkbox("##UseSnap", &useSnap);
        ImGui::SameLine();

        switch (currentGizmoOperation)
        {
        case ImGuizmo::TRANSLATE:
            ImGui::InputFloat3("Snap", &snap[0]);
            break;
        case ImGuizmo::ROTATE:
            ImGui::InputFloat("Angle Snap", &snap[0]);
            break;
        case ImGuizmo::SCALE:
            ImGui::InputFloat("Scale Snap", &snap[0]);
            break;
        }
        ImGui::Checkbox("Bound Sizing", &boundSizing);
        if (boundSizing)
        {
            ImGui::PushID(3);
            ImGui::Checkbox("##BoundSizing", &boundSizingSnap);
            ImGui::SameLine();
            ImGui::InputFloat3("Snap", boundsSnap);
            ImGui::PopID();
        }
        
        ImGui::End();
    }

    ImGuiIO& io = ImGui::GetIO();
    float viewManipulateRight = io.DisplaySize.x;
    float viewManipulateTop = 0;
    static ImGuiWindowFlags gizmoWindowFlags = 0;

    ImGuizmo::Manipulate(cameraView, cameraProjection, currentGizmoOperation, currentGizmoMode, matrix, NULL, useSnap ? &snap[0] : NULL, boundSizing ? bounds : NULL, boundSizingSnap ? boundsSnap : NULL);
}

void SceneView::Update()
{
    Vec2 mousePos = Vec2(Input::GetMouseX(), Input::GetMouseY());
    f32 dx = s_mousePos.x - mousePos.x;
    f32 dy = s_mousePos.y - mousePos.y;
    s_mousePos = mousePos;

    if (Input::GetMouseButton(MouseButton::MOUSE_BUTTON_RIGHT))
    {
        f32 s = Data::GetFloat("Camera Look Speed", 0.5f, DataTarget::GAME);
        s_cameraRot += Vec3(-dy, dx, 0) * s;

        Vec3 move = Vec3(Input::GetAxis(GamepadAxis::STICK_LEFT_X), 0, -Input::GetAxis(GamepadAxis::STICK_LEFT_Y));
        if (Input::GetKey(Key::W))
            move.z = 1.0f;
        if (Input::GetKey(Key::S))
            move.z = -1.0f;
        if (Input::GetKey(Key::Q))
            move.y = -1.0f;
        if (Input::GetKey(Key::E))
            move.y = 1.0f;
        if (Input::GetKey(Key::D))
            move.x = -1.0f;
        if (Input::GetKey(Key::A))
            move.x = 1.0f;

        f32 lsq = move.SqrMagnitude();
        if (lsq > 1)
            Vec3::Normalize(move);

        f32 speed = Data::GetFloat("Camera Move Speed", 50.f, DataTarget::GAME);
        f32 dz = Data::GetFloat("Camera Input Dead Zone", 0.1f, DataTarget::GAME);
        speed = lsq > dz ? speed : 0;
        move = move * speed * Time::GetDeltaTime();

        Quat rot = Quat::Euler(s_cameraRot.x, s_cameraRot.y, s_cameraRot.z);
        move = rot * move;
        s_cameraPos += move;

        s_cameraView = Mat4::LookAt(s_cameraPos, s_cameraPos + (rot * Vec3::Forward()), Vec3::Up());
    }
    else
    {
        Quat rot = Quat::Euler(s_cameraRot.x, s_cameraRot.y, s_cameraRot.z);
        s_cameraView = Mat4::LookAt(s_cameraPos, s_cameraPos + (rot * Vec3::Forward()), Vec3::Up());
    }

    float width = (float)Screen::GetWidth();
    float height = (float)Screen::GetHeight();
    if (height > 0)
    {
        float aspect = width / height;
        s_cameraProj = Mat4::Perspective(60, aspect, 0.1f, 1000.0f);
    }

    s_cameraViewProj = s_cameraProj * s_cameraView;
}

void SceneView::Render()
{
    ImGuizmo::SetOrthographic(false);

    ImGuizmo::BeginFrame();
    ImGuiIO& io = ImGui::GetIO();
    ImGuizmo::SetRect(0, 0, io.DisplaySize.x, io.DisplaySize.y);

    //ImGuizmo::DrawGrid(s_cameraView.data, s_cameraProj.data, Mat4::Identity().data, 100.f);
    //ImGuizmo::ViewManipulate(cameraView, camDistance, ImVec2(viewManipulateRight - 128, viewManipulateTop), ImVec2(128, 128), 0x10101010);
}

void SceneView::Inspect(bool& show)
{
	ImGui::Begin(ICON_FA_LIST"  Scene", &show, ImGuiWindowFlags_NoCollapse);

    if (ImGui::IsItemClicked())
    {
        Selection::ClearSelection();
    }

    List<Entity> deleted;
    Object selected = Selection::GetSelected();

    EntityManager::ForEach<Transform>(
        [&](const Entity entity, const Transform& trx)
        {
            bool isParent = false; // TODO
            bool isSelected = selected.Is<Entity>() ? entity == selected.AsVal<Entity, EntityId>() : false;

            ImGuiTreeNodeFlags flags =
                ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanFullWidth
                | (!isParent ? ImGuiTreeNodeFlags_Leaf : 0)
                | (isSelected ? ImGuiTreeNodeFlags_Selected : 0);

            ImGui::PushID((int)entity.GetId());
            if (ImGui::TreeNodeEx(trx.GetName().c_str(), flags))
            {
                if (ImGui::IsItemClicked())
                {
                    Selection::SetSelected(Object::CreateVal<Entity>(entity.GetId()));
                }

                if (ImGui::BeginPopupContextItem())
                {
                    if (ImGui::MenuItem("Delete"))
                    {
                        deleted.Add(entity);
                    }

                    ImGui::EndPopup();
                }

                ImGui::TreePop();
            }
            ImGui::PopID();
        });

	ImGui::End();

    for (auto e : deleted)
        e.Destroy();

    // Use transform gizmo if selected
    if (selected.Is<Entity>())
    {
        Entity entity = selected.AsVal<Entity, EntityId>();
        if (entity.IsValid())
        {
            auto& trx = entity.GetComponent<Transform>();
            auto matrix = trx->GetMatrix();
            EditTransform(s_cameraView.data, s_cameraProj.data, matrix.data, true);
            trx->SetMatrix(matrix);
        }
    }
}