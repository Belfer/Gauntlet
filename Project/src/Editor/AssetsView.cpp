#include "Editor/AssetsView.hpp"
#include "Editor/Selection.hpp"

#include "Engine/File.hpp"
#include "Engine/Time.hpp"
#include "Engine/Resource.hpp"
#include "Engine/Graphics.hpp"

#include <imgui.h>

using namespace Engine;
using namespace Editor;

static bool s_importing = false;

static Asset* s_root;
static Asset* s_current;

static std::string GetExtension(const std::string& name)
{
	return name.substr(name.find_last_of(".") + 1);
}

static void CacheDirectory(Asset* parent)
{
	std::vector<FileHandle> handles;
	File::ListFiles(parent->path, handles);
	for (const auto& handle : handles)
	{
		Asset* child = new Asset();
		child->path = parent->path + "/" + handle.GetFilename();
		child->name = handle.GetFilename();
		child->extension = GetExtension(child->name);
		child->parent = parent;
		parent->children.emplace_back(child);

		if (handle.IsDirectory())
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

	s_importing = true;
}

bool AssetsView::IsImporting()
{
	return s_importing;
}

static float timer = 0;
static bool popup = false;

void AssetsView::Import()
{
	if (!s_importing)
		return;

	timer += Time::GetDeltaTime();
	if (timer >= 1)
	{
		popup = false;
		s_importing = false;
	}

	auto& io = ImGui::GetIO();
	ImVec2 size = io.DisplaySize; //ImGui::GetMainViewport()->Size;
	ImVec2 center = ImVec2(size.x * 0.5f, size.y * 0.5f); //ImGui::GetMainViewport()->GetCenter();
	ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(size.x * 0.25f, size.y * 0.1f));
	
	if (!popup)
	{
		popup = true;
		ImGui::OpenPopup("Importing");
	}

	if (ImGui::BeginPopupModal("Importing", NULL, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
	{
		if (!s_importing)
			ImGui::CloseCurrentPopup();

		ImGui::ProgressBar(timer * 0.1f);

		ImGui::EndPopup();
	}
}

static void InspectDir(Asset* parent, std::size_t& id)
{
	Handle selected = Selection::GetSelected();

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
				Selection::SetSelected(Handle::CreateRef<Asset>(*node));
			}

			if (node->isDirectory)
			{
				if (ImGui::BeginPopupContextItem())
				{
					if (ImGui::MenuItem("Create"))
					{
						Selection::SetSelected(Handle::CreateRef<Asset>(*node));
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
				Handle selected = Selection::GetSelected();
				Asset* target = selected.Is<Asset>() ? selected.AsPtr<Asset>() : s_root;
				while (!target->isDirectory)
					target = target->parent;

				Resource<Material> materialRes(target->path + "/NewMaterial.mat", ResourceStorage::MEMORY);
				Material material;
				materialRes.Load(&material);
				materialRes.Save(materialRes.GetFilename());
			}

			ImGui::EndMenu();
		}

		ImGui::EndMainMenuBar();
	}

	ImGui::Begin("Assets", &show, ImGuiWindowFlags_NoCollapse);
	
	if (ImGui::IsItemClicked())
	{
		Selection::ClearSelection();
	}

	std::size_t id = 0;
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

	ImGui::End();
}