#include "Editor/InspectorView.hpp"
#include "Editor/SceneView.hpp"
#include "Editor/AssetsView.hpp"
#include "Editor/Selection.hpp"

#include "Engine/Ecs.hpp"
#include "Framework/Components/Transform.hpp"
#include "Framework/Components/MeshFilter.hpp"
#include "Framework/Components/MeshRenderer.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <IconsFontAwesome5.h>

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

		auto name = cmp.GetName();
		ImGui::Text("Name");
		ImGui::SameLine();
		if (ImGui::InputText("##Name", &name))
			cmp.SetName(name);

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

//template <typename TData>
//static bool EditResource(const char* label, Resource<TData>& res)
//{
//	std::string filename = res.IsValid() ? res.GetFilename() : "";
//	if (ImGui::InputText("##Resource", &filename))
//	{
//		res = Resource<TData>(filename);
//	}
//	ImGui::SameLine();
//	if (ImGui::Button(ICON_FA_FOLDER_OPEN))
//	{
//		if (!res.IsLoaded()) res.Load();
//		return true;
//	}
//	return false;
//}

static void EditMeshFilter(MeshFilter& cmp)
{
	if (ImGui::CollapsingHeader("Mesh Filter", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Indent(10);

		if (ImGui::BeginTable("##MeshTable", 2, ImGuiTableFlags_SizingStretchProp))
		{
			ImGui::TableNextColumn();
			ImGui::Text("Mesh");
			
			ImGui::TableNextColumn();
			//std::string filename = cmp.GetMesh().IsValid() ? cmp.GetMesh().GetFilename() : "";
			//if (ImGui::InputText("##ResourceMesh", &filename))
			//{
			//	//cmp.SetMesh(Resource<Model>(filename));
			//}
			ImGui::SameLine();
			//if (ImGui::Button(ICON_FA_FOLDER_OPEN))
			//{
			//	const auto& res = cmp.GetMesh();
			//	if (!res.IsLoaded()) res.Load();
			//	//Graphics::CreateMesh(res.GetData());
			//}

			ImGui::EndTable();
		}

		ImGui::Unindent(10);
	}
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();
}

//static void EditMaterial(Material& material);

static void EditMeshRenderer(MeshRenderer& cmp)
{
	if (ImGui::CollapsingHeader("Mesh Renderer", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Indent(10);

		if (ImGui::CollapsingHeader("Materials", ImGuiTreeNodeFlags_DefaultOpen))
		{
			//if (ImGui::BeginTable("##MaterialsTable", 2, ImGuiTableFlags_SizingStretchProp))
			//{
			//	std::size_t i = 0;
			//	for (const auto& m : cmp.GetMaterials())
			//	{
			//		ImGui::TableNextColumn();
			//		ImGui::Text("Element %i", i);
			//
			//		ImGui::TableNextColumn();
			//		std::string filename = m.IsValid() ? m.GetFilename() : "";
			//		if (ImGui::InputText("##ResourceMesh", &filename))
			//		{
			//			//cmp.SetMaterial(i, Resource<Material>(filename));
			//		}
			//		ImGui::SameLine();
			//		if (ImGui::Button(ICON_FA_FOLDER_OPEN))
			//		{
			//			const auto& res = cmp.GetMaterial(i);
			//			if (!res.IsLoaded()) res.Load();
			//			//Graphics::CreateMaterial(res.GetData());
			//		}
			//
			//		i++;
			//	}
			//	ImGui::EndTable();
			//}
			//
			////if (ImGui::Button("+"))
			////	cmp.AddMaterial(Resource<Material>());
			//ImGui::SameLine();
			//if (ImGui::Button("-"))
			//	cmp.RemoveMaterial(cmp.GetMaterials().size() - 1);
		}

		ImGui::Unindent(10);
	}
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();
}

/*static void EditMaterial(Material& material)
{
	if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Indent(10);

		if (ImGui::BeginTable("##ParamsTable", 2, ImGuiTableFlags_SizingStretchProp))
		{
			std::size_t i = 0;

			ImGui::PushID((int)i++);
			ImGui::TableNextColumn();
			ImGui::Text("Shader");
			
			ImGui::TableNextColumn();
			std::string filename = material.GetShader().IsValid() ? material.GetShader().GetFilename() : "";
			if (ImGui::InputText("##ResourceShader", &filename))
			{
				material.SetShader(Resource<Shader>(filename));
			}
			ImGui::SameLine();
			if (ImGui::Button(ICON_FA_FOLDER_OPEN))
			{
				const auto& res = material.GetShader();
				if (!res.IsLoaded()) res.Load();
				Graphics::CreateShader(res.GetData());
			}
			ImGui::PopID();

			const auto& shaderRes = material.GetShader();
			if (shaderRes.IsValid() && shaderRes.IsLoaded())
			{
				const auto& shader = shaderRes.GetData();
				const auto& params = shader.GetParams();
				for (const auto& param : params)
				{
					ImGui::PushID((int)i++);
					ImGui::TableNextColumn();
					ImGui::Text(param.name.c_str());

					switch (param.type)
					{
					case ShaderParamType::FLOAT:
					{
						ImGui::TableNextColumn();
						f32 v = material.GetFloat(param.name);
						ImGui::InputFloat("##FloatParam", &v);
						material.SetFloat(param.name, v);
						break;
					}
					case ShaderParamType::VEC4:
					{
						ImGui::TableNextColumn();
						Vec4 v = material.GetVec4(param.name);
						ImGui::InputFloat4("##Vec4Param", v.data);
						material.SetVec4(param.name, v);
						break;
					}
					case ShaderParamType::COLOR:
					{
						ImGui::TableNextColumn();
						Color v = material.GetColor(param.name);
						ImGui::ColorEdit4("##ColorParam", v.data);
						material.SetColor(param.name, v);
						break;
					}
					case ShaderParamType::TEXTURE_2D:
					{
						ImGui::TableNextColumn();
						Resource<Texture2D> v = material.GetTexture2D(param.name);
						std::string filename = v.IsValid() ? v.GetFilename() : "";
						if (ImGui::InputText("##ResourceTexture2D", &filename))
						{
							material.SetTexture2D(param.name, Resource<Texture2D>(filename));
						}
						ImGui::SameLine();
						if (ImGui::Button(ICON_FA_FOLDER_OPEN))
						{
							const auto& res = material.GetTexture2D(param.name);
							if (!res.IsLoaded()) res.Load();
							Graphics::CreateTexture2D(res.GetData());
						}
						break;
					}
					}
					ImGui::PopID();
				}
			}

			ImGui::EndTable();
		}

		ImGui::Unindent(10);
	}
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();
}*/

static std::size_t s_lastResourceHash = 0;
static std::size_t s_lastResourceType = 0;

static void SetLastResource(std::size_t hash, std::size_t type)
{
	if (s_lastResourceHash != 0)
	{
		//if (s_lastResourceType == Type<Material>::Id())
		//{
		//	Resource<Material> res(s_lastResourceHash);
		//	res.Save(res.GetFilename());
		//	//res.Unload();
		//}
	}

	s_lastResourceHash = hash;
	s_lastResourceType = type;
}

void InspectorView::Inspect(bool& show)
{
	ImGui::Begin("Inspector", &show, ImGuiWindowFlags_NoCollapse);

	Handle selected = Selection::GetSelected();

	if (selected.Is<Entity>())
	{
		Entity entity = selected.AsVal<Entity, EntityId>();
		if (entity.IsValid())
		{
			auto trx = entity.GetComponent<Transform>();
			EditTransform(*trx.Get());

			if (entity.HasComponent<MeshFilter>())
			{
				auto cmp = entity.GetComponent<MeshFilter>();
				EditMeshFilter(*cmp.Get());
			}

			if (entity.HasComponent<MeshRenderer>())
			{
				auto cmp = entity.GetComponent<MeshRenderer>();
				EditMeshRenderer(*cmp.Get());
			}
		}
	}

	if (selected.Is<Asset>())
	{
		const Asset& asset = selected.AsRef<Asset>();
		std::size_t hash = 0;
		std::size_t type = 0;

		if (asset.extension == "mat")
		{
			//Resource<Material> materialRes(asset.path);
			//if (!materialRes.IsLoaded()) materialRes.Load();
			//EditMaterial(materialRes.GetData());

			//hash = materialRes.GetHash();
			//type = materialRes.GetDataType();
		}

		if (s_lastResourceHash != hash)
			SetLastResource(hash, type);
	}
	else
	{
		SetLastResource(0, 0);
	}

	ImGui::End();
}