#include "gauntlet/editor/views/inspector_view.hpp"

#include "gauntlet/editor/core/assets.hpp"
#include "gauntlet/editor/core/command.hpp"
#include "gauntlet/editor/core/asset_picker.hpp"
#include "gauntlet/editor/core/selection.hpp"
#include "gauntlet/editor/views/scene_view.hpp"
#include "gauntlet/editor/views/assets_view.hpp"
#include "gauntlet/editor/views/asset_inspector.hpp"

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/inspector.hpp>

#include <gauntlet/framework/gameobject.hpp>
#include <gauntlet/framework/components/animator.hpp>
#include <gauntlet/framework/components/audio_listener.hpp>
#include <gauntlet/framework/components/audio_source.hpp>
#include <gauntlet/framework/components/camera.hpp>
#include <gauntlet/framework/components/character_controller.hpp>
#include <gauntlet/framework/components/collider.hpp>
#include <gauntlet/framework/components/light.hpp>
#include <gauntlet/framework/components/mesh_filter.hpp>
#include <gauntlet/framework/components/mesh_renderer.hpp>
#include <gauntlet/framework/components/rigidbody.hpp>
#include <gauntlet/framework/components/spline.hpp>
#include <gauntlet/framework/components/transform.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <IconsFontAwesome5.h>

#include <algorithm>
#include <cctype>
#include <functional>

static Resource<Material> g_selectedMaterial;
static String g_selectedMaterialPath;

static GameObjectData g_selectedAsset;
static String g_selectedAssetPath;

// The inspector's asset reference: see AssetPicker::Field.
static const char* AssetField(const char* id, const String& path, const char* type, int trailingButtons = 0, const char* empty = "None", bool allowNone = false)
{
	AssetPicker::FieldOptions options;
	options.trailingButtons = trailingButtons;
	options.empty = empty;
	options.allowNone = allowNone;
	return AssetPicker::Field(id, path, type, options);
}

// Inline materials (RESOURCE_SYSTEM.md, section 5) -------------------------------------------
// A material can live inside the scene instead of its own file. The slot's menu makes a new one,
// makes a unique inline copy of a file material, or saves an inline one as a file under the same
// id, so every reference to it holds. Saving an object as a .gameobject takes its inline
// materials into that file.

static bool InspectMaterialData(Material& data);	// the Material inspector, further down

// Where a material made inline here is saved: the scene being edited.
static String InlineContainer()
{
	return Scene::GetCurrentPath();
}

// "[assets]/Scenes/crypt.scene" + "Glow" -> "[assets]/Scenes/crypt_Glow.material", not taken.
static String InlineFilePath(const String& container, const String& name)
{
	String clean;
	for (char c : name)
		clean += (std::isalnum((unsigned char)c) || c == '_' || c == '-') ? c : '_';
	const String base = File::RemoveExt(container) + "_" + clean;
	String path = base + ".material";
	for (int i = 2; File::Exists(path); i++)
		path = base + "_" + std::to_string(i) + ".material";
	return path;
}

// The "..." menu next to a material slot. Returns the material to put in the slot, if it changed.
static bool MaterialSlotMenu(const char* id, const Resource<Material>& material, Resource<Material>& replacement)
{
	bool changed = false;
	const bool isInline = material.GetOrigin() == ResourceOrigin::SUBRESOURCE && material.HasReference();
	const String popup = String("##MaterialMenu") + id;
	if (ImGui::Button((String(ICON_FA_ELLIPSIS_V) + popup + "Button").c_str()))
		ImGui::OpenPopup(popup.c_str());
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Inline material: new, make inline, save as file");
	if (ImGui::BeginPopup(popup.c_str()))
	{
		const String container = InlineContainer();
		if (ImGui::MenuItem(ICON_FA_PLUS "  New inline material", nullptr, false, !container.empty()))
		{
			Material* data = new Material();
			if (material)
				data->SetShader(material.GetData().GetShader());	// keep the shader it had
			replacement = Resource<Material>::CreateInline(data, container, ResourceCache::UniqueInlineName(container, "Material"));
			changed = true;
		}
		if (ImGui::MenuItem(ICON_FA_CLONE "  Make inline (a unique copy)", nullptr, false, material && !isInline && !container.empty()))
		{
			String name = material.GetPath();
			name = File::RemoveExt(name.substr(name.find_last_of("/#") + 1));
			replacement = material.CopyInline(container, ResourceCache::UniqueInlineName(container, name.empty() ? String("Material") : name));
			changed = true;
		}
		if (ImGui::MenuItem(ICON_FA_SAVE "  Save as file", nullptr, false, isInline && material))
		{
			const String path = InlineFilePath(ResourceCache::GetContainer(material.GetHandle()), material.GetPath().substr(material.GetPath().find('#') + 1));
			if (material.Save(path))
			{
				GAUNTLET_LOGI("Saved the inline material as {}; references to it now find it there", path);
				replacement = material;
				changed = true;
			}
		}
		ImGui::EndPopup();
	}
	return changed;
}

