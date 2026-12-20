#pragma once

#include "gauntlet/editor/core/assets.hpp"

// The Inspector for a file selected in the asset browser: name, size and date for any file, and
// what can be read from it per type (a texture's preview, a mesh's counts, a script's classes,
// a shader's properties...). Assets with their own editor (materials, .gameobject) get the
// header only.
class AssetInspector
{
public:
	static void Inspect(const Asset& asset, bool hasOwnEditor);
	static void Clear();
};
