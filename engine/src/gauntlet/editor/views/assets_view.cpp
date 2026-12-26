#include "gauntlet/editor/views/inputmap_inspector.hpp"
#include "gauntlet/editor/views/assets_view.hpp"

#include "gauntlet/editor/core/assets.hpp"
#include "gauntlet/editor/core/selection.hpp"
#include "gauntlet/editor/core/asset_importer.hpp"
#include "gauntlet/editor/core/toolbar.hpp"
#include "gauntlet/editor/views/script_view.hpp"
#include "gauntlet/editor/views/asset_editor_view.hpp"
#include "gauntlet/editor/views/particle_inspector.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/json.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/time.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <gauntlet/framework/gameobject.hpp>
#include <gauntlet/framework/resources/data_asset.hpp>
#include <gauntlet/framework/resources/material.hpp>
#include <gauntlet/framework/resources/animation.hpp>
#include <gauntlet/framework/resources/skeleton.hpp>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <IconsFontAwesome5.h>

static TreeNodeId g_selectedFolder = INVALID_TREENODE_ID;

static TreeNodeId g_fileEditNode = INVALID_TREENODE_ID;
static bool g_fileEditFocused = false;
static String g_fileEditName;

static bool g_showNewAssetPopup = false;
static bool g_newFileIsShader = false;	// the New File dialog makes a starter shader

// Delete asks first, and says what uses the file (or anything in the folder).
static String g_deletePath;
static List<String> g_deleteUsers;
static bool g_deleteRequest = false;
static bool g_deleteIsFolder = false;
static TreeNodeId g_openFolderRequest = INVALID_TREENODE_ID; // opened after the grid is drawn

// Folder history for back / forward, by path: the asset tree is rebuilt when files change.
static List<String> g_history;
static SizeType g_historyIndex = 0;

// Reveal: the asset to flash, since when, and whether to scroll to it and bring the panel up.
static String g_pingPath;
static f64 g_pingTime = 0.0;
static bool g_pingScroll = false;
static bool g_focusRequest = false;
static bool g_showRequest = false;

static String NormalizePath(String path)
{
	std::replace(path.begin(), path.end(), '\\', '/');
	return path;
}

static TreeNodeId FindAsset(TreeNodeId nodeId, const String& path)
{
	const auto& tree = AssetManager::GetAssetTree();
	const auto& node = tree.GetNode(nodeId);
	if (NormalizePath(node.data.path) == path)
		return nodeId;
	for (auto child : node.children)
	{
		const TreeNodeId found = FindAsset(child, path);
		if (found != INVALID_TREENODE_ID)
			return found;
	}
	return INVALID_TREENODE_ID;
}

static TreeNodeId FindFolder(TreeNodeId nodeId, const String& path)
{
	const auto& tree = AssetManager::GetAssetTree();
	const auto& node = tree.GetNode(nodeId);
	if (node.data.path == path)
		return nodeId;
	for (auto child : node.children)
	{
		if (!tree.GetNode(child).data.isDirectory)
			continue;
		const TreeNodeId found = FindFolder(child, path);
		if (found != INVALID_TREENODE_ID)
			return found;
	}
	return INVALID_TREENODE_ID;
}

// Shows a folder in the grid, remembering it for back / forward.
static void OpenFolder(TreeNodeId id)
{
	const auto& tree = AssetManager::GetAssetTree();
	if (!tree.IsValid(id) || id == g_selectedFolder)
		return;

	g_selectedFolder = id;
	const String& path = tree.GetNode(id).data.path;
	if (!g_history.empty())
		g_history.erase(g_history.begin() + g_historyIndex + 1, g_history.end());
	g_history.push_back(path);
	g_historyIndex = g_history.size() - 1;
}

static void StepHistory(int delta)
{
	const i64 index = (i64)g_historyIndex + delta;
	if (index < 0 || index >= (i64)g_history.size())
		return;
	const TreeNodeId id = FindFolder(AssetManager::GetAssetRootId(), g_history[(SizeType)index]);
	if (id == INVALID_TREENODE_ID)
		return;
	g_historyIndex = (SizeType)index;
	g_selectedFolder = id;
}

static void OpenParentFolder()
{
	const auto& tree = AssetManager::GetAssetTree();
	if (tree.IsValid(g_selectedFolder) && tree.GetNode(g_selectedFolder).parent != INVALID_TREENODE_ID)
		OpenFolder(tree.GetNode(g_selectedFolder).parent);
}

