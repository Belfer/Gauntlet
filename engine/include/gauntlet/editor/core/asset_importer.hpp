#pragma once

#include <gauntlet/engine/containers/string.hpp>

class AssetImporter
{
public:
	static bool ImportTexture(const String& filename);
	static bool ImportModel(const String& filename);

	// The stable key of an output written from [sourcePath] to [outputPath]: its type and the
	// part of its name after the source's name. Its id is derived from the source's id and this.
	static String OutputKey(const String& typeName, const String& sourcePath, const String& outputPath);
};
