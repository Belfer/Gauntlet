#include "gauntlet/framework/resources/resource_types.hpp"

#include "gauntlet/framework/resources/animation.hpp"
#include "gauntlet/framework/resources/material.hpp"
#include "gauntlet/framework/resources/mesh.hpp"
#include "gauntlet/framework/resources/shader.hpp"
#include "gauntlet/framework/resources/skeleton.hpp"
#include "gauntlet/framework/resources/texture.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/resource.hpp>

namespace
{
	SizeType MeshMemory(const void* data)
	{
		const Mesh& mesh = *static_cast<const Mesh*>(data);
		const SizeType vertices = mesh.GetVertices().size();
		// CPU copies of every stream, plus the GPU's interleaved vertex and index buffers.
		const SizeType perVertex = sizeof(Vec3) * 3 + sizeof(Vec4) * 2 + sizeof(Vec2) + sizeof(Vec4i);
		return vertices * perVertex * 2 + mesh.GetTriangles().size() * sizeof(u32) * 2;
	}

	SizeType TextureMemory(const void* data)
	{
		// The pixels are kept on the CPU and uploaded once.
		return static_cast<const Texture*>(data)->pixels.size() * 2;
	}
}

void RegisterResourceTypes()
{
	static bool s_registered = false;
	if (s_registered)
		return;
	s_registered = true;

	ResourceCache::RegisterType(Resource<Mesh>::MakeTypeInfo("Mesh", { ".mesh" }, AssetHeaderKind::BINARY, false, &MeshMemory));
	ResourceCache::RegisterType(Resource<Texture>::MakeTypeInfo("Texture", { ".texture" }, AssetHeaderKind::BINARY, false, &TextureMemory));
	ResourceCache::RegisterType(Resource<Animation>::MakeTypeInfo("Animation", { ".animation" }, AssetHeaderKind::BINARY));
	ResourceCache::RegisterType(Resource<Skeleton>::MakeTypeInfo("Skeleton", { ".skeleton" }, AssetHeaderKind::BINARY));
	ResourceCache::RegisterType(Resource<Material>::MakeTypeInfo("Material", { ".material" }, AssetHeaderKind::JSON, true));
	ResourceCache::RegisterType(Resource<Shader>::MakeTypeInfo("Shader", { ".shader" }, AssetHeaderKind::COMMENT));

	// Our other formats, which carry the header in a "meta" member.
	AssetRegistry::RegisterExtension(".gameobject", "GameObject", AssetHeaderKind::JSON);
	AssetRegistry::RegisterExtension(".scene", "Scene", AssetHeaderKind::JSON);
	AssetRegistry::RegisterExtension(".inputmap", "InputMap", AssetHeaderKind::JSON);

	// Someone else's formats: a .meta sidecar holds the header and the import settings.
	for (const char* ext : { ".fbx", ".obj", ".gltf", ".glb", ".dae", ".blend" })
		AssetRegistry::RegisterExtension(ext, "Model", AssetHeaderKind::SIDECAR);
	for (const char* ext : { ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".psd", ".hdr" })
		AssetRegistry::RegisterExtension(ext, "Image", AssetHeaderKind::SIDECAR);
	AssetRegistry::RegisterExtension(".ogg", "Audio", AssetHeaderKind::SIDECAR);
	AssetRegistry::RegisterExtension(".ttf", "Font", AssetHeaderKind::SIDECAR);
	AssetRegistry::RegisterExtension(".otf", "Font", AssetHeaderKind::SIDECAR);
	AssetRegistry::RegisterExtension(".wren", "Script", AssetHeaderKind::SIDECAR);
	AssetRegistry::RegisterExtension(".glsl", "ShaderInclude", AssetHeaderKind::SIDECAR);
}
