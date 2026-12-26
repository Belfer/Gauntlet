#include "gauntlet/engine/modules/navigation.hpp"
#include "gauntlet/engine/modules/physics.hpp"
#include "gauntlet/engine/core/data.hpp"
#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/profiler.hpp"
#include "gauntlet/framework/gameobject.hpp"

#include <Recast.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>

#include <chrono>
#include <cmath>
#include <cfloat>
#include <cstring>
#include <random>

using Clock = std::chrono::steady_clock;

namespace
{
	constexpr int TILE_CELLS = 64;             // cells along a tile's side
	constexpr int MAX_PATH_POLYS = 256;
	constexpr int MAX_PATH_POINTS = 64;
	constexpr f32 SETTLE_SECONDS = 0.25f;      // a moved collider must stay put this long before its tiles rebuild
	const f32 QUERY_EXTENTS[3] = { 2.0f, 4.0f, 2.0f }; // how far from the mesh a query point may be

	struct Settings
	{
		f32 radius = 0.45f;
		f32 height = 1.8f;
		f32 climb = 0.4f;
		f32 slope = 45.0f;
		f32 cellSize = 0.2f;
		f32 cellHeight = 0.1f;
	};

	struct State
	{
		dtNavMesh* mesh = nullptr;
		dtNavMeshQuery* query = nullptr;
		dtQueryFilter filter;
		Settings settings;

		bool built = false;          // built for the current geometry (the mesh may still be null: nothing walkable)
		PhysicsBox bounds;           // what the tile grid covers
		f32 tileWorld = 0.0f;        // a tile's side in metres
		int tilesX = 0, tilesZ = 0;

		List<PhysicsBox> pending;    // moved colliders whose tiles wait to be rebuilt
		bool pendingAll = false;
		Clock::time_point lastChange;

		f32 lastBuildMs = 0.0f;
		int tileCount = 0;

		List<u8> cache;              // tiles saved with the scene, used while the geometry matches
		u64 geometryHash = 0;        // of the triangles and settings the last full build used
	};

	State s;
	std::mt19937 s_rng(12345);

	Settings ReadSettings()
	{
		Data::DeclareFloat("Nav Agent Radius", 0.45f, DataTarget::GAME, "Navigation: how wide the characters that walk the navigation mesh are (m). Walls are kept this far away.");
		Data::DeclareFloat("Nav Agent Height", 1.8f, DataTarget::GAME, "Navigation: how tall they are (m). Gaps lower than this aren't walkable.");
		Data::DeclareFloat("Nav Max Climb", 0.4f, DataTarget::GAME, "Navigation: the tallest step they walk up (m).");
		Data::DeclareFloat("Nav Max Slope", 45.0f, DataTarget::GAME, "Navigation: the steepest slope they walk up (degrees).");
		Data::DeclareFloat("Nav Cell Size", 0.2f, DataTarget::GAME, "Navigation: how finely the level is sampled (m). Smaller is more exact and slower to build.");
		Settings out;
		out.radius = Math::Max(Data::GetFloat("Nav Agent Radius", 0.45f, DataTarget::GAME), 0.05f);
		out.height = Math::Max(Data::GetFloat("Nav Agent Height", 1.8f, DataTarget::GAME), 0.2f);
		out.climb = Math::Max(Data::GetFloat("Nav Max Climb", 0.4f, DataTarget::GAME), 0.0f);
		out.slope = Math::Clamp(Data::GetFloat("Nav Max Slope", 45.0f, DataTarget::GAME), 0.0f, 89.0f);
		out.cellSize = Math::Clamp(Data::GetFloat("Nav Cell Size", 0.2f, DataTarget::GAME), 0.05f, 2.0f);
		out.cellHeight = out.cellSize * 0.5f;
		return out;
	}

	void Free()
	{
		dtFreeNavMeshQuery(s.query);
		dtFreeNavMesh(s.mesh);
		s.query = nullptr;
		s.mesh = nullptr;
		s.tileCount = 0;
	}

