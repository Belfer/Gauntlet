#pragma once

#include <gauntlet/engine/core/byte_types.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

// Converts a project from path references to asset ids (RESOURCE_SYSTEM.md, section 9): every
// imported output gets the id derived from its source and the source's path in its header, every
// other asset of ours a fresh id, and every { storage, filename } reference becomes { uuid, path }.
// Someone else's files (.fbx, .png, .ogg) and plain text files are left alone: they have no header
// and references to them keep only their path. Binary payloads are not re-encoded: the header goes
// in front of them.
//
// Runs from the editor (Assets > Convert to asset ids, offered when a project needs it) or as
// GauntletEditor <project> --migrate-assets.
//
// It also rewrites files of types that are JSON now but were binary before (.skeleton,
// .animation) in the JSON format, keeping their ids, and scenes so that objects placed from a
// .gameobject keep only their overrides (framework/placed_objects.hpp); a .gameobject gets the
// components its script class declares.
struct AssetMigrationReport
{
	SizeType outputs = 0;		// imported outputs linked to their source
	SizeType assets = 0;		// other assets given an id
	SizeType files = 0;			// JSON files whose references were rewritten
	SizeType references = 0;	// references rewritten
	SizeType converted = 0;		// imported clips and rigs rewritten in the project's chosen form
	SizeType convertedToBinary = 0;	// of those, how many to binary
	SizeType gameObjects = 0;	// .gameobject assets given their script's declared components
	SizeType scenes = 0;		// scenes whose placed objects became asset + overrides
	SizeType instances = 0;		// those objects
	SizeType named = 0;			// shaders that lost the header they had before they were found by name
	SizeType namedReferences = 0;	// references to their old ids rewritten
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
