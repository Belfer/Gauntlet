#include "gauntlet/editor/core/mesh_cook.hpp"

#include <gauntlet/engine/core/asset_header.hpp>
#include <gauntlet/framework/resources/mesh.hpp>

#include <meshoptimizer.h>

#include <sstream>

bool MeshCook::CookFile(List<char>& bytes, bool enabled, String& error, Stats* stats)
{
	Mesh mesh;
	AssetHeader header;
	List<Mesh::Vertex> cooked;
	{
		std::istringstream in(std::string(bytes.data(), bytes.size()), std::ios::binary);
		if (!Mesh::Read(in, mesh, &header, &cooked))
			return error = "not a mesh, or it's damaged", false;
	}
	String optimize = header.GetCook("optimize");
	for (auto& c : optimize)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	if (optimize == "on" || optimize == "true")
		enabled = true;
	else if (optimize == "off" || optimize == "false")
		enabled = false;

	const List<u32>& triangles = mesh.GetTriangles();
	if (!enabled || !header.IsValid() || !cooked.empty() || mesh.GetVertices().empty() || triangles.empty() || triangles.size() % 3 != 0)
		return true;
	for (const u32 index : triangles)
		if (index >= mesh.GetVertices().size())
			return error = "a triangle uses a vertex the mesh doesn't have", false;

	List<Mesh::Vertex> packed;
	Mesh::PackVertices(mesh, packed);
	const size_t vertexCount = packed.size(), indexCount = triangles.size();

	// Vertices that are the same once packed are one vertex.
	List<u32> remap(vertexCount);
	const size_t unique = meshopt_generateVertexRemap(remap.data(), triangles.data(), indexCount, packed.data(), vertexCount, sizeof(Mesh::Vertex));
	List<u32> indices(indexCount);
	meshopt_remapIndexBuffer(indices.data(), triangles.data(), indexCount, remap.data());
	List<Mesh::Vertex> vertices(unique);
	meshopt_remapVertexBuffer(vertices.data(), packed.data(), vertexCount, sizeof(Mesh::Vertex), remap.data());

	if (stats)
	{
		stats->vertices = vertexCount;
		stats->merged = vertexCount - unique;
		stats->acmrBefore = meshopt_analyzeVertexCache(triangles.data(), indexCount, vertexCount, 16, 0, 0).acmr;
	}

	meshopt_optimizeVertexCache(indices.data(), indices.data(), indexCount, unique);
	meshopt_optimizeOverdraw(indices.data(), indices.data(), indexCount, &vertices[0].position.x, unique, sizeof(Mesh::Vertex), 1.05f);
	meshopt_optimizeVertexFetch(vertices.data(), indices.data(), indexCount, vertices.data(), unique, sizeof(Mesh::Vertex));

	if (stats)
		stats->acmrAfter = meshopt_analyzeVertexCache(indices.data(), indexCount, unique, 16, 0, 0).acmr;

	std::ostringstream out(std::ios::binary);
	if (!Mesh::WriteCooked(out, mesh.GetMatrix(), vertices, indices, header))
		return error = "can't write the cooked mesh", false;
	const std::string text = out.str();
	bytes.assign(text.begin(), text.end());
	return true;
}