	unsigned NextPow2(unsigned v)
	{
		unsigned p = 1;
		while (p < v && p < 0x80000000u) // past the top bit it would wrap to 0 and never end
			p <<= 1;
		return p;
	}

	unsigned Log2(unsigned v)
	{
		unsigned r = 0;
		while (v >>= 1)
			r++;
		return r;
	}

	void TileBox(int tx, int tz, f32* bmin, f32* bmax)
	{
		bmin[0] = s.bounds.min.x + tx * s.tileWorld;
		bmin[1] = s.bounds.min.y;
		bmin[2] = s.bounds.min.z + tz * s.tileWorld;
		bmax[0] = bmin[0] + s.tileWorld;
		bmax[1] = s.bounds.max.y;
		bmax[2] = bmin[2] + s.tileWorld;
	}

	// One tile's navigation data from the triangles that touch it (indices into verts), or null
	// when nothing in it is walkable. The way Recast's own tiled sample does it.
	u8* BuildTileData(int tx, int tz, const f32* verts, int vertCount, const List<int>& tris, int& dataSize)
	{
		dataSize = 0;
		const Settings& set = s.settings;
		if (tris.empty())
			return nullptr;

		rcConfig cfg = {};
		cfg.cs = set.cellSize;
		cfg.ch = set.cellHeight;
		cfg.walkableSlopeAngle = set.slope;
		cfg.walkableHeight = (int)std::ceil(set.height / cfg.ch);
		cfg.walkableClimb = (int)std::floor(set.climb / cfg.ch);
		cfg.walkableRadius = (int)std::ceil(set.radius / cfg.cs);
		cfg.maxEdgeLen = (int)(12.0f / cfg.cs);
		cfg.maxSimplificationError = 1.3f;
		cfg.minRegionArea = 8 * 8;
		cfg.mergeRegionArea = 20 * 20;
		cfg.maxVertsPerPoly = DT_VERTS_PER_POLYGON;
		cfg.tileSize = TILE_CELLS;
		cfg.borderSize = cfg.walkableRadius + 3;
		cfg.width = cfg.tileSize + cfg.borderSize * 2;
		cfg.height = cfg.tileSize + cfg.borderSize * 2;
		cfg.detailSampleDist = cfg.cs * 6.0f;
		cfg.detailSampleMaxError = cfg.ch;
		TileBox(tx, tz, cfg.bmin, cfg.bmax);
		cfg.bmin[0] -= cfg.borderSize * cfg.cs;
		cfg.bmin[2] -= cfg.borderSize * cfg.cs;
		cfg.bmax[0] += cfg.borderSize * cfg.cs;
		cfg.bmax[2] += cfg.borderSize * cfg.cs;

		rcContext ctx(false);
		rcHeightfield* hf = rcAllocHeightfield();
		rcCompactHeightfield* chf = nullptr;
		rcContourSet* cset = nullptr;
		rcPolyMesh* pmesh = nullptr;
		rcPolyMeshDetail* dmesh = nullptr;
		u8* data = nullptr;

		const auto cleanup = [&]()
		{
			rcFreeHeightField(hf);
			rcFreeCompactHeightfield(chf);
			rcFreeContourSet(cset);
			rcFreePolyMesh(pmesh);
			rcFreePolyMeshDetail(dmesh);
		};

		if (!rcCreateHeightfield(&ctx, *hf, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch))
		{
			cleanup();
			return nullptr;
		}

		const int triCount = (int)tris.size() / 3;
		List<u8> areas((SizeType)triCount, 0);
		rcMarkWalkableTriangles(&ctx, cfg.walkableSlopeAngle, verts, vertCount, tris.data(), triCount, areas.data());
		if (!rcRasterizeTriangles(&ctx, verts, vertCount, tris.data(), areas.data(), triCount, *hf, cfg.walkableClimb))
		{
			cleanup();
			return nullptr;
		}

		rcFilterLowHangingWalkableObstacles(&ctx, cfg.walkableClimb, *hf);
		rcFilterLedgeSpans(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf);
		rcFilterWalkableLowHeightSpans(&ctx, cfg.walkableHeight, *hf);

		chf = rcAllocCompactHeightfield();
		if (!rcBuildCompactHeightfield(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf, *chf)
			|| !rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf)
			|| !rcBuildDistanceField(&ctx, *chf)
			|| !rcBuildRegions(&ctx, *chf, cfg.borderSize, cfg.minRegionArea, cfg.mergeRegionArea))
		{
			cleanup();
			return nullptr;
		}

