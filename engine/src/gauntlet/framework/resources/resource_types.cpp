#include "gauntlet/framework/resources/resource_types.hpp"

#include "gauntlet/framework/resources/animation.hpp"
#include "gauntlet/framework/resources/data_asset.hpp"
#include "gauntlet/framework/resources/material.hpp"
#include "gauntlet/framework/resources/mesh.hpp"
#include "gauntlet/framework/resources/particle_effect.hpp"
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
		// CPU copies of every stream, plus the GPU's packed vertex and index buffers.
		const SizeType perVertex = sizeof(Vec3) * 3 + sizeof(Vec4) * 2 + sizeof(Vec2) + sizeof(Vec4i);
		return vertices * (perVertex + sizeof(Mesh::Vertex)) + mesh.GetTriangles().size() * sizeof(u32) * 2;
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
	ResourceCache::RegisterType(Resource<Animation>::MakeTypeInfo("Animation", { ".animation" }, AssetHeaderKind::JSON));
	ResourceCache::RegisterType(Resource<Skeleton>::MakeTypeInfo("Skeleton", { ".skeleton" }, AssetHeaderKind::JSON));
	ResourceTypeInfo material = Resource<Material>::MakeTypeInfo("Material", { ".material" }, AssetHeaderKind::JSON, true);
	material.saveInline = &SaveMaterialInline;
	material.loadInline = &LoadMaterialInline;
	ResourceCache::RegisterType(material);
	// Shaders are found by their file name, so a material or an #include can name one wherever it is.
	ResourceCache::RegisterType(Resource<Shader>::MakeTypeInfo("Shader", { ".shader" }, AssetHeaderKind::NAMED));
	ResourceTypeInfo dataAsset = Resource<DataAsset>::MakeTypeInfo("DataAsset", { ".data" }, AssetHeaderKind::JSON, true);
	dataAsset.saveInline = &SaveDataAssetInline;
	dataAsset.loadInline = &LoadDataAssetInline;
	ResourceCache::RegisterType(dataAsset);
	ResourceTypeInfo particles = Resource<ParticleEffect>::MakeTypeInfo("ParticleEffect", { ".particles" }, AssetHeaderKind::JSON, true);
	particles.saveInline = &SaveParticleEffectInline;
	particles.loadInline = &LoadParticleEffectInline;
	ResourceCache::RegisterType(particles);

	// Our other formats, which carry the header in a "meta" member.
	AssetRegistry::RegisterExtension(".gameobject", "GameObject", AssetHeaderKind::JSON);
	AssetRegistry::RegisterExtension(".scene", "Scene", AssetHeaderKind::JSON);
	AssetRegistry::RegisterExtension(".inputmap", "InputMap", AssetHeaderKind::JSON);

	// Someone else's formats and plain text files: no header, found by their path. The engine's
	// own formats are made from them by importing (.fbx -> .mesh, .png -> .texture).
	for (const char* ext : { ".fbx", ".obj", ".gltf", ".glb", ".dae", ".blend" })
		AssetRegistry::RegisterExtension(ext, "Model", AssetHeaderKind::EXTERNAL);
	for (const char* ext : { ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".psd", ".hdr" })
		AssetRegistry::RegisterExtension(ext, "Image", AssetHeaderKind::EXTERNAL);
	AssetRegistry::RegisterExtension(".ogg", "Audio", AssetHeaderKind::EXTERNAL);
	AssetRegistry::RegisterExtension(".ttf", "Font", AssetHeaderKind::EXTERNAL);
	AssetRegistry::RegisterExtension(".otf", "Font", AssetHeaderKind::EXTERNAL);

	// Our plain text files: no header, found by their file name, which is unique in the project.
	AssetRegistry::RegisterExtension(".wren", "Script", AssetHeaderKind::NAMED);
	AssetRegistry::RegisterExtension(".glsl", "ShaderInclude", AssetHeaderKind::NAMED);
	AssetRegistry::RegisterExtension(".slang", "ShaderInclude", AssetHeaderKind::NAMED);
}
