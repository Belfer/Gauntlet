#include "Editor/GameObjectView.hpp"

#include "Framework/GameObject.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <implot.h>
#include <IconsFontAwesome5.h>

using namespace Engine;
using namespace Editor;

static std::string s_selected;

void GameObjectView::Inspect(bool& show)
{
	const auto& gos = GameObject::GetMetaGameObjects();
	ImGui::Begin("GameObjects");

	if (ImGui::BeginListBox("##GameObjectsListBox"))
	{
		for (const auto& name : gos)
		{
			if (ImGui::Selectable(name.c_str(), name == s_selected))
			{
				s_selected = name;
			}
		}
		ImGui::EndListBox();
	}

	if (ImGui::Button("Add"))
	{
		if (!s_selected.empty())
			GameObject::New(s_selected);
	}

	ImGui::End();
}