		cset = rcAllocContourSet();
		if (!rcBuildContours(&ctx, *chf, cfg.maxSimplificationError, cfg.maxEdgeLen, *cset) || cset->nconts == 0)
		{
			cleanup();
			return nullptr;
		}

		pmesh = rcAllocPolyMesh();
		dmesh = rcAllocPolyMeshDetail();
		if (!rcBuildPolyMesh(&ctx, *cset, cfg.maxVertsPerPoly, *pmesh)
			|| !rcBuildPolyMeshDetail(&ctx, *pmesh, *chf, cfg.detailSampleDist, cfg.detailSampleMaxError, *dmesh)
			|| pmesh->npolys == 0 || pmesh->nverts >= 0xffff)
		{
			cleanup();
			return nullptr;
		}

		for (int i = 0; i < pmesh->npolys; i++)
			pmesh->flags[i] = pmesh->areas[i] == RC_WALKABLE_AREA ? 1 : 0;

		dtNavMeshCreateParams params = {};
		params.verts = pmesh->verts;
		params.vertCount = pmesh->nverts;
		params.polys = pmesh->polys;
		params.polyAreas = pmesh->areas;
		params.polyFlags = pmesh->flags;
		params.polyCount = pmesh->npolys;
		params.nvp = pmesh->nvp;
		params.detailMeshes = dmesh->meshes;
		params.detailVerts = dmesh->verts;
		params.detailVertsCount = dmesh->nverts;
		params.detailTris = dmesh->tris;
		params.detailTriCount = dmesh->ntris;
		params.walkableHeight = set.height;
		params.walkableRadius = set.radius;
		params.walkableClimb = set.climb;
		params.tileX = tx;
		params.tileY = tz;
		params.tileLayer = 0;
		rcVcopy(params.bmin, pmesh->bmin);
		rcVcopy(params.bmax, pmesh->bmax);
		params.cs = cfg.cs;
		params.ch = cfg.ch;
		params.buildBvTree = true;

