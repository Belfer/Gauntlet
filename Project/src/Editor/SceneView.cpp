#include "Editor/SceneView.hpp"
#include "Engine/Components/Transform.hpp"

#include <imgui.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui_internal.h>
#include <ImGuizmo.h>

using namespace Engine;
using namespace Editor;

static Camera s_camera;
static Entity s_selected = Entity::Invalid();

//static bool useWindow = true;
static int gizmoCount = 1;
static float camDistance = 8.f;
static ImGuizmo::OPERATION mCurrentGizmoOperation(ImGuizmo::TRANSLATE);

void EditTransform(float* cameraView, float* cameraProjection, float* matrix, bool editTransformDecomposition)
{
    static ImGuizmo::MODE mCurrentGizmoMode(ImGuizmo::LOCAL);
    static bool useSnap = false;
    static float snap[3] = { 1.f, 1.f, 1.f };
    static float bounds[] = { -0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f };
    static float boundsSnap[] = { 0.1f, 0.1f, 0.1f };
    static bool boundSizing = false;
    static bool boundSizingSnap = false;

    if (editTransformDecomposition)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_T))
            mCurrentGizmoOperation = ImGuizmo::TRANSLATE;
        if (ImGui::IsKeyPressed(ImGuiKey_E))
            mCurrentGizmoOperation = ImGuizmo::ROTATE;
        if (ImGui::IsKeyPressed(ImGuiKey_R)) // r Key
            mCurrentGizmoOperation = ImGuizmo::SCALE;
        if (ImGui::RadioButton("Translate", mCurrentGizmoOperation == ImGuizmo::TRANSLATE))
            mCurrentGizmoOperation = ImGuizmo::TRANSLATE;
        ImGui::SameLine();
        if (ImGui::RadioButton("Rotate", mCurrentGizmoOperation == ImGuizmo::ROTATE))
            mCurrentGizmoOperation = ImGuizmo::ROTATE;
        ImGui::SameLine();
        if (ImGui::RadioButton("Scale", mCurrentGizmoOperation == ImGuizmo::SCALE))
            mCurrentGizmoOperation = ImGuizmo::SCALE;
        if (ImGui::RadioButton("Universal", mCurrentGizmoOperation == ImGuizmo::UNIVERSAL))
            mCurrentGizmoOperation = ImGuizmo::UNIVERSAL;
        float matrixTranslation[3], matrixRotation[3], matrixScale[3];
        ImGuizmo::DecomposeMatrixToComponents(matrix, matrixTranslation, matrixRotation, matrixScale);
        ImGui::InputFloat3("Tr", matrixTranslation);
        ImGui::InputFloat3("Rt", matrixRotation);
        ImGui::InputFloat3("Sc", matrixScale);
        ImGuizmo::RecomposeMatrixFromComponents(matrixTranslation, matrixRotation, matrixScale, matrix);

        if (mCurrentGizmoOperation != ImGuizmo::SCALE)
        {
            if (ImGui::RadioButton("Local", mCurrentGizmoMode == ImGuizmo::LOCAL))
                mCurrentGizmoMode = ImGuizmo::LOCAL;
            ImGui::SameLine();
            if (ImGui::RadioButton("World", mCurrentGizmoMode == ImGuizmo::WORLD))
                mCurrentGizmoMode = ImGuizmo::WORLD;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_S))
            useSnap = !useSnap;
        ImGui::Checkbox("##UseSnap", &useSnap);
        ImGui::SameLine();

        switch (mCurrentGizmoOperation)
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
    }

    ImGuiIO& io = ImGui::GetIO();
    float viewManipulateRight = io.DisplaySize.x;
    float viewManipulateTop = 0;
    static ImGuiWindowFlags gizmoWindowFlags = 0;
    //if (useWindow)
    //{
    //    ImGui::SetNextWindowSize(ImVec2(800, 400), ImGuiCond_Appearing);
    //    ImGui::SetNextWindowPos(ImVec2(400, 20), ImGuiCond_Appearing);
    //    ImGui::PushStyleColor(ImGuiCol_WindowBg, (ImVec4)ImColor(0.35f, 0.3f, 0.3f));
    //    ImGui::Begin("Gizmo", 0, gizmoWindowFlags);
    //    ImGuizmo::SetDrawlist();
    //    float windowWidth = (float)ImGui::GetWindowWidth();
    //    float windowHeight = (float)ImGui::GetWindowHeight();
    //    ImGuizmo::SetRect(ImGui::GetWindowPos().x, ImGui::GetWindowPos().y, windowWidth, windowHeight);
    //    viewManipulateRight = ImGui::GetWindowPos().x + windowWidth;
    //    viewManipulateTop = ImGui::GetWindowPos().y;
    //    ImGuiWindow* window = ImGui::GetCurrentWindow();
    //    gizmoWindowFlags = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(window->InnerRect.Min, window->InnerRect.Max) ? ImGuiWindowFlags_NoMove : 0;
    //}
    //else
    {
        ImGuizmo::SetRect(0, 0, io.DisplaySize.x, io.DisplaySize.y);
    }

    //ImGuizmo::DrawGrid(cameraView, cameraProjection, identityMatrix, 100.f);
    //ImGuizmo::DrawCubes(cameraView, cameraProjection, &objectMatrix[0][0], gizmoCount);
    //ImGuizmo::Manipulate(cameraView, cameraProjection, mCurrentGizmoOperation, mCurrentGizmoMode, matrix, NULL, useSnap ? &snap[0] : NULL, boundSizing ? bounds : NULL, boundSizingSnap ? boundsSnap : NULL);
    //
    //ImGuizmo::ViewManipulate(cameraView, camDistance, ImVec2(viewManipulateRight - 128, viewManipulateTop), ImVec2(128, 128), 0x10101010);

    //if (useWindow)
    //{
    //    ImGui::End();
    //    ImGui::PopStyleColor(1);
    //}
}

