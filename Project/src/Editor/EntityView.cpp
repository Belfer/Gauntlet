#include "Editor/EntityView.hpp"
#include "Editor/SceneView.hpp"
#include "Engine/Ecs.hpp"
#include "Engine/Components/Transform.hpp"

#include <imgui.h>
#include <imgui_internal.h>

using namespace Engine;
using namespace Editor;

static bool DrawVec3Control(const std::string& name, Vec3& value, bool& hasChanged, float resetVal = 0.0f, float columnWidth = 100.f)
{
	bool isChanging = false;

	ImGui::PushID(name.c_str());

	ImGui::Columns(2);
	ImGui::SetColumnWidth(0, columnWidth);

	ImGui::Text(name.c_str());
	ImGui::NextColumn();

	ImGui::PushMultiItemsWidths(3, ImGui::CalcItemWidth());
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
	float lineHeight = GImGui->Font->FontSize + GImGui->Style.FramePadding.y * 2.0f;
	ImVec2 buttonSize(lineHeight + 3.0f, lineHeight);

	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1, 0, 0, 1));
	if (ImGui::Button("X", buttonSize))
	{
		value.x = resetVal;
		isChanging |= true;
	}
	ImGui::PopStyleColor();
	ImGui::SameLine();
	isChanging |= ImGui::DragFloat("##X", &value.x, 0.1f);
	//hasChanged |= checkChanged(value);
	ImGui::PopItemWidth();
	ImGui::SameLine();

	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 1, 0, 1));
	if (ImGui::Button("Y", buttonSize))
	{
		value.y = resetVal;
		isChanging |= true;
	}
	ImGui::PopStyleColor();
	ImGui::SameLine();
	isChanging |= ImGui::DragFloat("##Y", &value.y, 0.1f);
	//hasChanged |= checkChanged(value);


	ImGui::PopItemWidth();
	ImGui::SameLine();


	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 1, 1));
	if (ImGui::Button("Z", buttonSize))
	{
		value.z = resetVal;
		isChanging |= true;
	}
	ImGui::PopStyleColor();
	ImGui::SameLine();
	isChanging |= ImGui::DragFloat("##Z", &value.z, 0.1f);
	//hasChanged |= checkChanged(value);

	ImGui::PopItemWidth();
	ImGui::PopStyleVar();

	ImGui::Columns(1);

	ImGui::PopID();

	return isChanging;
}

static void EditTransform(Transform& trx)
{
	if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
	{
		//ImGui::Indent(m_headerIndentAmount);

		//glm::mat4 modelMat = value.GetModel();
		//glm::vec3 pos, rot, scl;

		//ImGuizmo::DecomposeMatrixToComponents(glm::value_ptr(modelMat), glm::value_ptr(pos), glm::value_ptr(rot), glm::value_ptr(scl));

		bool isChanging = false;
		bool hasChanged = false;

		auto pos = trx.GetPosition();
		isChanging |= DrawVec3Control("Position", pos, hasChanged);
		//isChanging |= DrawVec3Control("Rotation", rot, hasChanged);
		//isChanging |= DrawVec3Control("Scale", scl, hasChanged, 1.0f);

		//if (!g_transformChanged && isChanging)
		//{
		//	g_transformChanged = true;
		//	g_oldTransform = value;
		//}
		//
		//value.SetTransform(pos, rot, scl);

		//Check if transform has moved if so add to command history
		//if (g_transformChanged && hasChanged)
		//{
		//	g_transformChanged = false;
		//	//CommandHistory::Add(new TransformChanged(m_currentEntity, g_oldTransform, value));
		//}
		//
		//value.SetTransform(pos, rot, scl);

		//ImGui::Unindent(m_headerIndentAmount);
	}
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();
}

void EntityView::Inspect(bool& show)
{
	ImGui::Begin("Entity", &show, ImGuiWindowFlags_NoCollapse);

	Entity selected = SceneView::GetSelected();
	auto trx = selected.GetComponent<Transform>();
	if (selected.IsValid())
	{
		ImGui::Text("Entity: %s", trx->GetName().c_str());
		EditTransform(*trx.Get());
	}

	ImGui::End();
}