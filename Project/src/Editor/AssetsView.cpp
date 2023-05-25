#include "Editor/AssetsView.hpp"

#include <imgui.h>

//using namespace Engine;
using namespace Editor;

void AssetsView::Inspect(bool& show)
{
	ImGui::Begin("Assets", &show, ImGuiWindowFlags_NoCollapse);
	ImGui::End();
}