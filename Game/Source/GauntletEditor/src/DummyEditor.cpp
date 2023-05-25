#include "DummyEditor.hpp"

#include <imgui.h>

using namespace Gauntlet;

void DummyEditor::Inspect(bool& show)
{
	if (ImGui::BeginMainMenuBar())
	{
		if (ImGui::BeginMenu("Custom"))
		{
			if (ImGui::MenuItem("DummyEditor"))
				show = !show;

			ImGui::EndMenu();
		}
		ImGui::EndMainMenuBar();
	}

	if (show)
	{
		ImGui::Begin("DummyEditor", &show, ImGuiWindowFlags_NoCollapse);
		ImGui::End();
	}
}