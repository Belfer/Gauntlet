#include "Editor/AssetsView.hpp"

#include "Engine/File.hpp"

#include <imgui.h>

using namespace Engine;
using namespace Editor;

struct AssetNode
{
	std::string filepath;
	std::string filename;

	AssetNode* parent;

	bool isDirectory = false;
	std::vector<AssetNode> children;
};

static bool initialized = false;
static AssetNode root;
static AssetNode* current;

static void CacheDirectory(AssetNode& root)
{
	std::vector<FileHandle> handles;
	File::ListFiles(root.filepath, handles);
	for (const auto& handle : handles)
	{
		AssetNode node;
		node.filepath = root.filepath + "/" + handle.GetFilename();
		node.filename = handle.GetFilename();
		node.parent = &root;
		node.isDirectory = handle.IsDirectory();
		root.children.emplace_back(node);
	}

	for (auto& node : root.children)
		if (node.isDirectory) CacheDirectory(node);
}

static void Initialize()
{
	initialized = true;

	root.filepath = "[assets]";
	root.filename = "[assets]";
	root.parent = nullptr;
	CacheDirectory(root);

	current = &root;
}

void AssetsView::Inspect(bool& show)
{
	if (!initialized)
	{
		Initialize();
	}

	ImGui::Begin("Assets", &show, ImGuiWindowFlags_NoCollapse);

	//Check if current folder is not the starting folder if so place a back button
	if (current->parent != nullptr)
	{
		if (ImGui::Button("Back"))
		{
			current = current->parent;
		}
	}

	int id = 0;
	int iconSize = 50;

	//Distance between icons
	int padding = 45;
	float BrowserWidth = ImGui::GetContentRegionAvail().x;

	int MaxColumns = static_cast<int>(BrowserWidth / (iconSize + padding));
	if (MaxColumns <= 1)
	{
		MaxColumns = 1;
	}
	ImGui::Columns(MaxColumns, 0, false);

	//Loop over all Items in current directory
	auto& children = current->children;
	for (auto& node : children)
	{
		// Get path and name
		//auto& path = directoryEntry.path();
		//auto relativePath = std::filesystem::relative(path, basePath);
		//std::string fileName = relativePath.filename().string();
		//
		//if (strcmp(relativePath.extension().string().c_str(), ".json") == 0) {
		//	continue;
		//}

		//EditorTextureData curTextureData;
		ImGui::PushID(id);

		//Check if it is a folder or a file
		if (node.isDirectory)
		{
			//curTextureData = m_iconTextures.at("Folder");
			//if (ImGui::ImageButton("", (void*)static_cast<intptr_t>(curTextureData.textureID), ImVec2(50, 50)))
			if (ImGui::Button(node.filename.c_str()))
			{
				current = &node;
			}
			//ImGui::Text(fileName.c_str());
		}
		else
		{
			//Check what file we are dealing with and change texture accordingly.
			//if (relativePath.extension().string() == ".ktx")
			//{
			//	curTextureData = m_iconTextures.at("Texture");
			//}
			//else if (relativePath.extension().string() == ".wav")
			//{
			//	curTextureData = m_iconTextures.at("Audio");
			//}
			//else
			//{
			//	curTextureData = m_iconTextures.at("File");
			//}

			ImGui::BeginGroup();
			//if (ImGui::ImageButton("", (void*)static_cast<intptr_t>(curTextureData.textureID), ImVec2(50, 50)))
			//{
			//	if (relativePath.extension().string() == ".kplvl") {
			//		//TODO: Make this dubble click possible ?
			//		SceneManager::OpenScene(path.string());
			//	}
			//	if (relativePath.extension().string() == ".KPF")
			//	{
			//		std::string tempPath = relativePath.string();
			//		std::replace(tempPath.begin(), tempPath.end(), '\\', '/');
			//		tempPath = "/" + tempPath;
			//		Entity e = PrefabCreator::LoadEntityPrefab(tempPath);
			//
			//	}
			//}
			//
			//if (ImGui::IsItemHovered() && ImGui::GetIO().MouseClicked[1])
			//{
			//	ImGui::OpenPopup("ContextRC");
			//}
			//
			//
			//if (relativePath.extension().string() == ".ktx")
			//{
			//	if (ImGui::BeginDragDropSource())
			//	{
			//		//TODO TEMP USE OF CHERNO IMPLEMENTATION, NEED TO FIND A WAY TO JUST USE STRINGS INSTEAD OF WCHAR
			//
			//		//Get the Data you want to send
			//		const wchar_t* itemPath = relativePath.c_str();
			//
			//		//Set the payload typeID, data and the size of the data
			//		ImGui::SetDragDropPayload("BrowserTexture", itemPath, (wcslen(itemPath) + 1) * sizeof(wchar_t));
			//		//Text to display what u are dragging
			//		ImGui::Text(fileName.c_str());
			//		ImGui::EndDragDropSource();
			//	}
			//}
			//if (relativePath.extension().string() == ".ksh")
			//{
			//	if (ImGui::BeginDragDropSource())
			//	{
			//		//TODO TEMP USE OF CHERNO IMPLEMENTATION, NEED TO FIND A WAY TO JUST USE STRINGS INSTEAD OF WCHAR
			//
			//		//Get the Data you want to send
			//		const wchar_t* itemPath = relativePath.c_str();
			//
			//		//Set the payload typeID, data and the size of the data
			//		ImGui::SetDragDropPayload("BrowserShader", itemPath, (wcslen(itemPath) + 1) * sizeof(wchar_t));
			//		//Text to display what u are dragging
			//		ImGui::Text(fileName.c_str());
			//		ImGui::EndDragDropSource();
			//	}
			//}
			//
			//if (relativePath.extension().string() == ".wav")
			//{
			//	if (ImGui::BeginDragDropSource())
			//	{
			//		//Get the Data you want to send
			//		const wchar_t* itemPath = relativePath.c_str();
			//
			//		//Set the payload typeID, data and the size of the data
			//		ImGui::SetDragDropPayload("BrowserAudio", itemPath, (wcslen(itemPath) + 1) * sizeof(wchar_t));
			//		//Text to display what u are dragging
			//		ImGui::Text(fileName.c_str());
			//		ImGui::EndDragDropSource();
			//	}
			//}
			//
			//if (relativePath.extension().string() == ".kplvl")
			//{
			//	if (ImGui::BeginDragDropSource())
			//	{
			//		const wchar_t* itemPath = relativePath.c_str();
			//
			//		ImGui::SetDragDropPayload("BrowserNewLevel", itemPath, (wcslen(itemPath) + 1) * sizeof(wchar_t));
			//		ImGui::Text(fileName.c_str());
			//		ImGui::EndDragDropSource();
			//	}
			//}
			//
			//if (relativePath.extension().string() == ".KPF")
			//{
			//	if (ImGui::BeginDragDropSource())
			//	{
			//		//Get the Data you want to send
			//		const wchar_t* itemPath = relativePath.c_str();
			//		//Set the payload typeID, data and the size of the data
			//		ImGui::SetDragDropPayload("BrowserPrefab", itemPath, (wcslen(itemPath) + 1) * sizeof(wchar_t));
			//		//Text to display what u are dragging
			//		ImGui::Text(fileName.c_str());
			//		ImGui::EndDragDropSource();
			//	}
			//}
			
			ImGui::Text(node.filename.c_str());
			ImGui::EndGroup();

			//Create a small hover in case names are to long
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
			{
				ImGui::BeginTooltip();
				ImGui::Text(node.filename.c_str());
				ImGui::EndTooltip();
			}
		}

		//if (ImGui::BeginPopupContextItem("ContextRC"))
		//{
		//	if (ImGui::MenuItem("Delete"))
		//	{
		//		std::remove(path.string().c_str());
		//	}
		//	ImGui::EndPopup();
		//}

		ImGui::PopID();
		ImGui::NextColumn();
		id++;

	}
	ImGui::End();
}