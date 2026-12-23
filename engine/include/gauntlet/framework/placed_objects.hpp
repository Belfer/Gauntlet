#pragma once

#include <gauntlet/engine/core/byte_types.hpp>
#include <gauntlet/engine/containers/string.hpp>

#include <functional>

// Objects placed from a .gameobject asset are instances of it: a scene keeps the asset reference
// and what the instance changed (its overrides), not a copy of the asset's components. Loading
// starts each instance from the asset as it is now, so changing the asset changes every placed
// instance in every scene, except where an instance overrides it.
//
// In a scene file an instance has, instead of "components":
//   "overrides": {
//       "components": { "Transform": { "position": { ... } }, "Light": { "intensity": 2.0 } }
//   }
// Components are named by type. An override names only the fields that differ from the asset;
// vectors, colours and lists count as one field. An instance has its asset's components, plus a
// default one for each component its script class declares (#!components) that the asset lacks:
// it can't add or remove any (older scenes' "added" and "removed" are read as far as they fit).
// Objects not placed from an asset keep their components as before.
//
// Both work on the JSON text cereal reads and writes, so they cover every component type
// (Wren ones too) and renumber cereal's polymorphic type and pointer ids to match.
class GameObjectBase;

class PlacedObjects
{
public:
	struct Stats
	{
		SizeType instances = 0;	// objects written as asset + overrides
		SizeType missing = 0;	// objects whose asset couldn't be read
	};

	// After writing a scene: each instance keeps only its overrides.
	static String Compact(const String& sceneText, Stats* stats = nullptr);
	// Before reading one: each instance gets its asset's components with its overrides applied.
	static String Expand(const String& sceneText, Stats* stats = nullptr);

	// The asset's components as Compact and Expand last read them are re-read when the file
	// changes on disk; this forgets them now (one path, or all with "").
	static void InvalidateAsset(const String& path);

	// Saves an asset with [write] and brings the open scene's instances of it up to date: the
	// scene's overrides are taken against the asset as it was, then applied to it as it is.
	// Returns how many instances the open scene has.
	static SizeType SaveAsset(const String& path, const std::function<void()>& write);

	// One placed object's overrides as its scene would save them ("{}" when it overrides
	// nothing), or "" when it isn't an instance of an asset that can be read.
	static String ObjectOverrides(const GameObjectBase& obj);
	// Puts the asset's values back: one field of a component (component "Light", field
	// "intensity"), a whole component (field ""), or every component (component ""). Returns
	// whether anything changed.
	static bool Revert(GameObjectBase& obj, const String& component, const String& field = String());
};
