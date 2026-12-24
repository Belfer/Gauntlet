#pragma once

#include <gauntlet/engine/core/type.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

// How the packager cooks a mesh: its vertices packed as the GPU reads them (Mesh::Vertex, 44
// bytes), identical vertices merged, and the triangles and vertices reordered for the GPU's
// vertex cache, overdraw and memory fetches (meshoptimizer), then stored with meshoptimizer's
// codecs (payload version 2), which zstd compresses further.
//
// The project's "Cook Meshes" setting turns it off; a mesh's header can too ("cook": {"optimize":
// "off"}), for a mesh something reads by vertex index.
namespace MeshCook
{
	struct Stats
	{
		u64 vertices = 0, merged = 0;	// vertices before, and how many were merged away
		f32 acmrBefore = 0, acmrAfter = 0;	// vertex shader runs per triangle (cache size 16)
	};

	// Cooks a .mesh file's bytes in place. A cooked file, one switched off, or one without
	// triangles is left as it is. False only if it can't be read.
	bool CookFile(List<char>& bytes, bool enabled, String& error, Stats* stats = nullptr);
}
