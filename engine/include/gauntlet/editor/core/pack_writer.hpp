#pragma once

#include <gauntlet/engine/core/pack.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include "gauntlet/editor/core/texture_cook.hpp"

#include <atomic>
#include <functional>

// Writes a .gpak (see pack.hpp) from files on disk. Each file is cooked (textures to their GPU
// format, texture_cook.hpp; meshes packed and reordered, mesh_cook.hpp; the rest as it is) and compressed on worker threads. Cooked, compressed
// blobs are kept in a cook cache keyed by the file's content, the settings and the cooker
// version, so packaging again only redoes what changed.
struct PackInput
{
	String relative;	// path in the pack, e.g. Models/Rogue.mesh
	String source;		// file on disk; empty when data holds the bytes
	List<char> data;	// the bytes, when there's no source file (the shipped secrets)
	bool hidden = false;	// Pack::ENTRY_HIDDEN: not a file the game can open
};

struct PackWriteOptions
{
	int level = 19;		// zstd level
	String cacheDir;	// empty: no cook cache
	Pack::Key key;		// valid: encrypt every blob and the table of contents
	TextureCookSettings textures;	// the project's texture defaults (a texture's header can override them)
	bool meshes = true;	// cook meshes (mesh_cook.hpp; a mesh's header can switch it off)
	std::function<void(float progress, const String& status)> progress;	// called from worker threads
};

struct PackWriteResult
{
	SizeType files = 0;
	u64 rawBytes = 0;
	u64 storedBytes = 0;	// the pack file's size
	SizeType cached = 0;	// blobs taken from the cook cache
	SizeType cooked = 0;	// files changed by a cooker in this run (not counting cached ones)
	SizeType stored = 0;	// blobs kept uncompressed (zstd didn't help)
	String error;
};

namespace PackWriter
{
	// The cooker's version: part of every cache key, so changing how files are cooked or
	// compressed invalidates the cache. Bump it with any such change.
	constexpr u32 COOK_VERSION = 2;

	bool Write(const String& packPath, const List<PackInput>& inputs, const PackWriteOptions& options, PackWriteResult& result);
}