// Back, forward and up, then the folder's path with each part clickable (like Unreal's
// content browser). The mouse's back / forward buttons and Backspace work too.
static void ShowNavigationBar()
{
	const auto& tree = AssetManager::GetAssetTree();
	if (!tree.IsValid(g_selectedFolder))
		g_selectedFolder = AssetManager::GetAssetRootId();
	if (g_history.empty())
	{
		g_history.push_back(tree.GetNode(g_selectedFolder).data.path);
		g_historyIndex = 0;
	}

	const bool canBack = g_historyIndex > 0;
	const bool canForward = g_historyIndex + 1 < g_history.size();
	const bool canUp = tree.GetNode(g_selectedFolder).parent != INVALID_TREENODE_ID;

	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
	auto navButton = [](const char* label, const char* tip, bool enabled)
	{
		ImGui::BeginDisabled(!enabled);
		const bool pressed = ImGui::Button(label);
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("%s", tip);
		ImGui::SameLine(0, 2);
		return pressed;
	};
	if (navButton(ICON_FA_ARROW_LEFT, "Back (mouse back button)", canBack)) StepHistory(-1);
	if (navButton(ICON_FA_ARROW_RIGHT, "Forward (mouse forward button)", canForward)) StepHistory(1);
	if (navButton(ICON_FA_LEVEL_UP_ALT, "Up a folder (Backspace)", canUp)) OpenParentFolder();
	ImGui::SameLine(0, 10);

	// Breadcrumbs, root first
	List<TreeNodeId> chain;
	for (TreeNodeId id = g_selectedFolder; id != INVALID_TREENODE_ID; id = tree.GetNode(id).parent)
		chain.insert(chain.begin(), id);

	TreeNodeId open = INVALID_TREENODE_ID;
	for (SizeType i = 0; i < chain.size(); i++)
	{
		const auto& node = tree.GetNode(chain[i]);
		const bool last = i + 1 == chain.size();
		ImGui::PushID((int)i);
		if (!last)
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		const String label = i == 0 ? String(ICON_FA_FOLDER "  ") + node.data.name : node.data.name;
		if (ImGui::Button(label.c_str()))
			open = chain[i];
		if (!last)
			ImGui::PopStyleColor();

		// Drop an asset on a crumb to move it there
		if (ImGui::BeginDragDropTarget())
		{
			const ImGuiPayload* payload = ImGui::GetDragDropPayload();
			if (payload && payload->Data && payload->DataType[0] != '\0' && std::strcmp(payload->DataType, "entity") != 0
				&& ImGui::AcceptDragDropPayload(payload->DataType))
			{
				const String from = (const char*)payload->Data;
				const String name = from.substr(from.find_last_of("\\/") + 1);
				// The registry keeps its id, so references hold.
				AssetRegistry::Move(from, node.data.path + "/" + name);
			}
			ImGui::EndDragDropTarget();
		}
		ImGui::PopID();

		if (!last)
		{
			ImGui::SameLine(0, 0);
			ImGui::TextDisabled(ICON_FA_CHEVRON_RIGHT);
			ImGui::SameLine(0, 0);
		}
	}
	ImGui::PopStyleColor();

	if (open != INVALID_TREENODE_ID)
		OpenFolder(open);
}

void AssetsView::Initialize()
{
	g_selectedFolder = AssetManager::GetAssetRootId();
}

void AssetsView::Shutdown()
{
}

static void ShowFileTree(TreeNodeId nodeId)
{
	const auto& node = AssetManager::GetAssetTree().GetNode(nodeId);

	if (!node.data.isDirectory)
		return;

	bool isParent = false;
	for (auto childIndex : node.children)
	{
		const auto& child = AssetManager::GetAssetTree().GetNode(childIndex);
		if (child.data.isDirectory)
		{
			isParent = true;
			break;
		}
	}

	bool isSelected = g_selectedFolder == nodeId;

	ImGuiTreeNodeFlags flags =
		ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth
		| (!isParent ? ImGuiTreeNodeFlags_Leaf : 0)
		| (isSelected ? ImGuiTreeNodeFlags_Selected : 0);

	ImGui::PushID(node.data.path.c_str());
	if (ImGui::TreeNodeEx(node.data.name.c_str(), flags))
	{
		if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
		{
			OpenFolder(nodeId);
		}

		for (auto childIndex : node.children)
		{
			ShowFileTree(childIndex);
		}

		ImGui::TreePop();
	}
	ImGui::PopID();
}

static List<SizeType> GetSortedNodes(const Tree<Asset>& assetTree, const List<TreeNodeId>& nodes)
{
	List<SizeType> indices(nodes.size());
	for (SizeType i = 0; i < nodes.size(); ++i)
	{
		indices[i] = i;
	}

	std::sort(indices.begin(), indices.end(),
		[&](SizeType a, SizeType b)
		{
			const auto& na = assetTree.GetNode(nodes[a]);
			const auto& nb = assetTree.GetNode(nodes[b]);
			return na.data.extension < nb.data.extension;
		});

	return indices;
}

static void ProcessFolderImport(TreeNodeId id, const Asset& asset)
{
	const auto& node = AssetManager::GetAssetTree().GetNode(id);
	for (auto childId : node.children)
	{
		const auto& child = AssetManager::GetAssetTree().GetNode(childId);
		const auto& childAsset = child.data;

		bool isModel =
			childAsset.extension == "glb" ||
			childAsset.extension == "fbx" ||
			childAsset.extension == "obj";

		if (isModel)
		{
			AssetImporter::ImportModel(childAsset.path);
		}

		bool isTexture = childAsset.extension == "png";
		if (isTexture)
		{
			AssetImporter::ImportTexture(childAsset.path);
		}
	}
}