		if (!dtCreateNavMeshData(&params, &data, &dataSize))
			data = nullptr;
		cleanup();
		return data;
	}

	// The tiles a box (expanded by the tiles' border) touches, clamped to the grid.
	void TileRange(const Vec3& mn, const Vec3& mx, int& x0, int& z0, int& x1, int& z1)
	{
		const f32 border = (std::ceil(s.settings.radius / s.settings.cellSize) + 3) * s.settings.cellSize;
		x0 = Math::Clamp((int)std::floor((mn.x - border - s.bounds.min.x) / s.tileWorld), 0, s.tilesX - 1);
		z0 = Math::Clamp((int)std::floor((mn.z - border - s.bounds.min.z) / s.tileWorld), 0, s.tilesZ - 1);
		x1 = Math::Clamp((int)std::floor((mx.x + border - s.bounds.min.x) / s.tileWorld), 0, s.tilesX - 1);
		z1 = Math::Clamp((int)std::floor((mx.z + border - s.bounds.min.z) / s.tileWorld), 0, s.tilesZ - 1);
	}

	// Builds the tiles x0..x1, z0..z1 from the given triangles, replacing what was there.
	void BuildTiles(int x0, int z0, int x1, int z1, const List<Vec3>& vertices, const List<u32>& indices)
	{
		// Each triangle goes to the tiles its bounds touch (border included).
		const int w = x1 - x0 + 1, h = z1 - z0 + 1;
		List<List<int>> buckets((SizeType)(w * h));
		for (SizeType i = 0; i + 2 < indices.size(); i += 3)
		{
			const Vec3& a = vertices[indices[i]];
			const Vec3& b = vertices[indices[i + 1]];
			const Vec3& c = vertices[indices[i + 2]];
			int tx0, tz0, tx1, tz1;
			TileRange(Vec3(Math::Min(a.x, Math::Min(b.x, c.x)), 0, Math::Min(a.z, Math::Min(b.z, c.z))),
				Vec3(Math::Max(a.x, Math::Max(b.x, c.x)), 0, Math::Max(a.z, Math::Max(b.z, c.z))), tx0, tz0, tx1, tz1);
			for (int z = Math::Max(tz0, z0); z <= Math::Min(tz1, z1); z++)
				for (int x = Math::Max(tx0, x0); x <= Math::Min(tx1, x1); x++)
				{
					auto& bucket = buckets[(SizeType)((z - z0) * w + (x - x0))];
					bucket.push_back((int)indices[i]);
					bucket.push_back((int)indices[i + 1]);
					bucket.push_back((int)indices[i + 2]);
				}
		}

		const f32* verts = vertices.empty() ? nullptr : &vertices[0].x;
		for (int z = z0; z <= z1; z++)
			for (int x = x0; x <= x1; x++)
			{
				if (const dtTileRef old = s.mesh->getTileRefAt(x, z, 0))
				{
					s.mesh->removeTile(old, nullptr, nullptr);
					s.tileCount--;
				}
				int size = 0;
				u8* data = BuildTileData(x, z, verts, (int)vertices.size(), buckets[(SizeType)((z - z0) * w + (x - x0))], size);
				if (!data)
					continue;
				if (dtStatusFailed(s.mesh->addTile(data, size, DT_TILE_FREE_DATA, 0, nullptr)))
					dtFree(data);
				else
					s.tileCount++;
			}
	}

	constexpr u32 CACHE_MAGIC = 0x56414E47;      // "GNAV"
	constexpr u32 CACHE_VERSION = 1;

	// What a full build depends on: the triangles (in any order, since the physics engine lists
	// them in the order the colliders were made) and the settings.
	u64 GeometryHash(const List<Vec3>& vertices, const List<u32>& indices, const Settings& set)
	{
		auto mix = [](u64 h, u64 v)
		{
			h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
			return h * 0xFF51AFD7ED558CCDull;
		};
		auto quantize = [](f32 v) { return (u64)(i64)std::llround((double)v * 1024.0); };

		u64 sum = 0;
		for (SizeType i = 0; i + 2 < indices.size(); i += 3)
		{
			u64 h = 0xCBF29CE484222325ull;
			for (int k = 0; k < 3; k++)
			{
				const Vec3& v = vertices[indices[i + k]];
				h = mix(h, quantize(v.x));
				h = mix(h, quantize(v.y));
				h = mix(h, quantize(v.z));
			}
			sum += h;
		}

		u64 h = mix(sum, indices.size());
		for (f32 v : { set.radius, set.height, set.climb, set.slope, set.cellSize, set.cellHeight })
			h = mix(h, quantize(v));
		h = mix(h, (u64)TILE_CELLS);
		h = mix(h, (u64)DT_NAVMESH_VERSION);
		return h;
	}

	struct CacheHeader
	{
		u32 magic;
		u32 version;
		u64 hash;
		PhysicsBox bounds;
		f32 tileWorld;
		i32 tilesX, tilesZ;
		dtNavMeshParams params;
		u32 tileCount;
	};

	template <typename T>
	bool ReadValue(const List<u8>& bytes, SizeType& at, T& out)
	{
		if (at + sizeof(T) > bytes.size())
			return false;
		std::memcpy(&out, bytes.data() + at, sizeof(T));
		at += sizeof(T);
		return true;
	}

	template <typename T>
	void WriteValue(List<u8>& bytes, const T& value)
	{
		const u8* p = reinterpret_cast<const u8*>(&value);
		bytes.insert(bytes.end(), p, p + sizeof(T));
	}

	// Sets the mesh up from the scene's saved tiles if they were built from this geometry.
	bool LoadFromCache(u64 hash)
	{
		CacheHeader header;
		SizeType at = 0;
		if (!ReadValue(s.cache, at, header) || header.magic != CACHE_MAGIC || header.version != CACHE_VERSION || header.hash != hash)
			return false;

		s.bounds = header.bounds;
		s.tileWorld = header.tileWorld;
		s.tilesX = header.tilesX;
		s.tilesZ = header.tilesZ;
		s.mesh = dtAllocNavMesh();
		s.query = dtAllocNavMeshQuery();
		if (dtStatusFailed(s.mesh->init(&header.params)) || dtStatusFailed(s.query->init(s.mesh, 2048)))
		{
			Free();
			return false;
		}

		for (u32 i = 0; i < header.tileCount; i++)
		{
			u32 size = 0;
			if (!ReadValue(s.cache, at, size) || at + size > s.cache.size())
			{
				Free();
				return false;
			}
			u8* data = (u8*)dtAlloc(size, DT_ALLOC_PERM);
			std::memcpy(data, s.cache.data() + at, size);
			at += size;
			if (dtStatusFailed(s.mesh->addTile(data, (int)size, DT_TILE_FREE_DATA, 0, nullptr)))
			{
				dtFree(data);
				Free();
				return false;
			}
			s.tileCount++;
		}
		return true;
	}

	void BuildAll()
	{
		PROFILE_SECTION("Navigation build");
		const auto start = Clock::now();
		Free();
		s.built = true;
		s.pending.clear();
		s.pendingAll = false;
		s.settings = ReadSettings();

		PhysicsBox bounds;
		if (!Physics::GetStaticBounds(bounds))
			return; // nothing to walk on yet

		List<Vec3> vertices;
		List<u32> indices;
		Physics::GetStaticTriangles(vertices, indices);
		if (indices.empty())
			return;

		s.geometryHash = GeometryHash(vertices, indices, s.settings);
		if (!s.cache.empty())
		{
			if (LoadFromCache(s.geometryHash))
			{
				s.lastBuildMs = std::chrono::duration<f32, std::milli>(Clock::now() - start).count();
				GAUNTLET_LOGI("Navigation mesh: {} tiles from the scene in {:.1f} ms", s.tileCount, s.lastBuildMs);
				return;
			}
			GAUNTLET_LOGI("Navigation mesh: the scene's saved one is out of date, building it");
		}

		s.bounds = bounds;
		s.bounds.min = Vec3(bounds.min.x - 1, bounds.min.y - 1, bounds.min.z - 1);
		s.bounds.max = Vec3(bounds.max.x + 1, bounds.max.y + 1, bounds.max.z + 1);
		s.tileWorld = TILE_CELLS * s.settings.cellSize;
		const f32 spanX = std::ceil((s.bounds.max.x - s.bounds.min.x) / s.tileWorld);
		const f32 spanZ = std::ceil((s.bounds.max.z - s.bounds.min.z) / s.tileWorld);
		// Detour holds at most 2^14 tiles here: bounds that would need more are broken geometry.
		if (!std::isfinite(spanX) || !std::isfinite(spanZ) || spanX * spanZ > 16384.0f)
		{
			GAUNTLET_LOGW("Navigation: the level's bounds ({}, {}, {}) to ({}, {}, {}) are too large for a mesh", s.bounds.min.x, s.bounds.min.y, s.bounds.min.z, s.bounds.max.x, s.bounds.max.y, s.bounds.max.z);
			// Name the colliders that stretch them, once per scene.
			static Scene* named = nullptr;
			if (named != &Scene::GetCurrent())
			{
				named = &Scene::GetCurrent();
				List<std::pair<u64, PhysicsBox>> boxes;
				Physics::GetStaticBoxes(boxes);
				for (const auto& [id, box] : boxes)
				{
					const f32 far = Math::Max(Math::Max(std::abs(box.min.x), std::abs(box.max.x)), Math::Max(std::abs(box.min.z), std::abs(box.max.z)));
					if (far < 1000.0f)
						continue;
					const auto* obj = GameObject::TryFind(Scene::GetCurrent(), (EntityId)id);
					GAUNTLET_LOGW("Navigation: static collider of '{}' ({}, id {}) spans ({}, {}, {}) to ({}, {}, {})", obj ? obj->GetName() : String("?"), obj ? obj->GetClassName() : String("?"), id,
						box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z);
				}
			}
			Free();
			return;
		}
		s.tilesX = Math::Max(1, (int)spanX);
		s.tilesZ = Math::Max(1, (int)spanZ);

		const unsigned tileBits = Math::Min(Log2(NextPow2((unsigned)(s.tilesX * s.tilesZ))), 14u);
		dtNavMeshParams params = {};
		params.orig[0] = s.bounds.min.x;
		params.orig[1] = s.bounds.min.y;
		params.orig[2] = s.bounds.min.z;
		params.tileWidth = s.tileWorld;
		params.tileHeight = s.tileWorld;
		params.maxTiles = 1 << tileBits;
		params.maxPolys = 1 << (22 - tileBits);

		s.mesh = dtAllocNavMesh();
		s.query = dtAllocNavMeshQuery();
		if (dtStatusFailed(s.mesh->init(&params)) || dtStatusFailed(s.query->init(s.mesh, 2048)))
		{
			GAUNTLET_LOGW("Navigation: could not set up a mesh of {} x {} tiles", s.tilesX, s.tilesZ);
			Free();
			return;
		}

		BuildTiles(0, 0, s.tilesX - 1, s.tilesZ - 1, vertices, indices);
		s.lastBuildMs = std::chrono::duration<f32, std::milli>(Clock::now() - start).count();
		GAUNTLET_LOGI("Navigation mesh: {} tiles from {} triangles in {:.1f} ms", s.tileCount, indices.size() / 3, s.lastBuildMs);
	}

	bool Inside(const PhysicsBox& box)
	{
		return box.min.x >= s.bounds.min.x && box.max.x <= s.bounds.max.x && box.min.z >= s.bounds.min.z && box.max.z <= s.bounds.max.z
			&& box.min.y >= s.bounds.min.y && box.max.y <= s.bounds.max.y;
	}

	// Brings the mesh up to date with the colliders; false when there's nothing to query.
	bool Ensure()
	{
		List<PhysicsBox> changes;
		const bool overflow = Physics::ConsumeStaticChanges(changes);
		if (overflow || !changes.empty())
		{
			s.lastChange = Clock::now();
			if (overflow)
				s.pendingAll = true;
			for (const auto& c : changes)
			{
				if (s.mesh && !Inside(c))
					s.pendingAll = true; // the level grew (or another scene loaded): start over
				s.pending.push_back(c);
			}
		}

		// A new scene (or the first query) builds everything at once.
		if (!s.built || s.pendingAll || (!s.mesh && !s.pending.empty()))
			BuildAll();
		else if (!s.pending.empty() && std::chrono::duration<f32>(Clock::now() - s.lastChange).count() >= SETTLE_SECONDS)
		{
			// Moved pieces (a gate) rebuild only their tiles, once they've stopped moving.
			PROFILE_SECTION("Navigation update");
			PhysicsBox area = s.pending[0];
			for (const auto& c : s.pending)
			{
				area.min = Vec3(Math::Min(area.min.x, c.min.x), Math::Min(area.min.y, c.min.y), Math::Min(area.min.z, c.min.z));
				area.max = Vec3(Math::Max(area.max.x, c.max.x), Math::Max(area.max.y, c.max.y), Math::Max(area.max.z, c.max.z));
			}
			s.pending.clear();

			int x0, z0, x1, z1;
			TileRange(area.min, area.max, x0, z0, x1, z1);
			PhysicsBox within;
			f32 bmin[3], bmax[3];
			TileBox(x0, z0, bmin, bmax);
			within.min = Vec3(bmin[0] - s.tileWorld * 0.5f, s.bounds.min.y, bmin[2] - s.tileWorld * 0.5f);
			TileBox(x1, z1, bmin, bmax);
			within.max = Vec3(bmax[0] + s.tileWorld * 0.5f, s.bounds.max.y, bmax[2] + s.tileWorld * 0.5f);

			List<Vec3> vertices;
			List<u32> indices;
			Physics::GetStaticTriangles(vertices, indices, &within);
			BuildTiles(x0, z0, x1, z1, vertices, indices);
		}
		return s.mesh != nullptr && s.query != nullptr;
	}

	bool FindPoly(const Vec3& pos, dtPolyRef& ref, f32* nearest)
	{
		ref = 0;
		const f32 p[3] = { pos.x, pos.y, pos.z };
		return dtStatusSucceed(s.query->findNearestPoly(p, QUERY_EXTENTS, &s.filter, &ref, nearest)) && ref != 0;
	}

	f32 Random01()
	{
		return std::uniform_real_distribution<f32>(0.0f, 1.0f)(s_rng);
	}
}