// An inline material's own values, edited in place under its slot.
static void InlineMaterialEditor(const char* id, const Resource<Material>& material)
{
	if (material.GetOrigin() != ResourceOrigin::SUBRESOURCE || !material)
		return;
	ImGui::PushID(id);
	if (ImGui::TreeNode("##inline", "%s  Inline: %s", ICON_FA_CUBE, material.GetPath().substr(material.GetPath().find('#') + 1).c_str()))
	{
		if (InspectMaterialData(material.GetData()))
			SceneUndo::MarkChanged("Edit inline material");
		ImGui::TreePop();
	}
	ImGui::PopID();
}

// One row per property a script declares with #!property(...). A value set here shows in
// full text; an inherited one (from its .gameobject asset or the script) is greyed out.
struct PropertyAccess
{
	std::function<const GameObjectProperty*(const String&)> resolve;
	std::function<bool(const String&)> isOwn;
	std::function<void(const GameObjectProperty&)> set;
	std::function<void(const String&)> clear;
	const char* resetTip;
};

static bool InspectProperties(const String& className, const PropertyAccess& access)
{
	if (!GameObject::IsRegistered(className))
	{
		ImGui::TextDisabled("Script class '%s' isn't loaded.", className.c_str());
		return false;
	}

	const auto& decls = GameObject::GetClassMetaData(className).properties;
	if (decls.empty())
		return false;

	bool changed = false;
	if (!ImGui::BeginTable("##ScriptProperties", 2, ImGuiTableFlags_SizingStretchProp))
		return false;
	ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 90.0f);
	ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);

	for (const auto& decl : decls)
	{
		const String& name = decl.defaultValue.name;
		const GameObjectProperty* current = access.resolve(name);
		GameObjectProperty value = current ? *current : decl.defaultValue;
		value.name = name;
		const bool own = access.isOwn(name);

		ImGui::PushID(name.c_str());
		ImGui::TableNextColumn();
		ImGui::AlignTextToFramePadding();
		if (own)
			ImGui::Text("%s", name.c_str());
		else
			ImGui::TextDisabled("%s", name.c_str());
		if (!decl.tip.empty() && ImGui::IsItemHovered())
			ImGui::SetTooltip("%s", decl.tip.c_str());

		ImGui::TableNextColumn();
		ImGui::SetNextItemWidth(-30.0f);
		bool edited = false;
		switch (decl.type)
		{
		case GameObjectPropertyType::FLOAT:
			if (decl.min < decl.max)
				edited = ImGui::SliderFloat("##v", &value.value.x, decl.min, decl.max);
			else
				edited = ImGui::DragFloat("##v", &value.value.x, 0.05f);
			break;
		case GameObjectPropertyType::INT:
		{
			int v = (int)std::round(value.value.x);
			if (decl.min < decl.max)
				edited = ImGui::SliderInt("##v", &v, (int)decl.min, (int)decl.max);
			else
				edited = ImGui::DragInt("##v", &v);
			value.value.x = (f32)v;
			break;
		}
		case GameObjectPropertyType::BOOL:
		{
			bool v = value.value.x != 0.0f;
			edited = ImGui::Checkbox("##v", &v);
			value.value.x = v ? 1.0f : 0.0f;
			break;
		}
		case GameObjectPropertyType::STRING:
			edited = ImGui::InputText("##v", &value.text);
			break;
		case GameObjectPropertyType::COLOR:
			edited = ImGui::ColorEdit4("##v", value.value.data, ImGuiColorEditFlags_Float);
			break;
		case GameObjectPropertyType::VEC3:
			edited = ImGui::DragFloat3("##v", value.value.data, 0.05f);
			break;
		case GameObjectPropertyType::ASSET:
		{
			if (const char* path = AssetField("##v", value.text, decl.ext.empty() ? "gameobject" : decl.ext.c_str(), own ? 1 : 0, "None", true))
			{
				value.text = path;
				edited = true;
			}
			break;
		}
		}

		if (edited)
		{
			access.set(value);
			changed = true;
		}

		if (own)
		{
			ImGui::SameLine();
			if (ImGui::SmallButton(ICON_FA_UNDO))
			{
				access.clear(name);
				changed = true;
			}
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", access.resetTip);
		}
		ImGui::PopID();
	}

	ImGui::EndTable();
	return changed;
}