static void ProcessAssetContextMenu(TreeNodeId id, const Asset& asset)
{
	if (asset.isDirectory)
	{
		if (ImGui::MenuItem("Import"))
		{
			ProcessFolderImport(id, asset);
		}
	}
	else
	{
		bool isModel =
			asset.extension == "glb" ||
			asset.extension == "fbx" ||
			asset.extension == "obj";

		if (isModel && ImGui::MenuItem("Import"))
		{
			AssetImporter::ImportModel(asset.path);
		}

		bool isTexture = asset.extension == "png";
		if (isTexture && ImGui::MenuItem("Import"))
		{
			AssetImporter::ImportTexture(asset.path);
		}
	}
}

static const char* GetAssetIcon(bool isDirectory, const String& extension)
{
	if (isDirectory)
	{
		return ICON_FA_FOLDER;
	}
	else
	{
		static Hash<String> hashFn;
		struct HashToIcon
		{
			SizeType hash = 0;
			const char* icon = nullptr;
		};
		static HashToIcon g_icons[] =
		{
			{ hashFn("mesh"),		ICON_FA_SHAPES },
			{ hashFn("material"),	ICON_FA_BOWLING_BALL },
			{ hashFn("skeleton"),	ICON_FA_SKULL_CROSSBONES },
			{ hashFn("animation"),	ICON_FA_RUNNING },
			{ hashFn("scene"),		ICON_FA_MAP },
			{ hashFn("gameobject"),	ICON_FA_CUBES },
			{ hashFn("data"),		ICON_FA_DATABASE },
			{ hashFn("wren"),		ICON_FA_CODE },
			{ hashFn("texture"),	ICON_FA_IMAGE },
			{ hashFn("shader"),		ICON_FA_YIN_YANG },
			{ hashFn("glsl"),		ICON_FA_CODE },
			{ hashFn("audio"),		ICON_FA_MUSIC },
			{ hashFn("terrain"),	ICON_FA_MOUNTAIN },
			{ hashFn("inputmap"),	ICON_FA_GAMEPAD },
			{ hashFn("particles"),	ICON_FA_FIRE },
		};
		static SizeType g_iconsCount = GAUNTLET_ARRAYSIZE(g_icons);

		SizeType hash = hashFn(extension);
		for (SizeType i = 0; i < g_iconsCount; ++i)
		{
			if (hash == g_icons[i].hash)
				return g_icons[i].icon;
		}
		return ICON_FA_FILE;
	}
}

// Tints each asset type so the grid can be scanned by colour as well as by shape.
static ImVec4 GetAssetIconColor(bool isDirectory, const String& extension)
{
	if (isDirectory)						return ImVec4(0.95f, 0.70f, 0.32f, 1.0f); // amber
	if (extension == "scene")				return ImVec4(0.98f, 0.55f, 0.25f, 1.0f);
	if (extension == "gameobject")			return ImVec4(0.45f, 0.75f, 0.98f, 1.0f);
	if (extension == "data")				return ImVec4(0.70f, 0.85f, 0.95f, 1.0f);
	if (extension == "wren")				return ImVec4(0.55f, 0.85f, 0.50f, 1.0f);
	if (extension == "shader")				return ImVec4(0.75f, 0.60f, 0.98f, 1.0f);
	if (extension == "mesh")				return ImVec4(0.50f, 0.80f, 0.85f, 1.0f);
	if (extension == "material")			return ImVec4(0.95f, 0.55f, 0.70f, 1.0f);
	if (extension == "inputmap")			return ImVec4(0.70f, 0.85f, 0.40f, 1.0f);
	if (extension == "particles")			return ImVec4(1.00f, 0.65f, 0.30f, 1.0f);
	if (extension == "texture" || extension == "png") return ImVec4(0.85f, 0.80f, 0.45f, 1.0f);
	if (extension == "skeleton" || extension == "animation") return ImVec4(0.85f, 0.85f, 0.80f, 1.0f);
	if (extension == "wav" || extension == "ogg" || extension == "audio") return ImVec4(0.40f, 0.85f, 0.75f, 1.0f);
	return ImVec4(0.60f, 0.62f, 0.66f, 1.0f);
}