List<Vec3> Navigation::FindPath(const Vec3& start, const Vec3& end)
{
	PROFILE_FUNCTION();
	List<Vec3> path;
	if (!Ensure())
		return path;

	dtPolyRef startRef, endRef;
	f32 sp[3], ep[3];
	if (!FindPoly(start, startRef, sp) || !FindPoly(end, endRef, ep))
		return path;

	dtPolyRef polys[MAX_PATH_POLYS];
	int polyCount = 0;
	s.query->findPath(startRef, endRef, sp, ep, &s.filter, polys, &polyCount, MAX_PATH_POLYS);
	if (polyCount == 0)
		return path;

	// Can't get all the way: head for the closest point of the last polygon reached.
	f32 goal[3] = { ep[0], ep[1], ep[2] };
	if (polys[polyCount - 1] != endRef)
		s.query->closestPointOnPoly(polys[polyCount - 1], ep, goal, nullptr);

	f32 points[MAX_PATH_POINTS * 3];
	int pointCount = 0;
	s.query->findStraightPath(sp, goal, polys, polyCount, points, nullptr, nullptr, &pointCount, MAX_PATH_POINTS);
	path.reserve((SizeType)pointCount);
	for (int i = 0; i < pointCount; i++)
		path.emplace_back(points[i * 3], points[i * 3 + 1], points[i * 3 + 2]);
	return path;
}

