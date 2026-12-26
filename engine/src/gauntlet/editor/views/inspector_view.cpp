#include "gauntlet/editor/views/inputmap_inspector.hpp"
#include "gauntlet/editor/views/inspector_view.hpp"
#include "gauntlet/editor/views/asset_editor_view.hpp"
#include "gauntlet/editor/views/particle_inspector.hpp"

#include "gauntlet/editor/core/assets.hpp"
#include "gauntlet/editor/core/command.hpp"
#include "gauntlet/editor/core/asset_picker.hpp"
#include "gauntlet/editor/core/selection.hpp"
#include "gauntlet/editor/views/scene_view.hpp"
#include "gauntlet/editor/views/assets_view.hpp"
#include "gauntlet/editor/views/asset_inspector.hpp"
#include "gauntlet/editor/views/resources_view.hpp"

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/inspector.hpp>
#include <gauntlet/engine/core/json.hpp>
#include <gauntlet/engine/modules/script.hpp>

#include <gauntlet/framework/placed_objects.hpp>
#include <gauntlet/framework/gameobject.hpp>
#include <gauntlet/framework/resources/data_asset.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>
#include <gauntlet/framework/components/animator.hpp>
#include <gauntlet/framework/components/audio_listener.hpp>
#include <gauntlet/framework/components/audio_source.hpp>
#include <gauntlet/framework/components/camera.hpp>
#include <gauntlet/framework/components/character_controller.hpp>
#include <gauntlet/framework/components/collider.hpp>
#include <gauntlet/framework/components/light.hpp>
#include <gauntlet/framework/components/mesh_filter.hpp>
#include <gauntlet/framework/components/mesh_renderer.hpp>
#include <gauntlet/framework/components/particle_system.hpp>
#include <gauntlet/framework/systems/particles.hpp>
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

static Resource<DataAsset> g_selectedData;
static Resource<ParticleEffect> g_selectedParticles;

// Overrides of the selected object when it's an instance of a .gameobject (framework/
// placed_objects.hpp): fields it changes from the asset get a bar in the margin, and right-click
// puts the asset's value back. Inactive for everything else (assets, objects not from one).
struct OverrideState
{
	bool active = false;
	EntityId entity = INVALID_ENTITY_ID;
	JsonDocument doc;
	String component;	// the component being drawn, by type name
};
static OverrideState g_overrides;
static List<std::pair<String, String>> g_pendingReverts;	// (component, fields), applied after drawing
static const ImU32 OVERRIDE_COLOR = IM_COL32(66, 150, 250, 255);

static bool IsOverridden(const String& component, std::string_view fields)
{
	if (!g_overrides.active)
		return false;
	const JsonValue cmp = g_overrides.doc.Root()["components"][component];
	if (fields.empty())
		return cmp.Exists();
	while (true)
	{
		const SizeType bar = fields.find('|');
		if (cmp[fields.substr(0, bar)].Exists())
			return true;
		if (bar == std::string_view::npos)
			return false;
		fields.remove_prefix(bar + 1);
	}
}

// Where components can be added and removed: a .gameobject asset, or a scene object that isn't
// placed from one. Those its script class declares (#!components) can't be removed; instances
// keep their asset's components. Picks are applied after drawing.
struct ComponentEditState
{
	bool active = false;
	String className;
	String remove;		// a component to remove, picked this frame
	String add;			// one to add
};
static ComponentEditState g_componentEdit;

// The components the Inspector can draw, in component order.
static const char* const EDITABLE_COMPONENTS[] = { "Transform", "MeshFilter", "MeshRenderer", "Animator", "CharacterController",
	"Collider", "RigidBody", "Light", "Camera", "AudioSource", "AudioListener", "ParticleSystem", "Spline" };

// "Add Component": a menu of those [has] says it lacks, the ones the script can use first.
static void AddComponentButton(const std::function<bool(const String&)>& has)
{
	ImGui::Spacing();
	const float width = ImGui::GetContentRegionAvail().x;
	if (ImGui::Button(ICON_FA_PLUS "  Add Component", ImVec2(width, 0)))
		ImGui::OpenPopup("##addComponent");
	if (!ImGui::BeginPopup("##addComponent"))
		return;
	const List<String>* optional = GameObject::IsRegistered(g_componentEdit.className) ? &GameObject::GetClassMetaData(g_componentEdit.className).optional : nullptr;
	bool any = false;
	if (optional)
	{
		for (const String& name : *optional)
		{
			if (has(name))
				continue;
			if (!any)
				ImGui::TextDisabled("Used by %s if there", g_componentEdit.className.c_str());
			any = true;
			if (ImGui::MenuItem(name.c_str()))
				g_componentEdit.add = name;
		}
		if (any)
			ImGui::Separator();
	}
	for (const char* name : EDITABLE_COMPONENTS)
	{
		if (has(name) || (optional && std::find(optional->begin(), optional->end(), name) != optional->end()))
			continue;
		any = true;
		if (ImGui::MenuItem(name))
			g_componentEdit.add = name;
	}
	if (!any)
		ImGui::TextDisabled("It has every component");
	ImGui::EndPopup();
}

static void DrawOverrideBar(float top, float bottom)
{
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	window->DrawList->PushClipRect(window->Pos, ImVec2(window->Pos.x + window->Size.x, window->Pos.y + window->Size.y), false);
	window->DrawList->AddRectFilled(ImVec2(window->Pos.x + 2.0f, top), ImVec2(window->Pos.x + 5.0f, bottom), OVERRIDE_COLOR);
	window->DrawList->PopClipRect();
}