void SceneView::Inspect(bool& show)
{
	ImGui::Begin("Scene", &show, ImGuiWindowFlags_NoCollapse);

    std::vector<Entity> deleted;

    if (ImGui::TreeNodeEx("Root", ImGuiTreeNodeFlags_DefaultOpen))
    {
        EntityManager::ForEach<Transform>(
            [&](const Entity entity, const Transform& trx)
            {
                bool isParent = false;
                bool isSelected = entity == s_selected;

                ImGuiTreeNodeFlags flags =
                    ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick
                    | (!isParent ? ImGuiTreeNodeFlags_Leaf : 0)
                    | (isSelected ? ImGuiTreeNodeFlags_Selected : 0);

                ImGui::PushID(entity.GetId());
                if (ImGui::TreeNodeEx(trx.GetName().c_str(), flags))
                {
                    if (ImGui::IsItemClicked())
                    {
                        s_selected = entity;
                    }

                    if (ImGui::BeginPopupContextItem())
                    {
                        if (ImGui::MenuItem("Delete"))
                        {
                            deleted.emplace_back(entity);
                        }

                        ImGui::EndPopup();
                    }

                    ImGui::TreePop();
                }
                ImGui::PopID();
            });
        ImGui::TreePop();
    }

	ImGui::End();

    for (auto e : deleted)
        e.Destroy();

    ImGuizmo::SetOrthographic(false);
    ImGuizmo::BeginFrame();

    ImGui::SetNextWindowPos(ImVec2(1024, 100), ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(ImVec2(256, 256), ImGuiCond_Appearing);

    // create a window and insert the inspector
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(ImVec2(320, 340), ImGuiCond_Appearing);
    ImGui::Begin("Editor");
    //if (ImGui::RadioButton("Full view", !useWindow)) useWindow = false;
    //ImGui::SameLine();
    //if (ImGui::RadioButton("Window", useWindow)) useWindow = true;

    ImGui::Text("Camera");
    bool viewDirty = false;
    //if (ImGui::RadioButton("Perspective", isPerspective)) isPerspective = true;
    //ImGui::SameLine();
    //if (ImGui::RadioButton("Orthographic", !isPerspective)) isPerspective = false;
    //if (isPerspective)
    {
        float fov = 60;
        ImGui::SliderFloat("Fov", &fov, 20.f, 110.f);
    }
    //else
    //{
    //    ImGui::SliderFloat("Ortho width", &viewWidth, 1, 20);
    //}
    viewDirty |= ImGui::SliderFloat("Distance", &camDistance, 1.f, 10.f);
    ImGui::SliderInt("Gizmo count", &gizmoCount, 1, 4);

    //if (viewDirty || firstFrame)
    //{
    //    float eye[] = { cosf(camYAngle) * cosf(camXAngle) * camDistance, sinf(camXAngle) * camDistance, sinf(camYAngle) * cosf(camXAngle) * camDistance };
    //    float at[] = { 0.f, 0.f, 0.f };
    //    float up[] = { 0.f, 1.f, 0.f };
    //    LookAt(eye, at, up, cameraView);
    //    firstFrame = false;
    //}

    //ImGui::Text("X: %f Y: %f", io.MousePos.x, io.MousePos.y);
    if (ImGuizmo::IsUsing())
    {
        ImGui::Text("Using gizmo");
    }
    else
    {
        ImGui::Text(ImGuizmo::IsOver() ? "Over gizmo" : "");
        ImGui::SameLine();
        ImGui::Text(ImGuizmo::IsOver(ImGuizmo::TRANSLATE) ? "Over translate gizmo" : "");
        ImGui::SameLine();
        ImGui::Text(ImGuizmo::IsOver(ImGuizmo::ROTATE) ? "Over rotate gizmo" : "");
        ImGui::SameLine();
        ImGui::Text(ImGuizmo::IsOver(ImGuizmo::SCALE) ? "Over scale gizmo" : "");
    }
    ImGui::Separator();
    //for (int matId = 0; matId < gizmoCount; matId++)
    //{
    //    ImGuizmo::SetID(matId);
    //
    //    EditTransform(cameraView, cameraProjection, objectMatrix[matId], lastUsing == matId);
    //    if (ImGuizmo::IsUsing())
    //    {
    //        lastUsing = matId;
    //    }
    //}

    ImGui::End();

    //ImGui::SetNextWindowPos(ImVec2(10, 350), ImGuiCond_Appearing);
    //
    //ImGui::SetNextWindowSize(ImVec2(940, 480), ImGuiCond_Appearing);
    //ImGui::Begin("Other controls");
    //if (ImGui::CollapsingHeader("Zoom Slider"))
    //{
    //    static float uMin = 0.4f, uMax = 0.6f;
    //    static float vMin = 0.4f, vMax = 0.6f;
    //    ImGui::Image((ImTextureID)(uint64_t)procTexture, ImVec2(900, 300), ImVec2(uMin, vMin), ImVec2(uMax, vMax));
    //    {
    //        ImGui::SameLine();
    //        ImGui::PushID(18);
    //        ImZoomSlider::ImZoomSlider(0.f, 1.f, vMin, vMax, 0.01f, ImZoomSlider::ImGuiZoomSliderFlags_Vertical);
    //        ImGui::PopID();
    //    }
    //
    //    {
    //        ImGui::PushID(19);
    //        ImZoomSlider::ImZoomSlider(0.f, 1.f, uMin, uMax);
    //        ImGui::PopID();
    //    }
    //}
    //if (ImGui::CollapsingHeader("Sequencer"))
    //{
    //    // let's create the sequencer
    //    static int selectedEntry = -1;
    //    static int firstFrame = 0;
    //    static bool expanded = true;
    //    static int currentFrame = 100;
    //
    //    ImGui::PushItemWidth(130);
    //    ImGui::InputInt("Frame Min", &mySequence.mFrameMin);
    //    ImGui::SameLine();
    //    ImGui::InputInt("Frame ", &currentFrame);
    //    ImGui::SameLine();
    //    ImGui::InputInt("Frame Max", &mySequence.mFrameMax);
    //    ImGui::PopItemWidth();
    //    Sequencer(&mySequence, &currentFrame, &expanded, &selectedEntry, &firstFrame, ImSequencer::SEQUENCER_EDIT_STARTEND | ImSequencer::SEQUENCER_ADD | ImSequencer::SEQUENCER_DEL | ImSequencer::SEQUENCER_COPYPASTE | ImSequencer::SEQUENCER_CHANGE_FRAME);
    //    // add a UI to edit that particular item
    //    if (selectedEntry != -1)
    //    {
    //        const MySequence::MySequenceItem& item = mySequence.myItems[selectedEntry];
    //        ImGui::Text("I am a %s, please edit me", SequencerItemTypeNames[item.mType]);
    //        // switch (type) ....
    //    }
    //}
    //
    //// Graph Editor
    //static GraphEditor::Options options;
    //static GraphEditorDelegate delegate;
    //static GraphEditor::ViewState viewState;
    //static GraphEditor::FitOnScreen fit = GraphEditor::Fit_None;
    //static bool showGraphEditor = true;
    //
    //if (ImGui::CollapsingHeader("Graph Editor"))
    //{
    //    ImGui::Checkbox("Show GraphEditor", &showGraphEditor);
    //    GraphEditor::EditOptions(options);
    //}

    //ImGui::End();

    //if (showGraphEditor)
    //{
    //    ImGui::Begin("Graph Editor", NULL, 0);
    //    if (ImGui::Button("Fit all nodes"))
    //    {
    //        fit = GraphEditor::Fit_AllNodes;
    //    }
    //    ImGui::SameLine();
    //    if (ImGui::Button("Fit selected nodes"))
    //    {
    //        fit = GraphEditor::Fit_SelectedNodes;
    //    }
    //    GraphEditor::Show(delegate, options, viewState, true, &fit);
    //
    //    ImGui::End();
    //}
}

Camera SceneView::GetCamera()
{
    return s_camera;
}

Entity SceneView::GetSelected()
{
    return s_selected;
}