static void ShowAssetIcon(f32 cellSize, TreeNodeId id, const Asset& asset)
{
	ObjectRef selected = Selection::GetSelected();

	bool isSelected = false;
	if (selected.Is<TreeNodeId>())
	{
		auto selectedNodeId = *selected.As<TreeNodeId>();
		if (AssetManager::GetAssetTree().IsValid(selectedNodeId))
		{
			const auto& selectedNode = AssetManager::GetAssetTree().GetNode(selectedNodeId);
			isSelected = asset.path == selectedNode.data.path;
		}
		else
		{
			Selection::ClearSelection();
		}
	}

	// Flat tiles: no background until hovered, accent tint when selected.
	const ImGuiStyle& style = ImGui::GetStyle();
	ImGui::PushStyleColor(ImGuiCol_Button, isSelected ? style.Colors[ImGuiCol_HeaderActive] : ImVec4(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, style.Colors[ImGuiCol_HeaderHovered]);
	ImGui::PushStyleColor(ImGuiCol_Text, GetAssetIconColor(asset.isDirectory, asset.extension));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
	ImGui::PushFont(Toolbar::GetLargeIconFont());
	if (ImGui::Button(GetAssetIcon(asset.isDirectory, asset.extension), ImVec2(cellSize, cellSize * 0.8f)))
		Selection::SetSelected(Object<TreeNodeId>(id));
	ImGui::PopFont();
	ImGui::PopStyleVar();
	ImGui::PopStyleColor(3);

	// A revealed asset: scrolled to, with an outline that fades out.
	if (!g_pingPath.empty() && NormalizePath(asset.path) == g_pingPath)
	{
		if (g_pingScroll)
		{
			ImGui::SetScrollHereY(0.5f);
			g_pingScroll = false;
		}
		const f32 t = (f32)(ImGui::GetTime() - g_pingTime);
		if (t < 2.0f)
		{
			const f32 pulse = 0.5f + 0.5f * std::cos(t * 9.0f);
			const f32 alpha = (1.0f - t / 2.0f) * (0.55f + 0.45f * pulse);
			const ImVec4 accent = style.Colors[ImGuiCol_DragDropTarget];
			ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
				ImGui::GetColorU32(ImVec4(accent.x, accent.y, accent.z, alpha)), 6.0f, 0, 2.5f);
		}
		else
		{
			g_pingPath.clear();
		}
	}

	if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
	{
		if (asset.isDirectory)
		{
			g_openFolderRequest = id;
		}
		else if (asset.extension == "scene")
		{
			Toolbar::OpenScene(asset.path);
		}
		else if (AssetEditorView::CanOpen(asset.path))
		{
			AssetEditorView::Open(asset.path);
		}
		else if (asset.extension == "wren" || asset.extension == "shader" || asset.extension == "glsl" || asset.extension == "txt"
			|| asset.extension == "json" || asset.extension == "md")
		{
			ScriptView::Open(asset.path);
		}
	}

	if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
	{
		ImGui::OpenPopup("AssetContextMenu");
	}

	if (ImGui::BeginPopup("AssetContextMenu"))
	{
		ProcessAssetContextMenu(id, asset);

		if (ImGui::MenuItem("Delete..."))
		{
			g_deletePath = asset.path;
			g_deleteIsFolder = asset.isDirectory;
			g_deleteUsers = AssetRegistry::GetUsers(asset.path);
			g_deleteRequest = true;
		}
		ImGui::EndPopup();
	}

	static ImGuiID fileSourceId = ImGui::GetCurrentWindow()->GetID("file");
	if (!asset.isDirectory)
	{
		//ImGui::PushID(fileSourceId);
		if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
		{
			ImGui::SetDragDropPayload(asset.extension.c_str(), asset.path.c_str(), asset.path.size() + 1, ImGuiCond_Once);
			ImGui::Text(asset.name.c_str());
			ImGui::EndDragDropSource();
		}
		//ImGui::PopID();
	}
	else
	{
		if (ImGui::BeginDragDropTarget())
		{
			// Drop an asset on a folder to move it there.
			const ImGuiPayload* payload = ImGui::GetDragDropPayload();
			if (payload && payload->Data && payload->DataType[0] != '\0' && std::strcmp(payload->DataType, "entity") != 0
				&& ImGui::AcceptDragDropPayload(payload->DataType))
			{
				const String from = (const char*)payload->Data;
				const String name = from.substr(from.find_last_of("\\/") + 1);
				if (from != asset.path && from.rfind(asset.path + "/", 0) != 0)
					AssetRegistry::Move(from, asset.path + "/" + name);
			}
			ImGui::EndDragDropTarget();
		}
	}

}

static void ShowAssetLabel(f32 cellSize, TreeNodeId id, const Asset& asset)
{
	if (g_fileEditNode == id)
	{
		if (!g_fileEditFocused)
		{
			g_fileEditFocused = true;
			ImGui::SetKeyboardFocusHere();
		}

		// Show input text box for renaming. Shaders, includes and scripts are found by their name, so
		// a name another one has shows red and isn't taken.
		const String newPath = asset.path.substr(0, asset.path.find_last_of("\\/")) + "/" + g_fileEditName;
		const String taken = newPath != asset.path ? AssetRegistry::NameTakenBy(newPath) : String();
		if (!taken.empty())
		{
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
			ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.25f, 0.25f, 1.0f));
			ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
		}
		const bool entered = ImGui::InputText("##EditFilePath", &g_fileEditName, ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue);
		const bool left = ImGui::IsItemDeactivated();
		if (!taken.empty())
		{
			ImGui::PopStyleVar();
			ImGui::PopStyleColor(2);
			if (ImGui::IsItemHovered() || ImGui::IsItemActive())
				ImGui::SetTooltip("%s already has this name", taken.c_str());
		}
		if (entered && !taken.empty())
		{
			// Keep editing: the name can't be used.
			g_fileEditFocused = false;
		}
		else if (entered || left)
		{
			// Apply changes (or drop them, when the name is taken). Renaming keeps the asset's id, so
			// references hold.
			if (taken.empty())
				AssetRegistry::Move(asset.path, newPath);

			g_fileEditNode = INVALID_TREENODE_ID;
			g_fileEditFocused = false;
			g_fileEditName.clear();
		}
	}
	else
	{
		// Show the file name on one centred line, shortened with an ellipsis when too long.
		String label = asset.name;
		if (ImGui::CalcTextSize(label.c_str()).x > cellSize)
		{
			while (label.size() > 1 && ImGui::CalcTextSize((label + "...").c_str()).x > cellSize)
				label.pop_back();
			label += "...";
		}
		const f32 labelWidth = ImGui::CalcTextSize(label.c_str()).x;
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (cellSize - labelWidth) * 0.5f);
		ImGui::TextUnformatted(label.c_str());

		// Show tooltip of full path when hovering with delay
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
		{
			ImGui::BeginTooltip();
			ImGui::Text(asset.path.c_str());
			ImGui::EndTooltip();
		}

		// Check for double click and enter edit mode
		if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
		{
			g_fileEditNode = id;
			g_fileEditName = asset.name;
		}
	}
}

