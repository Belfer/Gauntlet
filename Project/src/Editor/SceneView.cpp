#include "Editor/SceneView.hpp"

#include <imgui.h>

//using namespace Engine;
using namespace Editor;

void SceneView::Inspect(bool& show)
{
	ImGui::Begin("Scene", &show, ImGuiWindowFlags_NoCollapse);
	ImGui::End();
}