bool Navigation::NearestPoint(const Vec3& pos, Vec3& out)
{
	if (!Ensure())
		return false;
	dtPolyRef ref;
	f32 p[3];
	if (!FindPoly(pos, ref, p))
		return false;
	out = Vec3(p[0], p[1], p[2]);
	return true;
}

bool Navigation::Raycast(const Vec3& start, const Vec3& end)
{
	if (!Ensure())
		return false;
	dtPolyRef startRef;
	f32 sp[3];
	if (!FindPoly(start, startRef, sp))
		return false;
	const f32 ep[3] = { end.x, end.y, end.z };
	f32 t = 0.0f, normal[3];
	dtPolyRef polys[MAX_PATH_POLYS];
	int polyCount = 0;
	if (dtStatusFailed(s.query->raycast(startRef, sp, ep, &s.filter, &t, normal, polys, &polyCount, MAX_PATH_POLYS)))
		return false;
	return t == FLT_MAX; // didn't hit an edge of the mesh
}

bool Navigation::RandomPoint(const Vec3& center, f32 radius, Vec3& out)
{
	if (!Ensure())
		return false;
	dtPolyRef startRef, ref;
	f32 sp[3], p[3];
	if (!FindPoly(center, startRef, sp))
		return false;
	if (dtStatusFailed(s.query->findRandomPointAroundCircle(startRef, sp, radius, &s.filter, Random01, &ref, p)) || ref == 0)
		return false;
	out = Vec3(p[0], p[1], p[2]);
	return true;
}