template <>
class Inspector<GameObjectBase>
{
public:
	static void Inspect(GameObjectBase& obj)
	{
		ImGui::Text("Name");
		ImGui::SameLine();
		ImGui::InputText("##Name", &obj.m_name);

		if (ImGui::CollapsingHeader("Script", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);
			ImGui::TextDisabled("Class");
			ImGui::SameLine(110);
			ImGui::Text("%s", obj.GetClassName().c_str());

			const String& asset = obj.GetAsset();
			if (!asset.empty())
			{
				ImGui::TextDisabled("Asset");
				ImGui::SameLine(110);
				ImGui::Text("%s", asset.substr(asset.find_last_of('/') + 1).c_str());
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("%s", asset.c_str());
			}

			PropertyAccess access{
				[&obj](const String& name) { return obj.GetProperty(name); },
				[&obj](const String& name) { return obj.FindOwnProperty(name) != nullptr; },
				[&obj](const GameObjectProperty& prop) { obj.SetProperty(prop); },
				[&obj](const String& name) { obj.ClearProperty(name); },
				asset.empty() ? "Reset to the script's default" : "Reset to the asset's value" };
			InspectProperties(obj.GetClassName(), access);

			// Push this object's values into its .gameobject asset, so every object using it gets them.
			if (!asset.empty() && !obj.GetProperties().empty() && File::Exists(asset))
			{
				if (ImGui::Button(ICON_FA_UPLOAD"  Apply to asset"))
				{
					GameObjectData data = GameObjectData::Load(asset);
					for (const auto& prop : obj.GetProperties())
					{
						auto it = std::find_if(data.properties.begin(), data.properties.end(),
							[&prop](const GameObjectProperty& p) { return p.name == prop.name; });
						if (it != data.properties.end())
							*it = prop;
						else
							data.properties.emplace_back(prop);
					}
					GameObjectData::Save(asset, data);
					GameObject::InvalidateAsset(asset);
					if (g_selectedAssetPath == asset)
						g_selectedAssetPath.clear();
					while (!obj.GetProperties().empty())
						obj.ClearProperty(obj.GetProperties().front().name);
				}
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("Move the values set here into %s", asset.c_str());
			}
			ImGui::Unindent(10);
		}
		ImGui::Spacing();
	}
};

