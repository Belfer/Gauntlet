#pragma once

#include "Engine/Containers/String.hpp"

class AssetImporter
{
public:
	static bool ImportTexture(const String& filename);
	static bool ImportModel(const String& filename);
};