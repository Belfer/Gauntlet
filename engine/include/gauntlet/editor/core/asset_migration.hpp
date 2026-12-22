#pragma once

#include <gauntlet/engine/core/byte_types.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

// Converts a project from path references to asset ids (RESOURCE_SYSTEM.md, section 9): every
// source file gets a sidecar, every imported output the id derived from its source and the source
// in its header, every other asset a fresh id, and every { storage, filename } reference becomes
// { uuid, path }. Binary payloads are not re-encoded: the header goes in front of them.
//
// Runs from the editor (Assets > Convert to asset ids, offered when a project needs it) or as
// GauntletEditor <project> --migrate-assets.
struct AssetMigrationReport
{
	SizeType sources = 0;		// sidecars written
	SizeType outputs = 0;		// imported outputs linked to their source
	SizeType assets = 0;		// other assets given an id
	SizeType files = 0;			// JSON files whose references were rewritten
	SizeType references = 0;	// references rewritten
	List<String> unresolved;	// references to paths no asset has
	List<String> failures;		// files that couldn't be written
};

class AssetMigration
{
public:
	// How many assets still have no header.
	static SizeType CountLegacy();
	static bool Run(AssetMigrationReport& report);
};
