#pragma once

#include <gauntlet/engine/core/byte_types.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>

// Objects already placed from a .gameobject asset, brought up to date when the asset is saved:
// a three-way update per component field. A field an object still has as the asset had it
// (base) gets the asset's new value; a field the object changed itself keeps its own value.
// Vectors, colours and lists count as one field. Components the asset gained or lost aren't
// added or removed: they apply to objects placed from then on.
class PlacedObjects
{
public:
	struct Result
	{
		SizeType objects = 0; // objects that changed
		SizeType fields = 0;  // fields that changed in them
	};

	// [base] and [updated] are the asset as GameObjectData::ToText writes it. [text] is a scene
	// (or anything with objects in it), rewritten in place when something changed.
	static Result UpdateText(String& text, const String& assetPath, const String& baseText, const String& updatedText);

	// The open scene, reloaded if something changed (one undo step).
	static Result UpdateOpenScene(const String& assetPath, const String& baseText, const String& updatedText);

	// Every other .scene file in the project; the paths written go in [changedScenes].
	static Result UpdateSceneFiles(const String& assetPath, const String& baseText, const String& updatedText, List<String>* changedScenes = nullptr);
};