static void ShowGridList(const ImGuiTextFilter& filter)
{
	if (g_selectedFolder == INVALID_TREENODE_ID)
		return;

	const float cellPadding = 10.0f;
	const float cellSize = 88.0f;
	const int columns = (int)((ImGui::GetContentRegionAvail().x + cellPadding) / (cellSize + cellPadding));

	TreeNodeId deleteFile = INVALID_TREENODE_ID;

	int id = 0;
	if (columns > 0)
	{
		ImGui::Columns(columns, NULL, false);

		const auto& node = AssetManager::GetAssetTree().GetNode(g_selectedFolder);
		auto indices = GetSortedNodes(AssetManager::GetAssetTree(), node.children);

		for (auto index : indices)
		{
			auto childId = node.children[index];
			const auto& child = AssetManager::GetAssetTree().GetNode(childId);

			if (!filter.PassFilter(child.data.name.c_str()))
				continue;

			ImGui::PushID(child.data.path.c_str());

			ImGui::BeginGroup();

			ShowAssetIcon(cellSize, childId, child.data);
			ShowAssetLabel(cellSize, childId, child.data);
			
			ImGui::EndGroup();
			ImGui::NextColumn();

			ImGui::PopID();
		}
		ImGui::Columns(1); // Reset to single column
	}
}

// New Asset > Shader: an unlit shader that compiles, with one property, to start from.
static String StarterShader(const String& name)
{
	return
		"#pragma property Tint color (1, 1, 1, 1)\n"
		"// " + name + ": unlit, one colour. #pragma property lines are what a material can set;\n"
		"// #include \"File.glsl\" brings in shared code by its file name.\n"
		"#ifdef VERTEX\n"
		"layout (location = 0) in vec3 Position;\n"
		"layout (location = 1) in vec4 Color;\n"
		"layout (location = 2) in vec3 Normal;\n"
		"layout (location = 3) in vec3 Tangent;\n"
		"layout (location = 4) in vec2 UV;\n"
		"\n"
		"layout (std140) uniform ConstantBuffer\n"
		"{\n"
		"    mat4 ViewMtx;\n"
		"    mat4 ProjMtx;\n"
		"    mat4 ViewProjMtx;\n"
		"    vec4 FrameParams; // x: time (s), y: viewport width, z: viewport height\n"
		"};\n"
		"\n"
		"layout (std140) uniform ModelBuffer\n"
		"{\n"
		"    mat4 WorldMtx;\n"
		"    mat4 MeshMtx;\n"
		"    ivec4 LightIndices;\n"
		"};\n"
		"\n"
		"out vec2 Frag_UV;\n"
		"\n"
		"void main()\n"
		"{\n"
		"    Frag_UV = UV;\n"
		"    gl_Position = ViewProjMtx * WorldMtx * MeshMtx * vec4(Position, 1.0);\n"
		"}\n"
		"#endif\n"
		"\n"
		"#ifdef PIXEL\n"
		"layout (location = 0) out vec4 Out_Color;\n"
		"\n"
		"in vec2 Frag_UV;\n"
		"\n"
		"void main()\n"
		"{\n"
		"    // DisplayToHdr turns a colour as picked into the value that tonemaps back to it.\n"
		"    Out_Color = vec4(DisplayToHdr(Tint.rgb), Tint.a);\n"
		"}\n"
		"#endif\n";
}

// The name a new file gets: a starter shader's ".shader" can be left out.
static String NewFileName(const String& typed)
{
	if (!g_newFileIsShader || typed.empty())
		return typed;
	const SizeType dot = typed.find_last_of('.');
	return dot != String::npos && typed.substr(dot) == ".shader" ? typed : typed + ".shader";
}

// What's wrong with a new file's name, or empty when it can be made.
static String NewFileProblem(const String& folder, const String& name)
{
	if (name.empty())
		return g_newFileIsShader ? "Type a name, e.g. Water" : "Type a name with its extension, e.g. player.wren";
	if (name.find_first_of("/\\:*?\"<>|") != String::npos)
		return "A name can't have / \\ : * ? \" < > or |";
	const SizeType dot = name.find_last_of('.');
	if (dot == String::npos || dot == 0 || dot + 1 == name.size())
		return "Give it an extension: .wren, .shader, .glsl, .md, ...";
	if (File::Exists(folder + "/" + name))
		return name + " is already in this folder";
	const String taken = AssetRegistry::NameTakenBy(folder + "/" + name);
	if (!taken.empty())
		return taken + " already has this name";
	return String();
}

