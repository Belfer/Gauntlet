#pragma once

#include <gauntlet/framework/gameobject.hpp>

#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>

namespace cereal { class JSONOutputArchive; }

// A data-only asset (.data): values for the fields a Wren class declares with #!property, as a
// GameObject's are declared, but with no entity, components, start or update. For weapon stats,
// loot tables, dialogue, wave lists: data that several objects or scripts share.
//
//   class SwordData is DataAsset {
//       #!property(type = "float", default = 10)
//       damage { property("damage") }
//   }
//
//   var sword = DataAsset.load("[assets]/Data/sword.data")   // a SwordData
//   System.print(sword.damage)
//
// A value the asset doesn't set is the class's declared default, so adding a field to the class
// gives every asset of it that field. Data assets can also be built in to a .scene or
// .gameobject, like materials (RESOURCE_SYSTEM.md, section 5).
class DataAsset
{
public:
	String className;
	List<GameObjectProperty> values;	// set in this asset; the rest are the class defaults

	// The value in effect: this asset's, else the declared default. Null when the class doesn't
	// declare it (or isn't loaded).
	const GameObjectProperty* Get(const String& name) const;
	const GameObjectProperty* FindOwn(const String& name) const;
	void Set(const GameObjectProperty& value);
	void Clear(const String& name);

	// Script classes that extend DataAsset, with the fields they declare. Registered (again) each
	// time scripts load, so a changed declaration takes effect.
	static void RegisterClass(const String& className, const List<GameObjectPropertyDecl>& properties);
	static void ClearClasses();
	static bool IsRegistered(const String& className);
	static const List<String>& GetClasses();
	static const List<GameObjectPropertyDecl>* GetClassProperties(const String& className);
	static const GameObjectPropertyDecl* FindDecl(const String& className, const String& name);
};

void SaveDataAssetInline(cereal::JSONOutputArchive& ar, const void* data);
bool LoadDataAssetInline(const String& dataJson, void* data);