void Navigation::Invalidate()
{
	s.built = false;
}

bool Navigation::SaveCache(List<u8>& bytes)
{
	PROFILE_FUNCTION();
	// Built fresh for the colliders as they are now, so the hash matches what's saved.
	Physics::ConsumeStaticChanges(s.pending);
	BuildAll();
	if (!s.mesh)
		return false;

	const dtNavMesh* mesh = s.mesh;
	CacheHeader header = {};
	header.magic = CACHE_MAGIC;
	header.version = CACHE_VERSION;
	header.hash = s.geometryHash;
	header.bounds = s.bounds;
	header.tileWorld = s.tileWorld;
	header.tilesX = s.tilesX;
	header.tilesZ = s.tilesZ;
	header.params = *mesh->getParams();
	for (int i = 0; i < mesh->getMaxTiles(); i++)
	{
		const dtMeshTile* tile = mesh->getTile(i);
		if (tile && tile->header && tile->data)
			header.tileCount++;
	}

	bytes.clear();
	WriteValue(bytes, header);
	for (int i = 0; i < mesh->getMaxTiles(); i++)
	{
		const dtMeshTile* tile = mesh->getTile(i);
		if (!tile || !tile->header || !tile->data)
			continue;
		WriteValue(bytes, (u32)tile->dataSize);
		bytes.insert(bytes.end(), tile->data, tile->data + tile->dataSize);
	}
	s.cache = bytes;
	return true;
}

