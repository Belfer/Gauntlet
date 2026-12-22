#pragma once

#include <gauntlet/engine/core/asset_header.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

// One file an import wrote, as listed in its source's sidecar.
struct AssetImportOutput
{
	String key;		// the importer's stable name for it ("mesh/_Body_2")
	String type;
	AssetId id;
	String path;
};

class AssetImporter
{
public:
	static bool ImportTexture(const String& filename);
	static bool ImportModel(const String& filename);

	// The stable key of an output written from [sourcePath] to [outputPath]: its type and the
	// part of its name after the source's name. Its id is derived from the source's id and this.
	static String OutputKey(const String& typeName, const String& sourcePath, const String& outputPath);

	// Writes "<source>.meta": the source's header, its import settings (kept from the old sidecar),
	// a hash of the source and the outputs.
	static bool WriteSidecar(const String& sourcePath, const AssetHeader& source, const String& importer, const List<AssetImportOutput>& outputs);
};
