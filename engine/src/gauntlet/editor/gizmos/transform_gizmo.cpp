#include "gauntlet/editor/gizmos/transform_gizmo.hpp"

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>
#include <IconsFontAwesome5.h>

static ImGuizmo::OPERATION currentGizmoOperation = ImGuizmo::TRANSLATE;

bool TransformGizmo::Edit(f32 rect[4], const Camera& camera, Transform& trx, bool showControls, bool allowHotkeys)
{
    static ImGuizmo::MODE currentGizmoMode = ImGuizmo::LOCAL;
    static bool useSnap = false;
    static float unitSnap[3] = { 1.f, 1.f, 1.f };
    static float angleSnap = 10.0f;
    static float scaleSnap = 0.1f;
    static float bounds[] = { -0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f };
    static float boundsSnap[] = { 0.1f, 0.1f, 0.1f };
    static bool boundSizing = false;
    static bool boundSizingSnap = false;

    Mat4 matrix = trx.GetMatrix();

    if (showControls)
    {
        if (allowHotkeys)
        {
            if (ImGui::IsKeyPressed(ImGuiKey_W))
                currentGizmoOperation = ImGuizmo::TRANSLATE;
            if (ImGui::IsKeyPressed(ImGuiKey_E))
                currentGizmoOperation = ImGuizmo::ROTATE;
            if (ImGui::IsKeyPressed(ImGuiKey_R))
                currentGizmoOperation = ImGuizmo::SCALE;
        }

        // Compact toolbar over the top-left of the scene view.
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0f);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.05f, 0.05f, 0.06f, 0.80f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 6.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
        ImGui::BeginChild("##GizmoControls", ImVec2(0, 0),
            ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);

        auto toggleButton = [](const char* label, const char* tooltip, bool active) -> bool
        {
            if (active)
                ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            const bool pressed = ImGui::Button(label);
            if (active)
                ImGui::PopStyleColor();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("%s", tooltip);
            return pressed;
        };

        if (toggleButton(ICON_FA_ARROWS_ALT, "Move (W)", currentGizmoOperation == ImGuizmo::TRANSLATE))
            currentGizmoOperation = ImGuizmo::TRANSLATE;
        ImGui::SameLine();
        if (toggleButton(ICON_FA_SYNC_ALT, "Rotate (E)", currentGizmoOperation == ImGuizmo::ROTATE))
            currentGizmoOperation = ImGuizmo::ROTATE;
        ImGui::SameLine();
        if (toggleButton(ICON_FA_EXPAND_ALT, "Scale (R)", currentGizmoOperation == ImGuizmo::SCALE))
            currentGizmoOperation = ImGuizmo::SCALE;
        ImGui::SameLine();
        if (toggleButton(ICON_FA_VECTOR_SQUARE, "All", currentGizmoOperation == ImGuizmo::UNIVERSAL))
            currentGizmoOperation = ImGuizmo::UNIVERSAL;

        if (currentGizmoOperation != ImGuizmo::SCALE)
        {
            ImGui::SameLine(0.0f, 12.0f);
            const bool local = currentGizmoMode == ImGuizmo::LOCAL;
            if (toggleButton(local ? ICON_FA_CUBE " Local" : ICON_FA_GLOBE " World", "Toggle local / world space", false))
                currentGizmoMode = local ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
        }

        ImGui::SameLine(0.0f, 12.0f);
        if (toggleButton(ICON_FA_MAGNET, "Snap", useSnap))
            useSnap = !useSnap;

        if (useSnap)
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(56.0f);
            switch (currentGizmoOperation)
            {
            case ImGuizmo::ROTATE:
                ImGui::DragFloat("##Snap", &angleSnap, 1.0f, 1.0f, 90.0f, "%.0f deg");
                break;
            case ImGuizmo::SCALE:
                ImGui::DragFloat("##Snap", &scaleSnap, 0.01f, 0.01f, 10.0f, "%.2f");
                break;
            default:
                if (ImGui::DragFloat("##Snap", &unitSnap[0], 0.05f, 0.05f, 100.0f, "%.2f"))
                    unitSnap[1] = unitSnap[2] = unitSnap[0];
                break;
            }
        }

        ImGui::EndChild();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor();
    }

    ImGuizmo::SetOrthographic(false);

    ImGuizmo::BeginFrame();
    ImGuizmo::SetDrawlist();
    ImGuizmo::SetRect(rect[0], rect[1], rect[2], rect[3]);

    float* snap = nullptr;
    switch (currentGizmoOperation)
    {
    case ImGuizmo::TRANSLATE:
        snap = &unitSnap[0];
        break;
    case ImGuizmo::ROTATE:
        snap = &angleSnap;
        break;
    case ImGuizmo::SCALE:
        snap = &scaleSnap;
        break;
    }

    if (ImGuizmo::Manipulate(camera.GetView().data, camera.GetProjection().data, currentGizmoOperation, currentGizmoMode, matrix.data, NULL, useSnap ? snap : NULL, boundSizing ? bounds : NULL, boundSizingSnap ? boundsSnap : NULL))
    {
        trx.SetMatrix(matrix);
    }

    return ImGuizmo::IsUsing() || ImGuizmo::IsOver();
}