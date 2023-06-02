#include "Editor/SceneView.hpp"
#include "Engine/Components/Transform.hpp"

#include <imgui.h>

using namespace Engine;
using namespace Editor;

static Entity s_selected = Entity::Invalid();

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
}

Entity SceneView::GetSelected()
{
    return s_selected;
}