// A .gameobject asset: a script class plus its property values and starting components.
static void InspectGameObjectAsset(const String& path)
{
	if (g_selectedAssetPath != path)
	{
		try
		{
			g_selectedAsset = GameObjectData::Load(path);
			g_selectedAssetPath = path;
		}
		catch (std::exception& e)
		{
			ImGui::TextDisabled("Can't read %s: %s", path.c_str(), e.what());
			return;
		}
	}

	auto& data = g_selectedAsset;
	if (ImGui::CollapsingHeader("GameObject", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Indent(10);
		ImGui::TextDisabled("Name");
		ImGui::SameLine(110);
		ImGui::Text("%s", data.name.c_str());
		ImGui::TextDisabled("Class");
		ImGui::SameLine(110);
		ImGui::Text("%s", data.className.c_str());
		if (!data.asset.empty())
		{
			ImGui::TextDisabled("Based on");
			ImGui::SameLine(110);
			ImGui::Text("%s", data.asset.substr(data.asset.find_last_of('/') + 1).c_str());
		}
		ImGui::TextDisabled("Components");
		ImGui::SameLine(110);
		ImGui::Text("%d", (int)data.components.size());
		ImGui::Spacing();

		PropertyAccess access{
			[&data](const String& name) { return GameObject::ResolveProperty(data.className, data.asset, data.properties, name); },
			[&data](const String& name)
			{
				return std::any_of(data.properties.begin(), data.properties.end(), [&name](const GameObjectProperty& p) { return p.name == name; });
			},
			[&data](const GameObjectProperty& prop)
			{
				for (auto& p : data.properties)
					if (p.name == prop.name) { p = prop; return; }
				data.properties.emplace_back(prop);
			},
			[&data](const String& name)
			{
				data.properties.erase(std::remove_if(data.properties.begin(), data.properties.end(),
					[&name](const GameObjectProperty& p) { return p.name == name; }), data.properties.end());
			},
			"Reset to the script's default" };

		if (InspectProperties(data.className, access))
		{
			GameObjectData::Save(path, data);
			GameObject::InvalidateAsset(path);
		}

		ImGui::Spacing();
		ImGui::TextDisabled("Drag it into the Scene view to add one to the scene.");
		ImGui::Unindent(10);
	}
}

template <>
class Inspector<Animator>
{
public:
	static void DebugDraw(const Mat4& trx, const Animator& cmp)
	{
		if (!cmp.m_skeleton)
			return;

		const auto& skelData = cmp.m_skeleton.GetData();
		const auto& boneTree = skelData.GetBoneTree();
		const auto& boneMap = skelData.GetBoneMap();

		const auto& boneMatrices = cmp.m_boneMatrices2;

		boneTree.Recurse(boneTree.GetRoot(),
			[&](TreeNodeId nodeId, const TreeNode<String>& node)
			{
				if (node.parent == INVALID_TREENODE_ID)
					return;

				auto nodeBoneIdx = boneMap.find(node.data)->second;
				auto parentBoneIdx = boneMap.find(boneTree.GetNode(node.parent).data)->second;
				const auto& nodeMatrix = trx * boneMatrices[nodeBoneIdx];
				const auto& parentMatrix = trx * boneMatrices[parentBoneIdx];

				Vec3 a(nodeMatrix.basis[3].x, nodeMatrix.basis[3].y, nodeMatrix.basis[3].z);
				Vec3 b(parentMatrix.basis[3].x, parentMatrix.basis[3].y, parentMatrix.basis[3].z);
				Graphics::DebugLine(a, b, 0xFF00FF00);
			});
	}

	static void Inspect(Animator& cmp)
	{
		if (ImGui::CollapsingHeader("Animator", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);

			ImGui::Checkbox("Enabled", &cmp.m_enabled);

			auto curr = cmp.GetCurrent() == -1 ? -1 : (int)cmp.GetCurrent();
			if (ImGui::SliderInt("Current", &curr, -1, (int)cmp.GetAnimationCount() - 1))
			{
				cmp.SetCurrent((SizeType)curr);
			}
			
			if (ImGui::BeginTable("##SkeletonTable", 2, ImGuiTableFlags_SizingStretchProp))
			{
				ImGui::TableNextColumn();

				ImGui::Text("Skeleton");

				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("skeleton"))
					{
						auto path = (const char*)payload->Data;
						cmp.SetSkeleton(Resource<Skeleton>(path));
					}

					ImGui::EndDragDropTarget();
				}

				ImGui::TableNextColumn();
				const auto& skeleton = cmp.GetSkeleton();
				if (const char* path = AssetField("##AssetSkeleton", skeleton ? skeleton.GetPath() : String(), "skeleton", 0))
				{
					cmp.SetSkeleton(Resource<Skeleton>(path));
				}

				ImGui::EndTable();
			}

			if (ImGui::CollapsingHeader("Animations", ImGuiTreeNodeFlags_DefaultOpen))
			{
				if (ImGui::BeginTable("##AnimationTable", 2, ImGuiTableFlags_SizingStretchProp))
				{
					SizeType removedAnim = -1;
					SizeType index = 0;
					for (const auto& anim : cmp.GetAnimations())
					{
						ImGui::TableNextColumn();

						ImGui::Text("Animation");

						if (ImGui::BeginDragDropTarget())
						{
							if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("animation"))
							{
								auto path = (const char*)payload->Data;
								cmp.SetAnimation(index, Resource<Animation>(path));
							}

							ImGui::EndDragDropTarget();
						}

						ImGui::TableNextColumn();
						if (const char* path = AssetField((String("##AssetAnimation") + std::to_string(index)).c_str(), anim ? anim.GetPath() : String(), "animation", 1))
						{
							cmp.SetAnimation(index, Resource<Animation>(path));
						}

						ImGui::SameLine();

						if (ImGui::Button(ICON_FA_MINUS"##RemoveMaterial"))
						{
							removedAnim = index;
						}

						index++;
					}

					if (removedAnim != -1)
					{
						cmp.RemoveAnimation(removedAnim);
					}

					ImGui::EndTable();
				}

				if (ImGui::Button(ICON_FA_PLUS"##NewAnimationLast"))
				{
					cmp.AddAnimation(Resource<Animation>());
				}

				ImGui::SameLine();

				if (ImGui::Button(ICON_FA_MINUS"##RemoveAnimationLast"))
				{
					cmp.RemoveAnimation(cmp.GetAnimationCount() - 1);
				}
			}

			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<AudioListener>
{
public:
	static void Inspect(AudioListener& cmp)
	{
		if (ImGui::CollapsingHeader("Audio Listener", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);
			// TODO
			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<AudioSource>
{
public:
	static void Inspect(AudioSource& cmp)
	{
		if (ImGui::CollapsingHeader("Audio Source", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);
			if (const char* path = AssetField("##AudioClip", cmp.m_clip, "ogg", 0, "No clip", true))
				cmp.m_clip = path;
			ImGui::SliderFloat("Volume", &cmp.m_volume, 0.0f, 1.0f);
			ImGui::DragFloat("Pitch", &cmp.m_pitch, 0.01f, 0.05f, 4.0f);
			ImGui::Checkbox("Loop", &cmp.m_loop);
			ImGui::SameLine();
			ImGui::Checkbox("Play on start", &cmp.m_playOnStart);
			ImGui::Checkbox("Spatial", &cmp.m_spatial);
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
				ImGui::SetTooltip("Fades with distance from the listener and is panned.\nOff: heard the same everywhere (ambience).");
			ImGui::BeginDisabled(!cmp.m_spatial);
			ImGui::DragFloatRange2("Distance", &cmp.m_minDistance, &cmp.m_maxDistance, 0.1f, 0.0f, 500.0f, "Min %.1f m", "Max %.1f m");
			ImGui::EndDisabled();
			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<Camera>
{
public:
	static void Inspect(Camera& cmp)
	{
		if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);

			cmp.m_dirty |= ImGui::DragFloat("Fov", &cmp.m_fov);
			//cmp.m_dirty |= ImGui::DragFloat("Aspect", &cmp.m_aspect);
			cmp.m_dirty |= ImGui::DragFloat("Near", &cmp.m_zNear);
			cmp.m_dirty |= ImGui::DragFloat("Far", &cmp.m_zFar);

			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<CharacterController>
{
public:
	static void Inspect(CharacterController& cmp)
	{
		if (ImGui::CollapsingHeader("Character Controller", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);
			
			cmp.m_isDirty |= ImGui::DragFloat3("Offset", &cmp.m_offset[0]);
			cmp.m_isDirty |= ImGui::DragFloat("Width", &cmp.m_width);
			cmp.m_isDirty |= ImGui::DragFloat("Height", &cmp.m_height);

			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<Collider>
{
public:
	static void Inspect(Collider& cmp)
	{
		if (ImGui::CollapsingHeader("Collider", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);
			
			int shapeIdx = cmp.m_shape.GetIndex();
			if (ImGui::Combo("Shape", &shapeIdx, ColliderShape::GetNames().data(), (int)ColliderShape::GetNames().size()))
			{
				cmp.m_shape = ColliderShape::GetValues()[shapeIdx];
				cmp.m_isDirty = true;
			}

			// Box and mesh colliders can follow the entity's meshes instead of being edited by hand.
			const bool canFit = cmp.m_shape == ColliderShape::BOX || cmp.m_shape == ColliderShape::MESH;
			if (canFit)
			{
				cmp.m_isDirty |= ImGui::Checkbox("Fit to mesh", &cmp.m_fitToMesh);
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
					ImGui::SetTooltip("Size the collider from this object's meshes, as they're drawn and at its scale.\nA box takes their bounds; a mesh collider their triangles.");
			}
			const bool fitted = canFit && cmp.m_fitToMesh;

			ImGui::BeginDisabled(fitted);
			cmp.m_isDirty |= ImGui::DragFloat3("Center", &cmp.m_center[0]);
			ImGui::EndDisabled();

			switch (cmp.m_shape)
			{
			case ColliderShape::BOX:
			{
				ImGui::BeginDisabled(fitted);
				cmp.m_isDirty |= ImGui::DragFloat3("Size", &cmp.m_size[0]);
				ImGui::EndDisabled();
				break;
			}

			case ColliderShape::SPHERE:
			{
				cmp.m_isDirty |= ImGui::DragFloat("Radius", &cmp.m_radius);
				break;
			}

			case ColliderShape::CAPSULE:
			{
				cmp.m_isDirty |= ImGui::DragFloat("Radius", &cmp.m_radius);
				cmp.m_isDirty |= ImGui::DragFloat("Height", &cmp.m_height);

				int axisIdx = cmp.m_axis.GetIndex();
				if (ImGui::Combo("Axis", &axisIdx, ColliderAxis::GetNames().data(), (int)ColliderAxis::GetNames().size()))
				{
					cmp.m_axis = ColliderShape::GetValues()[axisIdx];
					cmp.m_isDirty = true;
				}
				break;
			}

			case ColliderShape::MESH:
			{
				cmp.m_isDirty |= ImGui::Checkbox("Concave", &cmp.m_isConcave);
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
					ImGui::SetTooltip("The exact triangles (static objects only), instead of their convex hull.");
				if (fitted)
					break;
				cmp.m_isDirty |= ImGui::DragFloat3("Scale", &cmp.m_scale[0]);
				if (ImGui::BeginTable("##MeshTable", 2, ImGuiTableFlags_SizingStretchProp))
				{
					ImGui::TableNextColumn();

					ImGui::Text("Mesh");

					if (ImGui::BeginDragDropTarget())
					{
						if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("mesh"))
						{
							auto path = (const char*)payload->Data;
							cmp.m_mesh = Resource<Mesh>(path);
							cmp.m_isDirty = true;
						}

						ImGui::EndDragDropTarget();
					}

					ImGui::TableNextColumn();
					if (const char* path = AssetField("##AssetColliderMesh", cmp.m_mesh ? cmp.m_mesh.GetPath() : String(), "mesh", 1))
					{
						cmp.m_mesh = Resource<Mesh>(path);
						cmp.m_isDirty = true;
					}

					ImGui::SameLine();

					if (ImGui::Button(ICON_FA_MINUS"##RemoveMesh"))
					{
					}

					ImGui::EndTable();
				}

				break;
			}
			}

			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<Light>
{
public:
	static void Inspect(Light& cmp)
	{
		if (ImGui::CollapsingHeader("Light", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);
			
			ImGui::DragFloat("Intensity", &cmp.m_intensity);

			ImGui::DragFloat("Constant", &cmp.m_constant);
			ImGui::DragFloat("Linear", &cmp.m_linear);
			ImGui::DragFloat("Quadratic", &cmp.m_quadratic);

			ImGui::ColorEdit3("Color", cmp.m_color.data);

			i32 ignore = static_cast<i32>(cmp.m_shadowIgnoreLayers);
			if (ImGui::InputInt("Shadow Ignore Layers", &ignore, 1, 1, ImGuiInputTextFlags_CharsHexadecimal))
				cmp.m_shadowIgnoreLayers = static_cast<u32>(ignore);
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Renderers on any of these layers (a bit mask) cast no shadow from this light");

			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<MeshFilter>
{
public:
	static void Inspect(MeshFilter& cmp)
	{
		if (ImGui::CollapsingHeader("Mesh Filter", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);

			if (ImGui::BeginTable("##MeshTable", 2, ImGuiTableFlags_SizingStretchProp))
			{
				SizeType removedMesh = -1;
				SizeType index = 0;
				for (const auto& mesh : cmp.GetMeshes())
				{
					ImGui::TableNextColumn();

					ImGui::Text("Mesh");

					if (ImGui::BeginDragDropTarget())
					{
						if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("mesh"))
						{
							auto path = (const char*)payload->Data;
							cmp.SetMesh(index, Resource<Mesh>(path));
						}

						ImGui::EndDragDropTarget();
					}

					ImGui::TableNextColumn();
					if (const char* path = AssetField((String("##AssetMesh") + std::to_string(index)).c_str(), mesh ? mesh.GetPath() : String(), "mesh", 1))
					{
						cmp.SetMesh(index, Resource<Mesh>(path));
					}
					
					ImGui::SameLine();
					
					if (ImGui::Button(ICON_FA_MINUS"##RemoveMesh"))
					{
						removedMesh = index;
					}

					index++;
				}

				if (removedMesh != -1)
				{
					cmp.RemoveMesh(removedMesh);
				}
				
				ImGui::EndTable();
			}

			if (ImGui::Button(ICON_FA_PLUS"##AddMeshLast"))
			{
				cmp.AddMesh(Resource<Mesh>());
			}

			ImGui::SameLine();
			
			if (ImGui::Button(ICON_FA_MINUS"##RemoveMeshLast"))
			{
				cmp.RemoveMesh(cmp.GetMeshCount() - 1);
			}

			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<MeshRenderer>
{
public:
	static void Inspect(MeshRenderer& cmp)
	{
		if (ImGui::CollapsingHeader("Mesh Renderer", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);

			if (ImGui::CollapsingHeader("Materials", ImGuiTreeNodeFlags_DefaultOpen))
			{
				if (ImGui::BeginTable("##MaterialTable", 2, ImGuiTableFlags_SizingStretchProp))
				{
					SizeType removedMaterial = -1;
					SizeType index = 0;
					for (const auto& material : cmp.GetMaterials())
					{
						ImGui::TableNextColumn();

						ImGui::Text("Material");

						if (ImGui::BeginDragDropTarget())
						{
							if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("material"))
							{
								auto path = (const char*)payload->Data;
								cmp.SetMaterial(index, Resource<Material>(path));
							}

							ImGui::EndDragDropTarget();
						}

						ImGui::TableNextColumn();
						const String slotId = std::to_string(index);
						if (const char* path = AssetField((String("##AssetMaterial") + slotId).c_str(), material.HasReference() ? material.GetPath() : String(), "material", 2))
						{
							cmp.SetMaterial(index, Resource<Material>(path));
						}

						ImGui::SameLine();
						Resource<Material> replacement;
						if (MaterialSlotMenu(slotId.c_str(), material, replacement))
						{
							cmp.SetMaterial(index, replacement);
							SceneUndo::MarkChanged("Inline material");
						}

						ImGui::SameLine();

						if (ImGui::Button((String(ICON_FA_MINUS) + "##RemoveMaterial" + slotId).c_str()))
						{
							removedMaterial = index;
						}

						InlineMaterialEditor(slotId.c_str(), cmp.GetMaterials()[index]);

						index++;
					}

					if (removedMaterial != -1)
					{
						cmp.RemoveMaterial(removedMaterial);
					}

					ImGui::EndTable();
				}

				if (ImGui::Button(ICON_FA_PLUS"##NewMaterialLast"))
				{
					cmp.AddMaterial(Resource<Material>());
				}

				ImGui::SameLine();

				if (ImGui::Button(ICON_FA_MINUS"##RemoveMaterialLast"))
				{
					cmp.RemoveMaterial(cmp.GetMaterialCount() - 1);
				}
			}

			if (ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen))
			{
				int index = cmp.m_shadowCastingMode.GetIndex();
				if (ImGui::Combo("Cast Shadows", &index, ShadowCastingMode::GetNames().data(), (int)ShadowCastingMode::GetNames().size()))
				{
					cmp.m_shadowCastingMode = ShadowCastingMode::GetValues()[index];
				}

				ImGui::Checkbox("Receive Shadows", &cmp.m_receiveShadows);
				ImGui::Checkbox("Contribute GI", &cmp.m_contributeGI);
				ImGui::Checkbox("Receive GI", &cmp.m_receiveGI);
			}

			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<RigidBody>
{
public:
	static void Inspect(RigidBody& cmp)
	{
		if (ImGui::CollapsingHeader("RigidBody", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);
			// TODO
			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<Spline>
{
public:
	static void Inspect(Spline& cmp)
	{
		if (ImGui::CollapsingHeader("Spline", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);
			// TODO
			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

static bool DrawVec3Control(const String& name, Vec3& value, bool& hasChanged, float resetVal = 0.0f, float columnWidth = 100.f)
{
	bool isChanging = false;

	ImGui::PushID(name.c_str());

	ImGui::Columns(2);
	ImGui::SetColumnWidth(0, columnWidth);

	ImGui::Text(name.c_str());
	ImGui::NextColumn();

	ImGui::PushMultiItemsWidths(3, ImGui::CalcItemWidth());
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
	float lineHeight = ImGui::GetFontSize() + GImGui->Style.FramePadding.y * 2.0f;
	ImVec2 buttonSize(lineHeight + 3.0f, lineHeight);

	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.78f, 0.22f, 0.22f, 1.0f)); // muted axis colour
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

	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.36f, 0.62f, 0.24f, 1.0f)); // muted axis colour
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


	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.42f, 0.80f, 1.0f)); // muted axis colour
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

template <>
class Inspector<Transform>
{
public:
	static void Inspect(Transform& cmp)
	{
		if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);

			bool isChanging = false;
			bool hasChanged = false;

			Vec3 pos = cmp.GetPosition();
			Vec3 rot = cmp.GetRotation().EulerAngles();
			Vec3 scl = cmp.GetScale();

			isChanging |= DrawVec3Control("Position", pos, hasChanged);
			isChanging |= DrawVec3Control("Rotation", rot, hasChanged);
			isChanging |= DrawVec3Control("Scale", scl, hasChanged, 1.0f);

			if (!s_transformChanged && isChanging)
			{
				s_transformChanged = true;
				s_prevTransform = cmp;
			}

			//Check if transform has moved if so add to command history
			if (s_transformChanged && !isChanging)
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
};

template <>
class Inspector<Material>
{
public:
	static bool Inspect(Material& data)
	{
		bool changed = false;

		if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(10);

			if (ImGui::BeginTable("##ShaderTable", 2, ImGuiTableFlags_SizingStretchProp))
			{
				ImGui::TableNextColumn();

				ImGui::Text("Shader");
				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("shader"))
					{
						auto path = (const char*)payload->Data;
						data.SetShader(Resource<Shader>(path));
						changed = true;
					}

					ImGui::EndDragDropTarget();
				}

				ImGui::TableNextColumn();
				const auto& shader = data.GetShader();
				if (const char* path = AssetField("##AssetShader", shader ? shader.GetPath() : String(), "shader", 0))
				{
					data.SetShader(Resource<Shader>(path));
					changed = true;
				}

				ImGui::EndTable();
			}

			// One row per property the shader declares with "#pragma property".
			if (data.GetShader() && ImGui::BeginTable("##PropertiesTable", 2, ImGuiTableFlags_SizingStretchProp))
			{
				ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 90.0f);
				ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);

				for (const auto& prop : data.GetShader().GetData().GetProperties())
				{
					ImGui::PushID(prop.name.c_str());
					ImGui::TableNextColumn();
					ImGui::AlignTextToFramePadding();
					const bool overridden = prop.type == ShaderPropertyType::TEXTURE
						? data.GetTextures().find(prop.name) != data.GetTextures().end()
						: data.HasValue(prop.name);
					if (overridden)
						ImGui::Text("%s", prop.name.c_str());
					else
						ImGui::TextDisabled("%s", prop.name.c_str());

					ImGui::TableNextColumn();
					ImGui::SetNextItemWidth(-30.0f);
					Vec4 value = data.GetValue(prop.name);
					bool edited = false;
					switch (prop.type)
					{
					case ShaderPropertyType::FLOAT:
						if (prop.min < prop.max)
							edited = ImGui::SliderFloat("##v", &value.x, prop.min, prop.max);
						else
							edited = ImGui::DragFloat("##v", &value.x, 0.01f);
						break;
					case ShaderPropertyType::COLOR:
						edited = ImGui::ColorEdit4("##v", value.data, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
						break;
					case ShaderPropertyType::VECTOR:
						edited = ImGui::DragFloat4("##v", value.data, 0.01f);
						break;
					case ShaderPropertyType::TEXTURE:
					{
						auto it = data.GetTextures().find(prop.name);
						const bool hasTexture = it != data.GetTextures().end() && it->second.IsValid();
						const String texturePath = hasTexture ? it->second.GetPath() : String();
						if (const char* path = AssetField("##v", texturePath, "texture", overridden ? 1 : 0, prop.value.x > 0.5f ? "White" : "Black"))
						{
							data.GetTexture(prop.name) = Resource<Texture>(path);
							data.BindTextures();
							changed = true;
						}
						break;
					}
					}

					if (edited)
					{
						data.SetValue(prop.name, value);
						changed = true;
					}

					if (overridden)
					{
						ImGui::SameLine();
						if (ImGui::SmallButton(ICON_FA_UNDO))
						{
							if (prop.type == ShaderPropertyType::TEXTURE)
							{
								data.RemoveTexture(prop.name);
								data.BindTextures();
							}
							else
								data.ClearValue(prop.name);
							changed = true;
						}
						if (ImGui::IsItemHovered())
							ImGui::SetTooltip("Reset to the shader's default");
					}
					ImGui::PopID();
				}

				ImGui::EndTable();
			}

			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();

		return changed;
	}
};

static bool InspectMaterialData(Material& data)
{
	return Inspector<Material>::Inspect(data);
}

#define INSPECT_COMPONENT(entity, Component) if (entity.HasComponent<Component>()) Inspector<Component>::Inspect(entity.GetComponent<Component>());

void InspectorView::Initialize()
{
}

void InspectorView::Shutdown()
{
	g_selectedMaterial = Resource<Material>();
	g_selectedMaterialPath = "";
}

void InspectorView::Present(bool& show)
{
	ImGui::Begin(ICON_FA_EDIT "  Inspector###Inspector", &show, ImGuiWindowFlags_NoCollapse);

	ObjectRef selected = Selection::GetSelected();

	// Re-read a .gameobject asset each time it is selected, in case it was saved from the scene meanwhile.
	{
		bool assetSelected = false;
		if (selected.Is<TreeNodeId>() && AssetManager::GetAssetTree().IsValid(*selected.As<TreeNodeId>()))
			assetSelected = AssetManager::GetAssetTree().GetNode(*selected.As<TreeNodeId>()).data.extension == "gameobject";
		if (!assetSelected)
			g_selectedAssetPath.clear();
	}

	if (selected.Is<Entity>())
	{
		Entity entity = *selected.As<Entity>();
		if (entity.IsValid())
		{
			GameObjectBase& gameObj = GameObject::Find(Scene::GetCurrent(), entity.GetId());

			Inspector<GameObjectBase>::Inspect(gameObj);
			if (entity.IsValid())
			{
				INSPECT_COMPONENT(entity, Transform);
				INSPECT_COMPONENT(entity, Camera);
				INSPECT_COMPONENT(entity, Light);
				INSPECT_COMPONENT(entity, AudioSource);
				INSPECT_COMPONENT(entity, AudioListener);
				INSPECT_COMPONENT(entity, MeshFilter);
				INSPECT_COMPONENT(entity, MeshRenderer);
				INSPECT_COMPONENT(entity, Animator);
				INSPECT_COMPONENT(entity, CharacterController);
				INSPECT_COMPONENT(entity, Collider);
				INSPECT_COMPONENT(entity, RigidBody);
				INSPECT_COMPONENT(entity, Spline);

				if (entity.HasComponent<Transform>() && entity.HasComponent<Animator>())
				{
					const auto& trx = entity.GetComponent<Transform>();
					const auto& anim = entity.GetComponent<Animator>();
					Inspector<Animator>::DebugDraw(trx.GetMatrix(), anim);
				}
			}
		}
		else
		{
			Selection::ClearSelection();
		}
	}
	else if (selected.Is<TreeNodeId>())
	{
		TreeNodeId nodeId = *selected.As<TreeNodeId>();
		if (AssetManager::GetAssetTree().IsValid(nodeId))
		{
			const auto& node = AssetManager::GetAssetTree().GetNode(nodeId);
			const bool ownEditor = node.data.extension == "gameobject" || node.data.extension == "material";
			AssetInspector::Inspect(node.data, ownEditor);
			if (node.data.extension == "gameobject")
			{
				InspectGameObjectAsset(node.data.path);
			}
			else if (node.data.extension == "material")
			{
				g_selectedMaterial = Resource<Material>(node.data.path);
				g_selectedMaterialPath = node.data.path;
				if (g_selectedMaterial && Inspector<Material>::Inspect(g_selectedMaterial.GetData()))
				{
					g_selectedMaterial.Save(g_selectedMaterialPath);
				}
			}
			else
			{
				if (g_selectedMaterial.IsValid())
				{
					g_selectedMaterial.Save(g_selectedMaterialPath);
					g_selectedMaterial = Resource<Material>();
					g_selectedMaterialPath = "";
				}
			}
		}
		else
		{
			Selection::ClearSelection();
		}
	}
	else
	{
		ImGui::TextDisabled("Select an object to inspect it.");
	}

	ImGui::End();
}