// After a field's widgets: marks the row if the instance overrides any of [fields] ("a|b"). [top]
// is where the row started, for rows of several lines; by default the last item's own line.
static void MarkOverride(const char* fields, float top = -1.0f)
{
	if (!g_overrides.active || !IsOverridden(g_overrides.component, fields))
		return;
	const bool rows = top >= 0.0f;
	const float y0 = rows ? top : ImGui::GetItemRectMin().y;
	const float y1 = rows ? ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y : ImGui::GetItemRectMax().y;
	DrawOverrideBar(y0, y1);

	ImGuiWindow* window = ImGui::GetCurrentWindow();
	ImGui::PushID(g_overrides.component.c_str());
	ImGui::PushID(fields);
	const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup)
		&& ImGui::IsMouseHoveringRect(ImVec2(window->Pos.x, y0), ImVec2(window->Pos.x + window->Size.x, y1), false);
	if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
		ImGui::OpenPopup("##override");
	if (hovered && ImGui::GetMousePos().x < window->Pos.x + 10.0f)
		ImGui::SetTooltip("Overridden in this scene. Right-click to revert to the asset's value.");
	if (ImGui::BeginPopup("##override"))
	{
		ImGui::TextDisabled("Overridden in this scene");
		if (ImGui::MenuItem(ICON_FA_UNDO "  Revert to asset"))
			g_pendingReverts.emplace_back(g_overrides.component, fields);
		ImGui::EndPopup();
	}
	ImGui::PopID();
	ImGui::PopID();
}

static float RowTop()
{
	return ImGui::GetCursorScreenPos().y;
}

static void HeaderNote(const char* note)
{
	const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
	const ImVec2 size = ImGui::CalcTextSize(note);
	ImGui::GetWindowDrawList()->AddText(ImVec2(max.x - size.x - 8.0f, min.y + (max.y - min.y - size.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_TextDisabled), note);
}

// A component's header. On an instance: marked when it overrides something in it, with
// right-click to revert the whole component. Where components can be edited: "required" when the
// script declares it, else right-click to remove it.
static bool ComponentHeader(const char* label, const char* type)
{
	g_overrides.component = type;
	const bool open = ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen);
	if (g_componentEdit.active)
	{
		const bool required = GameObject::IsRequiredComponent(g_componentEdit.className, type);
		HeaderNote(required ? "required" : "");
		if (required && ImGui::IsItemHovered())
			ImGui::SetTooltip("%s declares it (#!components): every %s has one.", g_componentEdit.className.c_str(), g_componentEdit.className.c_str());
		if (!required && ImGui::BeginPopupContextItem("##componentEdit"))
		{
			if (ImGui::MenuItem(ICON_FA_TRASH "  Remove component"))
				g_componentEdit.remove = type;
			ImGui::EndPopup();
		}
		return open;
	}
	if (!g_overrides.active || !IsOverridden(type, {}))
		return open;
	DrawOverrideBar(ImGui::GetItemRectMin().y, ImGui::GetItemRectMax().y);
	HeaderNote("overridden");
	if (ImGui::BeginPopupContextItem("##componentOverride"))
	{
		if (ImGui::MenuItem(ICON_FA_UNDO "  Revert component to asset"))
			g_pendingReverts.emplace_back(type, String());
		ImGui::EndPopup();
	}
	return open;
}

// The inspector's asset reference: see AssetPicker::Field.
static const char* AssetField(const char* id, const String& path, const char* type, int trailingButtons = 0, const char* empty = "None", bool allowNone = false)
{
	AssetPicker::FieldOptions options;
	options.trailingButtons = trailingButtons;
	options.empty = empty;
	options.allowNone = allowNone;
	return AssetPicker::Field(id, path, type, options);
}

// Resource slots (RESOURCE_SYSTEM.md, section 5) ---------------------------------------------
// Every resource field works as Godot's resource picker does. The box shows the resource (a
// file's name, or a built-in one's name and type); clicking it opens the resource's own values
// in place under it, when the type has an editor here. The arrow next to it has the rest: a new
// built-in resource, Quick Load, Make Unique (a built-in copy with its own id), Save as File
// (under the same id, so references hold), Clear, Copy and Paste, and Show in Assets/Resources.
// Built-in resources live inside the file being edited (a .scene or a .gameobject) and are
// saved with it; only types whose data is JSON (Material, DataAsset) can be built in.

// Where built-in resources made here go, and who hears that one was edited: the open scene for
// scene objects, the .gameobject file while one is inspected.
struct ResourceEditContext
{
	String container;
	std::function<void(const char* what)> edited;
};
static ResourceEditContext g_editContext;

static void MarkEdited(const char* what)
{
	if (g_editContext.edited)
		g_editContext.edited(what);
}

class EditContextScope
{
public:
	explicit EditContextScope(ResourceEditContext context) : m_previous(std::move(g_editContext)) { g_editContext = std::move(context); }
	~EditContextScope() { g_editContext = std::move(m_previous); }
private:
	ResourceEditContext m_previous;
};

// Editors for a resource's own values, by type: they return true when something changed.
static HashMap<TypeId, std::function<bool(void*)>>& DataEditors()
{
	static HashMap<TypeId, std::function<bool(void*)>> s_editors;
	return s_editors;
}

static bool IsBuiltIn(ResourceHandle handle)
{
	return !ResourceCache::GetContainer(handle).empty();
}

// "[assets]/Scenes/crypt.scene#Glow" -> "Glow".
static String BuiltInName(const String& path)
{
	const SizeType hash = path.find('#');
	return hash == String::npos ? String() : path.substr(hash + 1);
}

// "[assets]/Scenes/crypt.scene" + "Glow" + ".material" -> "[assets]/Scenes/crypt_Glow.material", not taken.
static String BuiltInFilePath(const String& container, const String& name, const String& ext)
{
	String clean;
	for (char c : name)
		clean += (std::isalnum((unsigned char)c) || c == '_' || c == '-') ? c : '_';
	const String base = File::RemoveExt(container) + "_" + clean;
	String path = base + ext;
	for (int i = 2; File::Exists(path); i++)
		path = base + "_" + std::to_string(i) + ext;
	return path;
}

// What a slot's New <Type> starts from: a material keeps the shader the slot had.
template <typename T>
static T* NewResourceData(const Resource<T>&)
{
	return new T();
}

template <>
Material* NewResourceData<Material>(const Resource<Material>& previous)
{
	Material* data = new Material();
	if (previous)
		data->SetShader(previous.GetData().GetShader());
	return data;
}

template <typename T>
static Resource<T>& ResourceClipboard()
{
	static Resource<T> s_copied;
	return s_copied;
}

