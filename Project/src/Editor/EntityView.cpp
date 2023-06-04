#include "Editor/EntityView.hpp"
#include "Editor/SceneView.hpp"
#include "Engine/Ecs.hpp"
#include "Engine/Components/Transform.hpp"
#include "Engine/Components/MeshFilter.hpp"
#include "Engine/Components/MeshRenderer.hpp"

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

static bool s_transformChanged = false;
static Transform s_prevTransform;

static void EditTransform(Transform& cmp)
{
	if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Indent(10);

		//glm::mat4 modelMat = value.GetModel();
		//glm::vec3 pos, rot, scl;

		//ImGuizmo::DecomposeMatrixToComponents(glm::value_ptr(modelMat), glm::value_ptr(pos), glm::value_ptr(rot), glm::value_ptr(scl));

		bool isChanging = false;
		bool hasChanged = false;

		auto pos = cmp.GetPosition();
		auto rot = cmp.GetRotation().EulerAngles();
		auto scl = cmp.GetScale();

		isChanging |= DrawVec3Control("Position", pos, hasChanged);
		isChanging |= DrawVec3Control("Rotation", rot, hasChanged);
		isChanging |= DrawVec3Control("Scale", scl, hasChanged, 1.0f);

		if (!s_transformChanged && isChanging)
		{
			s_transformChanged = true;
			s_prevTransform = cmp;
		}
		
		//Check if transform has moved if so add to command history
		if (s_transformChanged && hasChanged)
		{
			s_transformChanged = false;
			//CommandHistory::Add(new TransformChanged(m_currentEntity, g_oldTransform, value));
		}

		cmp.Set(pos, Quat::Euler(rot.x, rot.y, rot.z), scl);

		ImGui::Unindent(10);
	}
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();
}

static void EditMeshFilter(MeshFilter& cmp)
{
	if (ImGui::CollapsingHeader("Mesh Filter", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Indent(10);

		//ImGui::Text("Mesh: %s", cmp.GetMesh().c_str());
		ImGui::Text("Mesh: %i", cmp.GetMesh());

		ImGui::Unindent(10);
	}
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();
}

static void EditMeshRenderer(MeshRenderer& cmp)
{
	if (ImGui::CollapsingHeader("Mesh Renderer", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Indent(10);

		ImGui::Text("Materials");
		if (ImGui::BeginListBox(""))
		{
			for (const auto& m : cmp.GetMaterials())
			{
				//ImGui::Text(m.c_str());
				ImGui::Text("Material: %i", m);
			}
			ImGui::EndListBox();
		}

		ImGui::Unindent(10);
	}
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();
}

void EntityView::Inspect(bool& show)
{
	ImGui::Begin("Entity", &show, ImGuiWindowFlags_NoCollapse);

	Entity selected = SceneView::GetSelected();
	if (selected.IsValid())
	{
		auto trx = selected.GetComponent<Transform>();
		ImGui::Text("Entity: %s", trx->GetName().c_str());
		EditTransform(*trx.Get());

		if (selected.HasComponent<MeshFilter>())
		{
			auto cmp = selected.GetComponent<MeshFilter>();
			EditMeshFilter(*cmp.Get());
		}

		if (selected.HasComponent<MeshRenderer>())
		{
			auto cmp = selected.GetComponent<MeshRenderer>();
			EditMeshRenderer(*cmp.Get());
		}
	}

	ImGui::End();
}