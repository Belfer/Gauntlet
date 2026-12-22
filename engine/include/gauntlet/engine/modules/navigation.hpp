#pragma once

#include "gauntlet/engine/core/type.hpp"
#include "gauntlet/engine/core/math.hpp"

// Where characters can walk, and how to get from one place to another: a navigation mesh
// (Recast & Detour) built from the level's static colliders.
//
// There's nothing to bake or save. The first query in a scene builds it (tens of milliseconds
// for a dungeon level); after that, when a static collider is added, removed or moved (a gate
// sinking), only the tiles around it are built again, once it has stopped moving. The agent's
// size is a project setting ("Nav Agent Radius" and the rest, in the editor's Settings panel).
class Navigation
{
public:
	// Corner points from the walkable point nearest start to the one nearest end, along the
	// mesh. When end can't be reached, the path goes as close as it can. Empty when start isn't
	// near the mesh, or there is no mesh.
	static List<Vec3> FindPath(const Vec3& start, const Vec3& end);

	// The walkable point nearest pos (within a couple of metres); false when there's none.
	static bool NearestPoint(const Vec3& pos, Vec3& out);

	// Whether a character can walk in a straight line from start to end without leaving the mesh.
	static bool Raycast(const Vec3& start, const Vec3& end);

	// A random walkable point within radius of center that can be reached from it.
	static bool RandomPoint(const Vec3& center, f32 radius, Vec3& out);

	// Builds it again on the next query (after changing the agent settings).
	static void Invalidate();

	// The mesh as bytes to keep in the scene file, built fresh for the colliders as they are.
	// False when nothing is walkable.
	static bool SaveCache(List<u8>& bytes);
	// The bytes a scene was saved with (null for none). The next query uses them if the scene's
	// colliders and the settings still match what they were built from, and builds otherwise.
	static void LoadCache(const List<u8>* bytes);

	// The mesh's polygon edges as line segments (two points each), building it first if needed:
	// for the editor's overlay. Edges with nothing walkable past them go to outline, the rest to
	// inner. False when there's nothing walkable.
	static bool GetDebugLines(List<Vec3>& inner, List<Vec3>& outline);

	// How long the last full build took, and how many tiles it has.
	static f32 GetLastBuildMs();
	static i32 GetTileCount();

private:
	friend class Runtime;

	static void Shutdown();
};
