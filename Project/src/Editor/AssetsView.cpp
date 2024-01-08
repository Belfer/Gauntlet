#include "Editor/AssetsView.hpp"
#include "Editor/Selection.hpp"
#include "Editor/AssetImporter.hpp"

#include "Engine/Core/File.hpp"
#include "Engine/Core/Time.hpp"
#include "Engine/Core/Resource.hpp"

#include "Engine/Modules/Graphics.hpp"

#include <imgui.h>
#include <IconsFontAwesome5.h>

static Asset* s_root;
static Asset* s_current;

static bool s_importing = false;
static List<String> s_importList;
static int s_currentImport = 0;

static void CacheDirectory(Asset* parent)
{
	List<FileHandle> files;
	File::ListFiles(parent->path, files);
	for (const auto& file : files)
	{
		Asset* child = new Asset();
		child->path = parent->path + "/" + file.filename;
		child->name = file.filename;
		child->extension = File::GetExt(child->name);
		child->parent = parent;
		parent->children.Add(child);

		if (child->extension == "glb")
		{
			s_importList.Add(child->path);
		}

		if (file.isDirectory)
		{
			child->isDirectory = true;
			CacheDirectory(child);
		}
	}
}

void AssetsView::Initialize()
{
	s_root = new Asset();
	s_root->path = "[assets]";
	s_root->name = "";
	s_root->extension = "";
	s_root->parent = nullptr;
	s_root->isDirectory = true;

	CacheDirectory(s_root);
	s_current = s_root;

	s_importing = s_importList.Count() > 0;
}

bool AssetsView::IsImporting()
{
	return s_importing;
}

void AssetsView::Import()
{
	if (!s_importing)
		return;

	float progress = (float)(s_currentImport + 1) / (s_importList.Count() + 1);
	if (s_currentImport >= s_importList.Count())
	{
		s_importing = false;
	}

	if (s_importing)
	{
		const auto& current = s_importList[s_currentImport++];
		if (!AssetImporter::ImportModel(current))
		{
			ENGINE_ASSERT(false, "Failed to import asset!");
		}
	}

	auto& io = ImGui::GetIO();
	ImVec2 size = io.DisplaySize; //ImGui::GetMainViewport()->Size;
	ImVec2 center = ImVec2(size.x * 0.5f, size.y * 0.5f); //ImGui::GetMainViewport()->GetCenter();
	ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(size.x * 0.25f, size.y * 0.1f));

	static bool s_popup = false;
	if (!s_popup)
	{
		s_popup = true;
		ImGui::OpenPopup("Importing");
	}
	
	if (ImGui::BeginPopupModal("Importing", NULL, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
	{
		if (!s_importing)
			ImGui::CloseCurrentPopup();

		ImGui::ProgressBar(progress);

		ImGui::EndPopup();
	}
}

static void InspectDir(Asset* parent, SizeType& id)
{
	Object selected = Selection::GetSelected();

	auto& children = parent->children;
	for (auto node : children)
	{
		bool isParent = node->isDirectory;
		bool isSelected = selected.Is<Asset>() ? node->path == selected.AsRef<Asset>().path : false;

		ImGuiTreeNodeFlags flags =
			ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanFullWidth
			| (!isParent ? ImGuiTreeNodeFlags_Leaf : 0)
			| (isSelected ? ImGuiTreeNodeFlags_Selected : 0);

		ImGui::PushID((int)id++);
		if (ImGui::TreeNodeEx(node->name.c_str(), flags))
		{
			if (ImGui::IsItemClicked() && !node->isDirectory)
			{
				Selection::SetSelected(Object::CreateRef<Asset>(*node));
			}

			if (node->isDirectory)
			{
				if (ImGui::BeginPopupContextItem())
				{
					if (ImGui::MenuItem("Create"))
					{
						Selection::SetSelected(Object::CreateRef<Asset>(*node));
						ImGui::OpenPopup("CreatePopup");
					}

					ImGui::EndPopup();
				}

				InspectDir(node, id);
			}
			else
			{
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
				{
					ImGui::BeginTooltip();
					ImGui::Text(node->path.c_str());
					ImGui::EndTooltip();
				}
			}

			ImGui::TreePop();
		}
		ImGui::PopID();
	}
}

void AssetsView::Inspect(bool& show)
{
	if (ImGui::BeginMainMenuBar())
	{
		if (ImGui::BeginMenu("Assets"))
		{
			if (ImGui::MenuItem("New Material"))
			{
				Object selected = Selection::GetSelected();
				Asset* target = selected.Is<Asset>() ? selected.AsPtr<Asset>() : s_root;
				while (!target->isDirectory)
					target = target->parent;

				//Resource<Material> materialRes(target->path + "/NewMaterial.mat", ResourceStorage::MEMORY);
				//Material material;
				//materialRes.Load(&material);
				//materialRes.Save(materialRes.GetFilename());
			}

			ImGui::EndMenu();
		}

		ImGui::EndMainMenuBar();
	}

	ImGui::Begin(ICON_FA_IMAGES"  Assets", &show, ImGuiWindowFlags_NoCollapse);
	
	ImGui::BeginChild("left pane", ImVec2(150, 0), true);

	if (ImGui::IsItemClicked())
	{
		Selection::ClearSelection();
	}

	SizeType id = 0;
	InspectDir(s_root, id);
	
	auto& io = ImGui::GetIO();
	ImVec2 size = io.DisplaySize; //ImGui::GetMainViewport()->Size;
	ImVec2 center = ImVec2(size.x * 0.5f, size.y * 0.5f); //ImGui::GetMainViewport()->GetCenter();
	ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(size.x * 0.25f, size.y * 0.25f));

	if (ImGui::BeginPopupModal("CreatePopup", NULL, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
	{
		if (ImGui::Button("Cancel"))
			ImGui::CloseCurrentPopup();

		ImGui::EndPopup();
	}

	ImGui::EndChild();

	ImGui::SameLine();

	ImGui::BeginGroup();
	// TODO: Files goes here
	ImGui::EndGroup();

	ImGui::End();
}