void Navigation::LoadCache(const List<u8>* bytes)
{
	// A new scene: build (or take the saved tiles) on the next query.
	s.cache = bytes ? *bytes : List<u8>();
	s.built = false;
}

bool Navigation::GetDebugLines(List<Vec3>& inner, List<Vec3>& outline)
{
	inner.clear();
	outline.clear();
	if (!Ensure())
		return false;

	const dtNavMesh* mesh = s.mesh;
	for (int i = 0; i < mesh->getMaxTiles(); i++)
	{
		const dtMeshTile* tile = mesh->getTile(i);
		if (!tile || !tile->header)
			continue;
		for (int p = 0; p < tile->header->polyCount; p++)
		{
			const dtPoly& poly = tile->polys[p];
			if (poly.getType() == DT_POLYTYPE_OFFMESH_CONNECTION)
				continue;
			for (int k = 0; k < poly.vertCount; k++)
			{
				// Inner edges are shared by two polygons: list each once.
				const u16 nei = poly.neis[k];
				const bool border = nei == 0;
				if (!border && !(nei & DT_EXT_LINK) && (u32)(nei - 1) < (u32)p)
					continue;
				const f32* a = &tile->verts[poly.verts[k] * 3];
				const f32* b = &tile->verts[poly.verts[(k + 1) % poly.vertCount] * 3];
				List<Vec3>& out = border ? outline : inner;
				out.emplace_back(a[0], a[1], a[2]);
				out.emplace_back(b[0], b[1], b[2]);
			}
		}
	}
	return !inner.empty() || !outline.empty();
}

f32 Navigation::GetLastBuildMs()
{
	return s.lastBuildMs;
}

i32 Navigation::GetTileCount()
{
	return s.tileCount;
}

void Navigation::Shutdown()
{
	Free();
	s.built = false;
	s.pending.clear();
}
