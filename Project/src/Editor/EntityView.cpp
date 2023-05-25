#include "Editor/EntityView.hpp"

#include <imgui.h>

//using namespace Engine;
using namespace Editor;

void EntityView::Inspect(bool& show)
{
	ImGui::Begin("Entity", &show, ImGuiWindowFlags_NoCollapse);
	ImGui::End();
}