// New File...: an empty file of any kind, named with its extension. Text files open in the
// script editor.
static void ShowNewFilePopup()
{
	static String s_name;
	static bool s_focus = false;
	if (g_showNewAssetPopup)
	{
		g_showNewAssetPopup = false;
		s_name.clear();
		s_focus = true;
		ImGui::OpenPopup("New File");
	}

	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal("New File", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		return;
	const String name = NewFileName(s_name);

	const String folder = g_selectedFolder != INVALID_TREENODE_ID ? AssetManager::GetAssetTree().GetNode(g_selectedFolder).data.path : String("[assets]");
	ImGui::TextDisabled("In %s", folder.c_str());
	if (s_focus)
	{
		ImGui::SetKeyboardFocusHere();
		s_focus = false;
	}
	const String problem = NewFileProblem(folder, name);
	const bool bad = !problem.empty() && !s_name.empty();
	if (bad)
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22.0f);
	const bool entered = ImGui::InputTextWithHint("##name", g_newFileIsShader ? "Name.shader" : "Name.ext", &s_name, ImGuiInputTextFlags_EnterReturnsTrue);
	if (bad)
		ImGui::PopStyleColor();
	if (bad)
		ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", problem.c_str());
	else if (!problem.empty())
		ImGui::TextDisabled("%s", problem.c_str());
	else
		ImGui::TextDisabled("Shaders, includes and scripts need a name no other file has");

	ImGui::BeginDisabled(!problem.empty());
	const bool create = ImGui::Button("Create") || (entered && problem.empty());
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
		ImGui::CloseCurrentPopup();
	else if (entered && !problem.empty())
		s_focus = true;	// keep typing

	if (create)
	{
		const String path = folder + "/" + name;
		const String stem = name.substr(0, name.find_last_of('.'));
		if (WriteFileAtomic(path, g_newFileIsShader ? StarterShader(stem) : String()))
		{
			AssetRegistry::NotifySaved(path);
			const String ext = name.substr(name.find_last_of('.') + 1);
			if (ext == "wren" || ext == "shader" || ext == "glsl" || ext == "txt" || ext == "json" || ext == "md")
				ScriptView::Open(path);
			g_pingPath = path;
			g_pingTime = ImGui::GetTime();
			g_pingScroll = true;
		}
		else
			GAUNTLET_LOGE("Couldn't create {}", path);
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

// Delete...: asks first, and lists what still uses the file or folder.
static void ShowDeletePopup()
{
	if (g_deleteRequest)
	{
		g_deleteRequest = false;
		ImGui::OpenPopup("Delete");
	}
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal("Delete", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		return;

	const String name = g_deletePath.substr(g_deletePath.find_last_of("\\/") + 1);
	const bool folder = g_deleteIsFolder;
	ImGui::Text("Delete %s%s?", name.c_str(), folder ? " and everything in it" : "");
	ImGui::TextDisabled("%s", g_deletePath.c_str());
	if (!g_deleteUsers.empty())
	{
		ImGui::Spacing();
		const ImVec4 warn(1.0f, 0.75f, 0.25f, 1.0f);
		ImGui::TextColored(warn, ICON_FA_EXCLAMATION_TRIANGLE "  Still used by %d %s:", int(g_deleteUsers.size()), g_deleteUsers.size() == 1 ? "file" : "files");
		const f32 rows = f32(Math::Min<SizeType>(g_deleteUsers.size(), 10));
		ImGui::BeginChild("users", ImVec2(ImGui::GetFontSize() * 30.0f, rows * ImGui::GetTextLineHeightWithSpacing() + ImGui::GetStyle().WindowPadding.y * 2), true);
		for (const String& user : g_deleteUsers)
			ImGui::TextUnformatted(user.c_str());
		ImGui::EndChild();
		ImGui::TextColored(warn, "They'll lose it: references to it become missing.");
	}
	ImGui::Spacing();
	ImGui::TextDisabled("This can't be undone.");

	if (!g_deleteUsers.empty())
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.15f, 0.15f, 1.0f));
	const bool confirm = ImGui::Button(g_deleteUsers.empty() ? "Delete" : "Delete anyway");
	if (!g_deleteUsers.empty())
		ImGui::PopStyleColor();
	ImGui::SameLine();
	if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
		ImGui::CloseCurrentPopup();
	else if (confirm)
	{
		File::Delete(g_deletePath);
		AssetRegistry::NotifyDeleted(g_deletePath);
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

// A new empty scene. Double-click it to open it.
static void NewSceneAsset()
{
	if (g_selectedFolder == INVALID_TREENODE_ID)
		return;
	const auto& folderPath = AssetManager::GetAssetTree().GetNode(g_selectedFolder).data.path;
	String path = folderPath + "/NewScene.scene";
	for (i32 i = 1; File::Exists(path); ++i)
		path = folderPath + "/NewScene" + std::to_string(i) + ".scene";
	Scene::Create(path); // the asset watcher picks the new file up
	g_pingPath = path;
	g_pingTime = ImGui::GetTime();
	g_pingScroll = true;
}

// A new animation clip or skeleton, in the JSON form that's written by hand (RESOURCE_SYSTEM.md,
// file formats) and edited in the Asset Editor.
template <typename T>
static void NewJsonAsset(const String& stem, const String& ext, T data)
{
	if (g_selectedFolder == INVALID_TREENODE_ID)
		return;
	const auto& folderPath = AssetManager::GetAssetTree().GetNode(g_selectedFolder).data.path;
	String path = folderPath + "/" + stem + ext;
	for (i32 i = 1; File::Exists(path); ++i)
		path = folderPath + "/" + stem + std::to_string(i) + ext;
	data.SetBinaryFile(false);
	Resource<T>::Create(data, stem).Save(path); // the asset watcher picks the new file up
	g_pingPath = path;
	g_pingTime = ImGui::GetTime();
	g_pingScroll = true;
}

// A new material: no shader yet, pick one in the inspector.
static void NewMaterialAsset()
{
	if (g_selectedFolder == INVALID_TREENODE_ID)
		return;
	const auto& folderPath = AssetManager::GetAssetTree().GetNode(g_selectedFolder).data.path;
	String path = folderPath + "/NewMaterial.material";
	for (i32 i = 1; File::Exists(path); ++i)
		path = folderPath + "/NewMaterial" + std::to_string(i) + ".material";
	Resource<Material>::Create(Material(), "New material").Save(path); // the asset watcher picks the new file up
}

// A new particle effect: one emitter of glowing dots, to change in the Asset Editor.
static void NewParticleEffectAsset()
{
	if (g_selectedFolder == INVALID_TREENODE_ID)
		return;
	const auto& folderPath = AssetManager::GetAssetTree().GetNode(g_selectedFolder).data.path;
	String path = folderPath + "/NewEffect.particles";
	for (i32 i = 1; File::Exists(path); ++i)
		path = folderPath + "/NewEffect" + std::to_string(i) + ".particles";
	Resource<ParticleEffect>::Create(ParticleInspector::MakeStarter(), "New effect").Save(path); // the asset watcher picks the new file up
	g_pingPath = path;
	g_pingTime = ImGui::GetTime();
	g_pingScroll = true;
}

static void SaveGameObject(EntityId entityId)
{
	if (g_selectedFolder == INVALID_TREENODE_ID)
		return;

	auto& gameObj = GameObject::Find(Scene::GetCurrent(), entityId);
	const auto& folderPath = AssetManager::GetAssetTree().GetNode(g_selectedFolder).data.path;
	String path = folderPath + "/" + gameObj.GetName() + ".gameobject";

	// The object now comes from the new .gameobject asset, which holds its values.
	GameObject::Save(gameObj, path);
	gameObj.SetAsset(path);
	while (!gameObj.GetProperties().empty())
		gameObj.ClearProperty(gameObj.GetProperties().front().name);
}

// A new .gameobject asset: the class's own components and defaults, ready to fill in.
static void NewGameObjectAsset(const String& className)
{
	if (g_selectedFolder == INVALID_TREENODE_ID)
		return;

	const auto& folderPath = AssetManager::GetAssetTree().GetNode(g_selectedFolder).data.path;
	String path = folderPath + "/" + className + ".gameobject";
	for (i32 i = 1; File::Exists(path); ++i)
		path = folderPath + "/" + className + std::to_string(i) + ".gameobject";

	GameObjectData data{ className, className, Entity::Invalid() };
	GameObjectData::Save(path, data); // the asset watcher picks the new file up
}

// A new .data asset of a script class that extends DataAsset, with the class's defaults.
static void NewDataAsset(const String& className)
{
	if (g_selectedFolder == INVALID_TREENODE_ID)
		return;

	const auto& folderPath = AssetManager::GetAssetTree().GetNode(g_selectedFolder).data.path;
	String path = folderPath + "/" + className + ".data";
	for (i32 i = 1; File::Exists(path); ++i)
		path = folderPath + "/" + className + std::to_string(i) + ".data";

	DataAsset data;
	data.className = className;
	Resource<DataAsset>::Create(data, className).Save(path); // the asset watcher picks the new file up
}

void AssetsView::Present(bool& show)
{
	static float leftPanelWidth = 200.0f;
	static bool leftPanelActive = true;

	if (g_focusRequest)
	{
		ImGui::SetNextWindowFocus();
		g_focusRequest = false;
	}
	ImGui::Begin(ICON_FA_IMAGES "  Assets###Assets", &show, ImGuiWindowFlags_NoCollapse);

	ImGui::BeginChild("left_panel", ImVec2(leftPanelWidth, 0), true);

	if (ImGui::IsItemClicked())
	{
		Selection::ClearSelection();
	}

	ShowFileTree(AssetManager::GetAssetRootId());

	ImGui::EndChild();
	ImGui::SameLine();

	// Adjust the splitter
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));

	ImGui::Button(ICON_FA_GRIP_LINES_VERTICAL, ImVec2(10.0f, -1.0f));

	if (ImGui::IsItemActive())
	{
		leftPanelWidth += ImGui::GetIO().MouseDelta.x;
	}

	ImGui::PopStyleColor(3);
	ImGui::SameLine();

	// Right panel with grid list of files
	ImGui::BeginChild("right_panel", ImVec2(0, 0), true);

	ImGui::BeginChild("search_panel", ImVec2(0, ImGui::GetFrameHeightWithSpacing()), false);

	ShowNavigationBar();

	static ImGuiTextFilter filter;
	const float searchW = 220.0f;
	ImGui::SameLine();
	ImGui::SetCursorPosX(Math::Max(ImGui::GetCursorPosX() + 8.0f, ImGui::GetWindowContentRegionMax().x - searchW));
	ImGui::SetNextItemWidth(searchW - ImGui::GetFrameHeight() - 4.0f);
	if (ImGui::InputTextWithHint("##search", ICON_FA_SEARCH "  Search", filter.InputBuf, IM_ARRAYSIZE(filter.InputBuf)))
		filter.Build();
	ImGui::SameLine(0, 4);
	if (ImGui::Button(ICON_FA_TIMES))
	{
		filter.Clear();
	}

	ImGui::EndChild();

	ImGui::BeginChild("grid_panel", ImVec2(0, 0), true);

	if (ImGui::BeginDragDropTargetCustom(ImGui::GetCurrentWindow()->ContentRegionRect, ImGui::GetCurrentWindow()->ID))
	{
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("entity"))
		{
			EntityId entityId = *(const EntityId*)payload->Data;
			SaveGameObject(entityId);
		}

		ImGui::EndDragDropTarget();
	}

	if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
	{
		ImGui::OpenPopup("AssetPanelContextMenu");
	}

	bool newAssetPopup = false;
	if (ImGui::BeginPopup("AssetPanelContextMenu"))
	{
		if (ImGui::MenuItem("New Folder"))
		{
			const auto& node = AssetManager::GetAssetTree().GetNode(g_selectedFolder);
			File::CreateDirectory(File::GetPath(node.data.path + "/NewFolder"));
		}

		if (ImGui::MenuItem("New File..."))
		{
			newAssetPopup = true;
			g_newFileIsShader = false;
		}

		// The engine's own formats.
		if (ImGui::BeginMenu("New Asset"))
		{
			if (ImGui::MenuItem("Scene"))
				NewSceneAsset();
			if (ImGui::MenuItem("Material"))
				NewMaterialAsset();
			if (ImGui::MenuItem("Particle Effect"))
				NewParticleEffectAsset();
			if (ImGui::MenuItem("Shader..."))
			{
				newAssetPopup = true;
				g_newFileIsShader = true;
			}
			if (ImGui::MenuItem("Input Map"))
			{
				const auto& node = AssetManager::GetAssetTree().GetNode(g_selectedFolder);
				InputMapInspector::CreateAsset(node.data.path);
			}
			if (ImGui::MenuItem("Animation"))
				NewJsonAsset<Animation>("NewAnimation", ".animation", Animation("NewAnimation", 30.0f, 30.0f, {}));
			if (ImGui::MenuItem("Skeleton"))
				NewJsonAsset<Skeleton>("NewSkeleton", ".skeleton", Skeleton());
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("New GameObject"))
		{
			for (const auto& className : GameObject::GetClasses())
				if (ImGui::MenuItem(className.c_str()))
					NewGameObjectAsset(className);
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("New Data Asset"))
		{
			for (const auto& className : DataAsset::GetClasses())
				if (ImGui::MenuItem(className.c_str()))
					NewDataAsset(className);
			if (DataAsset::GetClasses().empty())
				ImGui::TextDisabled("Declare one in a script: class Sword is DataAsset { ... }");
			ImGui::EndMenu();
		}

		ImGui::EndPopup();
	}

	ShowGridList(filter);

	ImGui::EndChild();

	ImGui::EndChild();

	// Back / forward mouse buttons and Backspace
	if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
	{
		if (ImGui::IsMouseClicked(3)) StepHistory(-1);
		if (ImGui::IsMouseClicked(4)) StepHistory(1);
	}
	if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !ImGui::GetIO().WantTextInput)
	{
		if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) OpenParentFolder();
		if (ImGui::IsKeyPressed(ImGuiKey_F2, false) && Selection::GetSelected().Is<TreeNodeId>())
		{
			const TreeNodeId id = *Selection::GetSelected().As<TreeNodeId>();
			if (AssetManager::GetAssetTree().IsValid(id))
			{
				g_fileEditNode = id;
				g_fileEditName = AssetManager::GetAssetTree().GetNode(id).data.name;
			}
		}
	}
	if (g_openFolderRequest != INVALID_TREENODE_ID)
	{
		OpenFolder(g_openFolderRequest);
		g_openFolderRequest = INVALID_TREENODE_ID;
	}

	if (newAssetPopup)
		g_showNewAssetPopup = true;

	ShowNewFilePopup();
	ShowDeletePopup();

	ImGui::End();
}

void AssetsView::Reveal(const String& path)
{
	const String wanted = NormalizePath(path);
	const TreeNodeId id = FindAsset(AssetManager::GetAssetRootId(), wanted);
	if (id == INVALID_TREENODE_ID)
	{
		GAUNTLET_LOGW("{} isn't in the project's assets", path);
		return;
	}
	const TreeNodeId parent = AssetManager::GetAssetTree().GetNode(id).parent;
	if (parent != INVALID_TREENODE_ID)
		OpenFolder(parent);
	g_pingPath = wanted;
	g_pingTime = ImGui::GetTime();
	g_pingScroll = true;
	g_focusRequest = true;
	g_showRequest = true;
}

bool AssetsView::ConsumeShowRequest()
{
	const bool show = g_showRequest;
	g_showRequest = false;
	return show;
}
