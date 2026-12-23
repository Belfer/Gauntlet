#include "gauntlet/editor/views/gameobject_view.hpp"

#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/framework/gameobject.hpp>

#include <imgui.h>
#include <IconsFontAwesome5.h>

static const char* PropertyTypeName(GameObjectPropertyType type)
{
	switch (type)
	{
	case GameObjectPropertyType::FLOAT: return "float";
	case GameObjectPropertyType::INT: return "int";
	case GameObjectPropertyType::BOOL: return "bool";
	case GameObjectPropertyType::STRING: return "string";
	case GameObjectPropertyType::COLOR: return "color";
	case GameObjectPropertyType::VEC3: return "vec3";
	case GameObjectPropertyType::ASSET: return "asset";
	default: return "?";
	}
}

static void GameObjectClass(const String& qualified)
{
	const SizeType dot = qualified.find('.');
	const String className = dot == String::npos ? qualified : qualified.substr(dot + 1);
	const bool registered = GameObject::IsRegistered(className);
	const auto* meta = registered ? &GameObject::GetClassMetaData(className) : nullptr;

	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanFullWidth;
	if (!meta || (meta->properties.empty() && meta->components.empty() && meta->optional.empty()))
		flags |= ImGuiTreeNodeFlags_Leaf;

	const bool open = ImGui::TreeNodeEx(qualified.c_str(), flags, "%s", className.c_str());
	ImGui::SameLine();
	ImGui::TextDisabled("%s", qualified.substr(0, dot).c_str());
	if (!open)
		return;

	if (meta)
	{
		auto list = [](const List<String>& names)
		{
			String text;
			for (const auto& n : names)
				text += (text.empty() ? "" : ", ") + n;
			return text;
		};
		if (!meta->components.empty())
		{
			ImGui::TextDisabled("Components");
			ImGui::SameLine();
			ImGui::TextWrapped("%s", list(meta->components).c_str());
		}
		if (!meta->optional.empty())
		{
			ImGui::TextDisabled("Optional");
			ImGui::SameLine();
			ImGui::TextWrapped("%s", list(meta->optional).c_str());
		}
		for (const auto& decl : meta->properties)
		{
			ImGui::BulletText("%s", decl.defaultValue.name.c_str());
			ImGui::SameLine();
			ImGui::TextDisabled("%s", PropertyTypeName(decl.type));
			if (!decl.tip.empty() && ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", decl.tip.c_str());
		}
	}
	ImGui::TreePop();
}

void GameObjectView::Present(bool& show)
{
	if (!ImGui::Begin(ICON_FA_SITEMAP "  Types###Types", &show, ImGuiWindowFlags_NoCollapse))
	{
		ImGui::End();
		return;
	}

	ImGui::TextDisabled("What the engine has registered from the scripts.");

	Script::ForEachNativeBase([](const String& base, const List<String>& subclasses)
		{
			ImGui::SetNextItemOpen(true, ImGuiCond_Once);
			if (!ImGui::CollapsingHeader((base + "  (" + std::to_string(subclasses.size()) + ")###base" + base).c_str()))
				return;

			ImGui::PushID(base.c_str());
			for (const auto& qualified : subclasses)
			{
				if (base == "GameObject")
					GameObjectClass(qualified);
				else
					ImGui::TreeNodeEx(qualified.c_str(), ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanFullWidth);
			}
			ImGui::PopID();
		});

	const auto components = Script::GetComponentClassNames();
	if (ImGui::CollapsingHeader(("Components  (" + std::to_string(components.size()) + ")###components").c_str()))
	{
		for (const auto& name : components)
			ImGui::BulletText("%s", name.c_str());
	}

	ImGui::End();
}
