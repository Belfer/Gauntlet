#include "gauntlet/editor/gizmos/transform_gizmo.hpp"

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>
#include <IconsFontAwesome5.h>

static ImGuizmo::OPERATION currentGizmoOperation = ImGuizmo::TRANSLATE;
static ImGuizmo::MODE currentGizmoMode = ImGuizmo::LOCAL;
static bool useSnap = false;
static float unitSnap[3] = { 1.f, 1.f, 1.f };
static float angleSnap = 15.0f;
static float scaleSnap = 0.1f;
static float gizmoSize = 0.1f; // of the view's height

void TransformGizmo::Controls(bool allowHotkeys)
{
    if (allowHotkeys && !ImGui::GetIO().WantTextInput)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_W, false))
            currentGizmoOperation = ImGuizmo::TRANSLATE;
        if (ImGui::IsKeyPressed(ImGuiKey_E, false))
            currentGizmoOperation = ImGuizmo::ROTATE;
        if (ImGui::IsKeyPressed(ImGuiKey_R, false))
            currentGizmoOperation = ImGuizmo::SCALE;
        if (ImGui::IsKeyPressed(ImGuiKey_T, false))
            currentGizmoOperation = ImGuizmo::UNIVERSAL;
        if (ImGui::IsKeyPressed(ImGuiKey_X, false) && !ImGui::GetIO().KeyCtrl)
            currentGizmoMode = currentGizmoMode == ImGuizmo::LOCAL ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
    }

    // Compact toolbar over the top-left of the scene view.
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
    if (toggleButton(ICON_FA_VECTOR_SQUARE, "All (T)", currentGizmoOperation == ImGuizmo::UNIVERSAL))
        currentGizmoOperation = ImGuizmo::UNIVERSAL;

    // Scale is always along the object's own axes.
    ImGui::SameLine(0.0f, 12.0f);
    ImGui::BeginDisabled(currentGizmoOperation == ImGuizmo::SCALE);
    const bool local = currentGizmoMode == ImGuizmo::LOCAL || currentGizmoOperation == ImGuizmo::SCALE;
    if (toggleButton(local ? ICON_FA_CUBE " Local" : ICON_FA_GLOBE " World", "Local or world axes (X)", false))
        currentGizmoMode = currentGizmoMode == ImGuizmo::LOCAL ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
    ImGui::EndDisabled();

    ImGui::SameLine(0.0f, 12.0f);
    if (toggleButton(ICON_FA_MAGNET, "Snap (hold Ctrl to snap once)", useSnap))
        useSnap = !useSnap;

    // Snap steps for each tool, and the handles' size.
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_CARET_DOWN "##GizmoOptions"))
        ImGui::OpenPopup("##GizmoOptionsPopup");
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("Snap steps and handle size");
    if (ImGui::BeginPopup("##GizmoOptionsPopup"))
    {
        ImGui::TextDisabled("Snap");
        ImGui::SetNextItemWidth(120.0f);
        if (ImGui::DragFloat("Move", &unitSnap[0], 0.05f, 0.01f, 100.0f, "%.2f m"))
            unitSnap[1] = unitSnap[2] = unitSnap[0];
        ImGui::SetNextItemWidth(120.0f);
        ImGui::DragFloat("Rotate", &angleSnap, 1.0f, 1.0f, 90.0f, "%.0f deg");
        ImGui::SetNextItemWidth(120.0f);
        ImGui::DragFloat("Scale", &scaleSnap, 0.01f, 0.01f, 10.0f, "%.2f");
        ImGui::Separator();
        ImGui::SetNextItemWidth(120.0f);
        ImGui::SliderFloat("Handle size", &gizmoSize, 0.05f, 0.25f, "%.2f");
        ImGui::EndPopup();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
}

bool TransformGizmo::Edit(f32 rect[4], const Camera& camera, Transform& trx)
{
    Mat4 matrix = trx.GetMatrix();

    ImGuizmo::SetOrthographic(false);
    ImGuizmo::BeginFrame();
    ImGuizmo::SetDrawlist();
    ImGuizmo::SetRect(rect[0], rect[1], rect[2], rect[3]);
    ImGuizmo::SetGizmoSizeClipSpace(gizmoSize * 2.0f);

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
    default:
        break;
    }

    const bool snapping = useSnap || ImGui::GetIO().KeyCtrl;
    const ImGuizmo::MODE mode = currentGizmoOperation == ImGuizmo::SCALE ? ImGuizmo::LOCAL : currentGizmoMode;
    if (ImGuizmo::Manipulate(camera.GetView().data, camera.GetProjection().data, currentGizmoOperation, mode, matrix.data, NULL, snapping ? snap : NULL))
    {
        trx.SetMatrix(matrix);
    }

    return ImGuizmo::IsUsing() || ImGuizmo::IsOver();
}