// A resource field. Returns true when [res] was replaced (picked, dropped, new, cleared...);
// edits to the resource's own values are saved to its file, or reported through MarkEdited for
// a built-in one. trailingButtons: square buttons the caller draws after it on the same line.
template <typename T>
static bool ResourceSlot(const char* id, Resource<T>& res, int trailingButtons = 0, const char* empty = "Empty")
{
	const ResourceTypeInfo* info = ResourceCache::FindType(Type<T>::Id());
	const String typeName = info ? info->name : String("Resource");
	const String ext = info && !info->extensions.empty() ? info->extensions[0].substr(1) : String();
	const bool builtIn = res.HasReference() && IsBuiltIn(res.GetHandle());
	const String path = res.HasReference() ? res.GetPath() : String();
	auto editor = DataEditors().find(Type<T>::Id());
	const bool editable = res && editor != DataEditors().end();
	const bool canBuildIn = info && info->inlineable && info->saveInline && !g_editContext.container.empty();

	ImGui::PushID(id);
	ImGuiStorage* storage = ImGui::GetStateStorage();
	const ImGuiID openKey = ImGui::GetID("##open");
	bool open = storage->GetBool(openKey, false);

	bool changed = false;
	bool clicked = false;
	const String label = builtIn ? BuiltInName(path) + "  (built-in " + typeName + ")" : String();
	const String tip = builtIn ? "Built in to " + ResourceCache::GetContainer(res.GetHandle()) + (editable ? "\nClick to edit it here" : "")
		: String(editable ? "Click to edit it here, or drop a ." + ext + " on it" : "Click to pick a ." + ext + ", or drop one on it");
	AssetPicker::FieldOptions options;
	options.trailingButtons = trailingButtons + 1;
	options.empty = empty;
	options.label = builtIn ? label.c_str() : nullptr;
	options.tooltip = tip.c_str();
	options.clicked = res.HasReference() ? &clicked : nullptr;	// an empty slot opens the picker
	if (const char* picked = AssetPicker::Field("##field", builtIn ? String() : path, ext.c_str(), options))
	{
		res = picked[0] ? Resource<T>(picked) : Resource<T>();
		changed = true;
	}
	if (clicked && editable)
		open = !open;
	else if (clicked)
		AssetPicker::OpenField("##field", ext.c_str());

	ImGui::SameLine(0, ImGui::GetStyle().ItemSpacing.x);
	if (ImGui::ArrowButton("##menu", ImGuiDir_Down))
		ImGui::OpenPopup("##slotMenu");
	bool quickLoad = false;
	if (ImGui::BeginPopup("##slotMenu"))
	{
		if (info && info->inlineable && ImGui::MenuItem((String(ICON_FA_PLUS "  New ") + typeName).c_str(), nullptr, false, canBuildIn))
		{
			const String container = g_editContext.container;
			res = Resource<T>::CreateInline(NewResourceData<T>(res), container, ResourceCache::UniqueInlineName(container, typeName));
			open = DataEditors().find(Type<T>::Id()) != DataEditors().end();
			changed = true;
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip(canBuildIn ? "A new %s built in to %s" : "Save the file first", typeName.c_str(), g_editContext.container.c_str());
		if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Quick Load..."))
			quickLoad = true;
		if (editable && ImGui::MenuItem(open ? ICON_FA_EDIT "  Close editor" : ICON_FA_EDIT "  Edit"))
			open = !open;
		ImGui::Separator();
		if (info && info->inlineable && ImGui::MenuItem(ICON_FA_CLONE "  Make Unique", nullptr, false, res && canBuildIn))
		{
			String name = builtIn ? BuiltInName(path) : File::RemoveExt(path.substr(path.find_last_of('/') + 1));
			const String container = g_editContext.container;
			res = res.CopyInline(container, ResourceCache::UniqueInlineName(container, name.empty() ? typeName : name));
			changed = true;
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("A built-in copy for this slot only, with its own id");
		if (ImGui::MenuItem(ICON_FA_SAVE "  Save as File", nullptr, false, builtIn && res))
		{
			const String file = BuiltInFilePath(ResourceCache::GetContainer(res.GetHandle()), BuiltInName(path), "." + ext);
			if (res.Save(file))
			{
				GAUNTLET_LOGI("Saved the built-in {} as {}; references to it now find it there", typeName, file);
				changed = true;
			}
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("Move it into its own .%s next to the file it's built in to, under the same id", ext.c_str());
		if (ImGui::MenuItem(ICON_FA_TIMES "  Clear", nullptr, false, res.HasReference()))
		{
			res = Resource<T>();
			changed = true;
		}
		ImGui::Separator();
		if (ImGui::MenuItem(ICON_FA_COPY "  Copy", nullptr, false, res.HasReference()))
			ResourceClipboard<T>() = res;
		if (ImGui::MenuItem(ICON_FA_PASTE "  Paste", nullptr, false, ResourceClipboard<T>().HasReference()))
		{
			res = ResourceClipboard<T>();
			changed = true;
		}
		ImGui::Separator();
		if (ImGui::MenuItem(ICON_FA_FOLDER "  Show in Assets", nullptr, false, res.HasReference()))
			AssetsView::Reveal(builtIn ? ResourceCache::GetContainer(res.GetHandle()) : path);
		if (ImGui::MenuItem(ICON_FA_CUBES "  Show in Resources", nullptr, false, res.HasReference()))
			ResourcesView::Select(res.GetId());
		ImGui::EndPopup();
	}
	if (quickLoad)
		AssetPicker::OpenField("##field", ext.c_str());

	// The resource's own values, in a tinted panel under the slot.
	if (open && res && editor != DataEditors().end())
	{
		ImDrawList* draw = ImGui::GetWindowDrawList();
		draw->ChannelsSplit(2);
		draw->ChannelsSetCurrent(1);
		const ImVec2 start = ImGui::GetCursorScreenPos();
		ImGui::Indent(8);
		ImGui::Dummy(ImVec2(0, 2));
		ImGui::TextDisabled("%s  %s", builtIn ? "Built-in" : "File", builtIn ? BuiltInName(path).c_str() : path.c_str());
		if (editor->second(&res.GetData()))
		{
			if (IsBuiltIn(res.GetHandle()))
				MarkEdited(("Edit " + typeName).c_str());
			else
				res.Save(res.GetPath());
		}
		ImGui::Dummy(ImVec2(0, 2));
		ImGui::Unindent(8);
		const ImVec2 end(start.x + ImGui::GetContentRegionAvail().x, ImGui::GetCursorScreenPos().y);
		draw->ChannelsSetCurrent(0);
		draw->AddRectFilled(start, end, ImGui::GetColorU32(ImGuiCol_FrameBg, 0.55f), ImGui::GetStyle().FrameRounding);
		draw->AddRectFilled(start, ImVec2(start.x + 2.0f, end.y), ImGui::GetColorU32(ImGuiCol_CheckMark, 0.8f));
		draw->ChannelsMerge();
	}
	storage->SetBool(openKey, open);
	ImGui::PopID();

	if (changed)
		MarkEdited(("Set " + typeName).c_str());
	return changed;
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

static bool InspectPropertyRows(const List<GameObjectPropertyDecl>& decls, const PropertyAccess& access)
{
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

static bool InspectProperties(const String& className, const PropertyAccess& access)
{
	if (!GameObject::IsRegistered(className))
	{
		ImGui::TextDisabled("Script class '%s' isn't loaded.", className.c_str());
		return false;
	}
	return InspectPropertyRows(GameObject::GetClassMetaData(className).properties, access);
}

// A data asset's values: its class, then one row per field the class declares.
static bool InspectDataAsset(DataAsset& data)
{
	bool changed = false;
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("Class");
	ImGui::SameLine(100);
	ImGui::SetNextItemWidth(-1);
	if (ImGui::BeginCombo("##DataClass", data.className.empty() ? "None" : data.className.c_str()))
	{
		for (const String& className : DataAsset::GetClasses())
		{
			if (ImGui::Selectable(className.c_str(), className == data.className))
			{
				data.className = className;
				changed = true;
			}
		}
		if (DataAsset::GetClasses().empty())
			ImGui::TextDisabled("No script declares a class that 'is DataAsset'.");
		ImGui::EndCombo();
	}

	const List<GameObjectPropertyDecl>* decls = DataAsset::GetClassProperties(data.className);
	if (!decls)
	{
		if (!data.className.empty())
			ImGui::TextDisabled("Script class '%s' isn't loaded.", data.className.c_str());
		return changed;
	}
	if (decls->empty())
	{
		ImGui::TextDisabled("%s declares no #!property fields.", data.className.c_str());
		return changed;
	}

	PropertyAccess access{
		[&data](const String& name) { return data.Get(name); },
		[&data](const String& name) { return data.FindOwn(name) != nullptr; },
		[&data](const GameObjectProperty& value) { data.Set(value); },
		[&data](const String& name) { data.Clear(name); },
		"Reset to the class's default" };
	changed |= InspectPropertyRows(*decls, access);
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

				// What this instance changes from its asset, and a way back.
				if (g_overrides.active)
				{
					const JsonValue overrides = g_overrides.doc.Root();
					String changed;
					List<String> revertable;
					overrides["components"].ForEachMember([&](std::string_view key, JsonValue) {
						changed += (changed.empty() ? "" : ", ") + String(key);
						if (key != "Transform")
							revertable.emplace_back(key);
					});
					ImGui::TextDisabled("Overrides");
					ImGui::SameLine(110);
					if (changed.empty())
						ImGui::TextDisabled("None: it's the asset as it is");
					else
					{
						ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(OVERRIDE_COLOR));
						ImGui::TextWrapped("%s", changed.c_str());
						ImGui::PopStyleColor();
					}
					if (ImGui::IsItemHovered())
						ImGui::SetTooltip("An object placed from an asset has the asset's components: add or\nremove them in the asset, which changes every object placed from it.");
					if (!revertable.empty())
					{
						if (ImGui::Button(ICON_FA_UNDO "  Revert to asset"))
							for (const String& key : revertable)
								g_pendingReverts.emplace_back(key, String());
						if (ImGui::IsItemHovered())
							ImGui::SetTooltip("Put back the asset's values in every component this object overrides,\nexcept its Transform (where it is in the scene). Right-click a field\nor a component's header to revert just that.");
					}
				}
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
		if (ComponentHeader("Animator", "Animator"))
		{
			ImGui::Indent(10);

			ImGui::Checkbox("Enabled", &cmp.m_enabled);

			auto curr = cmp.GetCurrent() == -1 ? -1 : (int)cmp.GetCurrent();
			if (ImGui::SliderInt("Current", &curr, -1, (int)cmp.GetAnimationCount() - 1))
			{
				cmp.SetCurrent((SizeType)curr);
			}
			
			const float skeletonTop = RowTop();
			if (ImGui::BeginTable("##SkeletonTable", 2, ImGuiTableFlags_SizingStretchProp))
			{
				ImGui::TableNextColumn();

				ImGui::AlignTextToFramePadding();
				ImGui::Text("Skeleton");

				ImGui::TableNextColumn();
				Resource<Skeleton> skeleton = cmp.GetSkeleton();
				if (ResourceSlot("##Skeleton", skeleton))
					cmp.SetSkeleton(skeleton);

				ImGui::EndTable();
			}
			MarkOverride("skeleton", skeletonTop);

			if (ImGui::CollapsingHeader("Animations", ImGuiTreeNodeFlags_DefaultOpen))
			{
				const float animationsTop = RowTop();
				if (ImGui::BeginTable("##AnimationTable", 2, ImGuiTableFlags_SizingStretchProp))
				{
					SizeType removedAnim = -1;
					SizeType index = 0;
					for (; index < cmp.GetAnimations().size(); ++index)
					{
						ImGui::TableNextColumn();
						ImGui::AlignTextToFramePadding();
						ImGui::Text("Animation");

						ImGui::TableNextColumn();
						const String slotId = std::to_string(index);
						Resource<Animation> anim = cmp.GetAnimations()[index];
						if (ResourceSlot(("##Animation" + slotId).c_str(), anim, 1))
							cmp.SetAnimation(index, anim);

						ImGui::SameLine();
						if (ImGui::Button((String(ICON_FA_MINUS) + "##RemoveAnimation" + slotId).c_str()))
							removedAnim = index;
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
				MarkOverride("animations", animationsTop);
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
		if (ComponentHeader("Audio Listener", "AudioListener"))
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
		if (ComponentHeader("Audio Source", "AudioSource"))
		{
			ImGui::Indent(10);
			if (const char* path = AssetField("##AudioClip", cmp.m_clip, "ogg", 0, "No clip", true))
				cmp.m_clip = path;
			MarkOverride("clip");
			ImGui::SliderFloat("Volume", &cmp.m_volume, 0.0f, 1.0f);
			MarkOverride("volume");
			ImGui::DragFloat("Pitch", &cmp.m_pitch, 0.01f, 0.05f, 4.0f);
			MarkOverride("pitch");
			ImGui::Checkbox("Loop", &cmp.m_loop);
			ImGui::SameLine();
			ImGui::Checkbox("Play on start", &cmp.m_playOnStart);
			MarkOverride("loop|playOnStart");
			ImGui::Checkbox("Spatial", &cmp.m_spatial);
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
				ImGui::SetTooltip("Fades with distance from the listener and is panned.\nOff: heard the same everywhere (ambience).");
			MarkOverride("spatial");
			ImGui::BeginDisabled(!cmp.m_spatial);
			ImGui::DragFloatRange2("Distance", &cmp.m_minDistance, &cmp.m_maxDistance, 0.1f, 0.0f, 500.0f, "Min %.1f m", "Max %.1f m");
			MarkOverride("minDistance|maxDistance");
			ImGui::EndDisabled();
			ImGui::Unindent(10);
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
	}
};

template <>
class Inspector<ParticleSystem>
{
public:
	static void Inspect(ParticleSystem& cmp)
	{
		if (ComponentHeader("Particle System", "ParticleSystem"))
		{
			ImGui::Indent(10);
			Resource<ParticleEffect> effect = cmp.m_effect;
			ImGui::AlignTextToFramePadding();
			ImGui::Text("Effect");
			ImGui::SameLine(110);
			if (ResourceSlot("##Effect", effect, 0, "No effect"))
				cmp.SetEffect(effect);
			MarkOverride("effect");
			ImGui::Checkbox("Play on start", &cmp.m_playOnStart);
			MarkOverride("playOnStart");
			ImGui::SameLine();
			ImGui::Checkbox("Destroy when done", &cmp.m_destroyWhenDone);
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
				ImGui::SetTooltip("Destroys the object once the effect has finished and its last particle is gone");
			MarkOverride("destroyWhenDone");
			ImGui::DragFloat("Speed", &cmp.m_simulationSpeed, 0.01f, 0.0f, 10.0f, "%.2fx");
			MarkOverride("simulationSpeed");

			// The selected system plays in the Scene view (Particles::SimulateInEditor).
			if (const ParticleSimulation* sim = cmp.FindSimulation())
			{
				if (ImGui::SmallButton(ICON_FA_REDO " Restart"))
					cmp.Play();
				ImGui::SameLine();
				if (ImGui::SmallButton(cmp.IsPaused() ? ICON_FA_PLAY " Resume" : ICON_FA_PAUSE " Pause"))
					cmp.SetPaused(!cmp.IsPaused());
				ImGui::SameLine();
				ImGui::TextDisabled("%u particles, %.1f s", sim->GetParticleCount(), sim->GetTime());
			}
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
		if (ComponentHeader("Camera", "Camera"))
		{
			ImGui::Indent(10);

			cmp.m_dirty |= ImGui::DragFloat("Fov", &cmp.m_fov);
			MarkOverride("fov");
			//cmp.m_dirty |= ImGui::DragFloat("Aspect", &cmp.m_aspect);
			cmp.m_dirty |= ImGui::DragFloat("Near", &cmp.m_zNear);
			MarkOverride("zNear");
			cmp.m_dirty |= ImGui::DragFloat("Far", &cmp.m_zFar);
			MarkOverride("zFar");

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
		if (ComponentHeader("Character Controller", "CharacterController"))
		{
			ImGui::Indent(10);
			
			cmp.m_isDirty |= ImGui::DragFloat3("Offset", &cmp.m_offset[0]);
			MarkOverride("offset");
			cmp.m_isDirty |= ImGui::DragFloat("Width", &cmp.m_width);
			MarkOverride("width");
			cmp.m_isDirty |= ImGui::DragFloat("Height", &cmp.m_height);
			MarkOverride("height");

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
		if (ComponentHeader("Collider", "Collider"))
		{
			ImGui::Indent(10);
			
			int shapeIdx = cmp.m_shape.GetIndex();
			if (ImGui::Combo("Shape", &shapeIdx, ColliderShape::GetNames().data(), (int)ColliderShape::GetNames().size()))
			{
				cmp.m_shape = ColliderShape::GetValues()[shapeIdx];
				cmp.m_isDirty = true;
			}
			MarkOverride("shape");

			// Box and mesh colliders can follow the entity's meshes instead of being edited by hand.
			const bool canFit = cmp.m_shape == ColliderShape::BOX || cmp.m_shape == ColliderShape::MESH;
			if (canFit)
			{
				cmp.m_isDirty |= ImGui::Checkbox("Fit to mesh", &cmp.m_fitToMesh);
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
					ImGui::SetTooltip("Size the collider from this object's meshes, as they're drawn and at its scale.\nA box takes their bounds; a mesh collider their triangles.");
				MarkOverride("fitToMesh");
			}
			const bool fitted = canFit && cmp.m_fitToMesh;

			ImGui::BeginDisabled(fitted);
			cmp.m_isDirty |= ImGui::DragFloat3("Center", &cmp.m_center[0]);
			MarkOverride("center");
			ImGui::EndDisabled();

			switch (cmp.m_shape)
			{
			case ColliderShape::BOX:
			{
				ImGui::BeginDisabled(fitted);
				cmp.m_isDirty |= ImGui::DragFloat3("Size", &cmp.m_size[0]);
				MarkOverride("size");
				ImGui::EndDisabled();
				break;
			}

			case ColliderShape::SPHERE:
			{
				cmp.m_isDirty |= ImGui::DragFloat("Radius", &cmp.m_radius);
				MarkOverride("radius");
				break;
			}

			case ColliderShape::CAPSULE:
			{
				cmp.m_isDirty |= ImGui::DragFloat("Radius", &cmp.m_radius);
				MarkOverride("radius");
				cmp.m_isDirty |= ImGui::DragFloat("Height", &cmp.m_height);
				MarkOverride("height");

				int axisIdx = cmp.m_axis.GetIndex();
				if (ImGui::Combo("Axis", &axisIdx, ColliderAxis::GetNames().data(), (int)ColliderAxis::GetNames().size()))
				{
					cmp.m_axis = ColliderShape::GetValues()[axisIdx];
					cmp.m_isDirty = true;
				}
				MarkOverride("axis");
				break;
			}

			case ColliderShape::MESH:
			{
				cmp.m_isDirty |= ImGui::Checkbox("Concave", &cmp.m_isConcave);
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
					ImGui::SetTooltip("The exact triangles (static objects only), instead of their convex hull.");
				MarkOverride("isConcave");
				if (fitted)
					break;
				cmp.m_isDirty |= ImGui::DragFloat3("Scale", &cmp.m_scale[0]);
				MarkOverride("scale");
				const float meshTop = RowTop();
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
					if (ResourceSlot("##ColliderMesh", cmp.m_mesh))
						cmp.m_isDirty = true;

					ImGui::EndTable();
				}
				MarkOverride("mesh", meshTop);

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
		if (ComponentHeader("Light", "Light"))
		{
			ImGui::Indent(10);
			
			ImGui::DragFloat("Intensity", &cmp.m_intensity);
			MarkOverride("intensity");

			ImGui::DragFloat("Constant", &cmp.m_constant);
			MarkOverride("constant");
			ImGui::DragFloat("Linear", &cmp.m_linear);
			MarkOverride("linear");
			ImGui::DragFloat("Quadratic", &cmp.m_quadratic);
			MarkOverride("quadratic");

			ImGui::ColorEdit3("Color", cmp.m_color.data);
			MarkOverride("color");

			i32 ignore = static_cast<i32>(cmp.m_shadowIgnoreLayers);
			if (ImGui::InputInt("Shadow Ignore Layers", &ignore, 1, 1, ImGuiInputTextFlags_CharsHexadecimal))
				cmp.m_shadowIgnoreLayers = static_cast<u32>(ignore);
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Renderers on any of these layers (a bit mask) cast no shadow from this light");
			MarkOverride("shadowIgnoreLayers");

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
		if (ComponentHeader("Mesh Filter", "MeshFilter"))
		{
			ImGui::Indent(10);

			const float meshesTop = RowTop();
			if (ImGui::BeginTable("##MeshTable", 2, ImGuiTableFlags_SizingStretchProp))
			{
				SizeType removedMesh = -1;
				SizeType index = 0;
				for (; index < cmp.GetMeshCount(); ++index)
				{
					ImGui::TableNextColumn();
					ImGui::AlignTextToFramePadding();
					ImGui::Text("Mesh");

					ImGui::TableNextColumn();
					const String slotId = std::to_string(index);
					Resource<Mesh> mesh = cmp.GetMeshes()[index];
					if (ResourceSlot(("##Mesh" + slotId).c_str(), mesh, 1))
						cmp.SetMesh(index, mesh);

					ImGui::SameLine();
					if (ImGui::Button((String(ICON_FA_MINUS) + "##RemoveMesh" + slotId).c_str()))
						removedMesh = index;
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
			MarkOverride("meshes", meshesTop);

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
		if (ComponentHeader("Mesh Renderer", "MeshRenderer"))
		{
			ImGui::Indent(10);

			if (ImGui::CollapsingHeader("Materials", ImGuiTreeNodeFlags_DefaultOpen))
			{
				const float materialsTop = RowTop();
				if (ImGui::BeginTable("##MaterialTable", 2, ImGuiTableFlags_SizingStretchProp))
				{
					SizeType removedMaterial = -1;
					SizeType index = 0;
					for (; index < cmp.GetMaterialCount(); ++index)
					{
						ImGui::TableNextColumn();
						ImGui::AlignTextToFramePadding();
						ImGui::Text("Material");

						ImGui::TableNextColumn();
						const String slotId = std::to_string(index);
						Resource<Material> material = cmp.GetMaterial(index);
						if (ResourceSlot(("##Material" + slotId).c_str(), material, 1))
							cmp.SetMaterial(index, material);

						ImGui::SameLine();
						if (ImGui::Button((String(ICON_FA_MINUS) + "##RemoveMaterial" + slotId).c_str()))
							removedMaterial = index;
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
				MarkOverride("materials", materialsTop);
			}

			if (ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen))
			{
				int index = cmp.m_shadowCastingMode.GetIndex();
				if (ImGui::Combo("Cast Shadows", &index, ShadowCastingMode::GetNames().data(), (int)ShadowCastingMode::GetNames().size()))
				{
					cmp.m_shadowCastingMode = ShadowCastingMode::GetValues()[index];
				}
				MarkOverride("shadowCastingMode");

				ImGui::Checkbox("Receive Shadows", &cmp.m_receiveShadows);
				MarkOverride("receiveShadows");
				ImGui::Checkbox("Contribute GI", &cmp.m_contributeGI);
				MarkOverride("contributeGI");
				ImGui::Checkbox("Receive GI", &cmp.m_receiveGI);
				MarkOverride("receiveGI");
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
		if (ComponentHeader("RigidBody", "RigidBody"))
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
		if (ComponentHeader("Spline", "Spline"))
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
		if (ComponentHeader("Transform", "Transform"))
		{
			ImGui::Indent(10);

			bool isChanging = false;
			bool hasChanged = false;

			Vec3 pos = cmp.GetPosition();
			Vec3 rot = cmp.GetRotation().EulerAngles();
			Vec3 scl = cmp.GetScale();

			isChanging |= DrawVec3Control("Position", pos, hasChanged);
			MarkOverride("position");
			isChanging |= DrawVec3Control("Rotation", rot, hasChanged);
			MarkOverride("rotation");
			isChanging |= DrawVec3Control("Scale", scl, hasChanged, 1.0f);
			MarkOverride("scale");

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

			// Only when edited: going through Euler angles every frame would nudge the rotation
			// (and make it an override of an instance that was only looked at).
			if (isChanging)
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
	// header: false when drawn under a resource slot, which already names it.
	static bool Inspect(Material& data, bool header = true)
	{
		bool changed = false;

		if (!header || ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent(header ? 10.0f : 0.0f);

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
				Resource<Shader> shader = data.GetShader();
				if (ResourceSlot("##Shader", shader))
				{
					data.SetShader(shader);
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

			ImGui::Unindent(header ? 10.0f : 0.0f);
		}
		if (header)
		{
			ImGui::Spacing();
			ImGui::Separator();
			ImGui::Spacing();
		}

		return changed;
	}
};

// A .gameobject asset: the defaults an object placed from it starts with. Script values stay
// linked, so objects already placed get a changed value unless they set their own; components
// are copied when an object is placed, so a change to them applies to objects placed from now on.
static String g_selectedAssetSaved;		// the asset as last saved, to see when it changed
static bool g_selectedAssetEdited = false;	// a built-in resource in it was edited

template <typename T>
static bool InspectStoredComponent(ComponentBase& cmp)
{
	if (cmp.GetTypeId() != Type<T>::Id())
		return false;
	Inspector<T>::Inspect(static_cast<T&>(cmp));
	return true;
}

void InspectorView::InspectGameObject(GameObjectData& data, const String& path, std::function<void(const char*)> edited)
{
	EditContextScope context({ path, std::move(edited) });

	if (ImGui::CollapsingHeader("GameObject", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Indent(10);
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("Name");
		ImGui::SameLine(110);
		ImGui::SetNextItemWidth(-1);
		ImGui::InputText("##AssetName", &data.name);
		ImGui::TextDisabled("Class");
		ImGui::SameLine(110);
		ImGui::Text("%s", data.className.c_str());
		if (!data.asset.empty())
		{
			ImGui::TextDisabled("Based on");
			ImGui::SameLine(110);
			ImGui::Text("%s", data.asset.substr(data.asset.find_last_of('/') + 1).c_str());
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", data.asset.c_str());
		}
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
			data.asset.empty() ? "Reset to the script's default" : "Reset to the value it's based on" };
		InspectProperties(data.className, access);
		ImGui::Unindent(10);
	}
	ImGui::Spacing();

	g_componentEdit = ComponentEditState{ true, data.className };
	for (SizeType i = 0; i < data.components.size(); ++i)
	{
		ComponentBase& cmp = *data.components[i];
		ImGui::PushID((int)i);
		InspectStoredComponent<Transform>(cmp) || InspectStoredComponent<Camera>(cmp) || InspectStoredComponent<Light>(cmp)
			|| InspectStoredComponent<AudioSource>(cmp) || InspectStoredComponent<AudioListener>(cmp) || InspectStoredComponent<ParticleSystem>(cmp)
			|| InspectStoredComponent<MeshFilter>(cmp) || InspectStoredComponent<MeshRenderer>(cmp)
			|| InspectStoredComponent<Animator>(cmp) || InspectStoredComponent<CharacterController>(cmp)
			|| InspectStoredComponent<Collider>(cmp) || InspectStoredComponent<RigidBody>(cmp) || InspectStoredComponent<Spline>(cmp);
		ImGui::PopID();
	}
	auto typeOf = [](const std::shared_ptr<ComponentBase>& c) -> String
	{
		const ComponentClassWrapper* cls = c ? Script::FindComponentClass(c->GetTypeId()) : nullptr;
		return cls ? cls->name : String();
	};
	AddComponentButton([&](const String& name)
		{
			return std::any_of(data.components.begin(), data.components.end(), [&](const auto& c) { return typeOf(c) == name; });
		});

	// Added and removed in the asset itself; objects placed from it follow when it's saved.
	const ComponentEditState edit = g_componentEdit;
	g_componentEdit = ComponentEditState();
	if (!edit.remove.empty() && !GameObject::IsRequiredComponent(data.className, edit.remove))
	{
		data.components.erase(std::remove_if(data.components.begin(), data.components.end(),
			[&](const auto& c) { return typeOf(c) == edit.remove; }), data.components.end());
		MarkEdited(("Remove " + edit.remove).c_str());
	}
	if (!edit.add.empty())
	{
		if (const ComponentClassWrapper* cls = Script::FindComponentClass(edit.add); cls && cls->make)
		{
			data.components.push_back(cls->make());
			GameObject::AddDeclaredComponents(data); // into component order
			MarkEdited(("Add " + edit.add).c_str());
		}
	}
}

static void InspectGameObjectAsset(const String& path)
{
	// Open in the Asset Editor: the tab's copy, saved with Ctrl+S.
	if (AssetEditorView::Inspect(path))
		return;
	if (g_selectedAssetPath != path)
	{
		try
		{
			g_selectedAsset = GameObjectData::Load(path);
			GameObject::AddDeclaredComponents(g_selectedAsset); // shown; written with the next edit
			g_selectedAssetPath = path;
			g_selectedAssetSaved = GameObjectData::ToText(g_selectedAsset);
			g_selectedAssetEdited = false;
		}
		catch (std::exception& e)
		{
			ImGui::TextDisabled("Can't read %s: %s", path.c_str(), e.what());
			return;
		}
	}

	auto& data = g_selectedAsset;
	InspectorView::InspectGameObject(data, path, [](const char*) { g_selectedAssetEdited = true; });

	// Save once an edit settles (not every frame of a drag).
	if (!ImGui::IsAnyItemActive())
	{
		const String text = GameObjectData::ToText(data);
		if (text != g_selectedAssetSaved || g_selectedAssetEdited)
		{
			PlacedObjects::SaveAsset(path, [&] { GameObjectData::Save(path, data); });
			g_selectedAssetSaved = text;
			g_selectedAssetEdited = false;
		}
	}

	ImGui::Spacing();
	ImGui::TextWrapped("Every object placed from this asset gets these values, except the ones it overrides in its scene.");
	ImGui::TextDisabled("Drag it into the Scene view to place one.");
}

#define INSPECT_COMPONENT(entity, Component) if (entity.HasComponent<Component>()) Inspector<Component>::Inspect(entity.GetComponent<Component>());

void InspectorView::Initialize()
{
	DataEditors()[Type<Material>::Id()] = [](void* data) { return Inspector<Material>::Inspect(*static_cast<Material*>(data), false); };
	DataEditors()[Type<DataAsset>::Id()] = [](void* data) { return InspectDataAsset(*static_cast<DataAsset*>(data)); };
	DataEditors()[Type<ParticleEffect>::Id()] = [](void* data) { return ParticleInspector::InspectEffect(*static_cast<ParticleEffect*>(data)); };
}

void InspectorView::Shutdown()
{
	g_selectedMaterial = Resource<Material>();
	g_selectedMaterialPath = "";
	g_selectedData = Resource<DataAsset>();
	g_selectedParticles = Resource<ParticleEffect>();
	g_selectedAsset = GameObjectData();
	g_selectedAssetPath.clear();
	DataEditors().clear();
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
			EditContextScope context({ Scene::GetCurrentPath(), [](const char* what) { SceneUndo::MarkChanged(what); } });

			g_overrides = OverrideState();
			const String overrides = PlacedObjects::ObjectOverrides(gameObj);
			if (!overrides.empty())
			{
				g_overrides.doc = JsonDocument::Parse(overrides);
				g_overrides.active = g_overrides.doc.IsValid();
				g_overrides.entity = entity.GetId();
			}

			Inspector<GameObjectBase>::Inspect(gameObj);
			// Not placed from an asset: the object's own components can be added and removed.
			if (gameObj.GetAsset().empty())
				g_componentEdit = ComponentEditState{ true, gameObj.GetClassName() };
			if (entity.IsValid())
			{
				INSPECT_COMPONENT(entity, Transform);
				INSPECT_COMPONENT(entity, Camera);
				INSPECT_COMPONENT(entity, Light);
				INSPECT_COMPONENT(entity, AudioSource);
				INSPECT_COMPONENT(entity, AudioListener);
				INSPECT_COMPONENT(entity, ParticleSystem);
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

			if (g_componentEdit.active && entity.IsValid())
			{
				AddComponentButton([entity](const String& name)
					{
						const ComponentClassWrapper* cls = Script::FindComponentClass(name);
						if (!cls)
							return true;
						for (ComponentBase* c : entity.GetComponents())
							if (c->GetTypeId() == cls->typeId)
								return true;
						return false;
					});
				const ComponentEditState edit = g_componentEdit;
				const ComponentClassWrapper* removeCls = edit.remove.empty() ? nullptr : Script::FindComponentClass(edit.remove);
				if (removeCls && removeCls->remove && !GameObject::IsRequiredComponent(edit.className, edit.remove))
				{
					removeCls->remove(entity);
					MarkEdited(("Remove " + edit.remove).c_str());
				}
				const ComponentClassWrapper* addCls = edit.add.empty() ? nullptr : Script::FindComponentClass(edit.add);
				if (addCls && addCls->add)
				{
					addCls->add(entity);
					MarkEdited(("Add " + edit.add).c_str());
				}
			}
			g_componentEdit = ComponentEditState();

			// Reverts picked while drawing, applied once nothing is drawing the components.
			if (!g_pendingReverts.empty())
			{
				GameObjectBase* target = GameObject::TryFind(Scene::GetCurrent(), g_overrides.entity);
				bool reverted = false;
				for (const auto& [component, fields] : g_pendingReverts)
				{
					if (!target)
						break;
					if (fields.empty())
						reverted |= PlacedObjects::Revert(*target, component);
					for (SizeType start = 0; !fields.empty() && start <= fields.size();)
					{
						const SizeType bar = std::min(fields.find('|', start), fields.size());
						reverted |= PlacedObjects::Revert(*target, component, fields.substr(start, bar - start));
						start = bar + 1;
					}
				}
				g_pendingReverts.clear();
				if (reverted)
					MarkEdited("Revert to asset");
			}
			g_overrides = OverrideState();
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
			const bool ownEditor = node.data.extension == "gameobject" || node.data.extension == "material" || node.data.extension == "data"
				|| node.data.extension == "inputmap" || node.data.extension == "particles" || AssetEditorView::IsOpen(node.data.path);
			AssetInspector::Inspect(node.data, ownEditor);
			if (node.data.extension == "gameobject")
			{
				InspectGameObjectAsset(node.data.path);
			}
			else if (node.data.extension == "particles" && !AssetEditorView::IsOpen(node.data.path))
			{
				if (!g_selectedParticles.HasReference() || g_selectedParticles.GetPath() != node.data.path)
					g_selectedParticles = Resource<ParticleEffect>(node.data.path);
				if (!g_selectedParticles)
					ImGui::TextDisabled("Can't read %s", node.data.path.c_str());
				else
				{
					ImGui::TextDisabled("Double-click it in Assets to watch it play in the Asset Editor.");
					if (ParticleInspector::InspectEffect(g_selectedParticles.GetData()))
						g_selectedParticles.Save(node.data.path);
				}
			}
			else if (AssetEditorView::CanOpen(node.data.path))
			{
				AssetEditorView::Inspect(node.data.path);
			}
			else if (node.data.extension == "data")
			{
				if (!g_selectedData.HasReference() || g_selectedData.GetPath() != node.data.path)
					g_selectedData = Resource<DataAsset>(node.data.path);
				if (!g_selectedData)
					ImGui::TextDisabled("Can't read %s", node.data.path.c_str());
				else if (ImGui::CollapsingHeader("Data Asset", ImGuiTreeNodeFlags_DefaultOpen))
				{
					ImGui::Indent(10);
					if (InspectDataAsset(g_selectedData.GetData()))
						g_selectedData.Save(node.data.path);
					ImGui::Unindent(10);
				}
			}
			else if (node.data.extension == "inputmap")
			{
				InputMapInspector::Inspect(node.data.path);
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
bool InspectorView::MaterialSlot(const char* id, Resource<Material>& material)
{
	return ResourceSlot(id, material);
}

bool InspectorView::MeshSlot(const char* id, Resource<Mesh>& mesh)
{
	return ResourceSlot(id, mesh);
}
