#include "gauntlet/editor/core/asset_importer.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/json.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <gauntlet/framework/resources/animation.hpp>
#include <gauntlet/framework/resources/material.hpp>
#include <gauntlet/framework/resources/mesh.hpp>
#include <gauntlet/framework/resources/shader.hpp>
#include <gauntlet/framework/resources/skeleton.hpp>
#include <gauntlet/framework/resources/texture.hpp>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_resize2.h>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>

// One source being imported. Sources are someone else's format and carry no header: their id is
// derived from their path, and each output's header names the source it came from.
struct ImportSession
{
    String sourcePath;
    AssetId sourceId;
    bool ok = true;
};

static ImportSession BeginImport(const String& sourcePath)
{
    ImportSession session;
    session.sourcePath = AssetRegistry::NormalizePath(sourcePath);
    session.sourceId = AssetId::FromLegacyPath(session.sourcePath);
    return session;
}

// What we add to an imported output, which the model doesn't have: a reimport keeps it.
template <typename T>
static void KeepAuthored(const String&, T&) {}

static void KeepAuthored(const String& path, Skeleton& data)
{
    Skeleton old;
    if (File::Exists(path) && Resource<Skeleton>::Load(path, old))
        data.SetSockets(old.GetSockets());
}

static void KeepAuthored(const String& path, Animation& data)
{
    Animation old;
    if (File::Exists(path) && Resource<Animation>::Load(path, old))
        data.SetEvents(old.GetEvents());
}

// Clips and rigs have a text and a binary form. Each output's header keeps the one it's imported
// in ("import": { "format": "binary" }); a new output takes the project's default ("Binary Imported
// Animations"). Other outputs have one form.
template <typename T>
static void ApplyFormat(T&, AssetHeader&) {}

static bool ImportBinary(AssetHeader& header)
{
	String format = header.GetImport("format");
	if (format != "binary" && format != "text")
		format = Data::GetBool("Binary Imported Animations", false, DataTarget::GAME) ? "binary" : "text";
	header.SetImport("format", format);
	return format == "binary";
}

static void ApplyFormat(Skeleton& data, AssetHeader& header) { data.SetBinaryFile(ImportBinary(header)); }
static void ApplyFormat(Animation& data, AssetHeader& header) { data.SetBinaryFile(ImportBinary(header)); }

template <typename T>
static bool ImportResource(ImportSession& session, const String& filename, const String& typeName, const T& data)
{
    const String path = AssetRegistry::NormalizePath(filename);
    const String key = AssetImporter::OutputKey(typeName, session.sourcePath, path);

    // A new output's id comes from its source and its key; an output that already has an id keeps
    // it, so reimporting never breaks references to it.
    AssetHeader header;
    header.type = typeName;
    header.id = AssetId::Derive(session.sourceId, key);
    if (const AssetRecord* rec = AssetRegistry::FindByPath(path); rec && !rec->legacy && !rec->IsSubresource())
    {
        header.id = rec->id;
        // Its import settings stay as they were.
        AssetHeader old;
        if (AssetFile::ReadHeader(path, rec->kind, old))
        {
            header.import = old.import;
            header.cook = old.cook;
        }
    }
    header.sourcePath = session.sourcePath;
    header.sourceKey = key;

    T output = data;
    try { KeepAuthored(path, output); }
    catch (std::exception&) {}
    ApplyFormat(output, header);
    const bool ok = Resource<T>::Create(output, path).Save(path, &header);
    session.ok &= ok;
    return ok;
}

template <typename T>
static bool RewriteForm(const String& path, bool binary)
{
    Resource<T> res(path);
    if (!res)
        return false;
    res.GetData().SetBinaryFile(binary);
    return res.Save(path);
}

bool AssetImporter::SetClipFormat(const String& path, bool binary)
{
    const bool animation = path.size() > 10 && path.compare(path.size() - 10, 10, ".animation") == 0;
    if (!(animation ? RewriteForm<Animation>(path, binary) : RewriteForm<Skeleton>(path, binary)))
        return false;
    AssetHeader header;
    if (!AssetFile::ReadHeader(path, AssetHeaderKind::JSON, header))
        return true; // no header yet: the migration gives it one
    header.SetImport("format", binary ? "binary" : "text");
    const bool ok = AssetFile::RewriteHeader(path, AssetHeaderKind::JSON, header);
    AssetRegistry::NotifySaved(path);
    return ok;
}

bool AssetImporter::WantsBinary(const String& path)
{
    AssetHeader header;
    AssetFile::ReadHeader(path, AssetHeaderKind::JSON, header);
    const String format = header.GetImport("format");
    if (format == "binary" || format == "text")
        return format == "binary";
    return Data::GetBool("Binary Imported Animations", false, DataTarget::GAME);
}

String AssetImporter::OutputKey(const String& typeName, const String& sourcePath, const String& outputPath)
{
    // Outputs are written as "<source without extension><suffix><ext>": the suffix names it.
    const String stem = File::RemoveExt(sourcePath);
    String suffix = File::RemoveExt(outputPath);
    if (suffix.rfind(stem, 0) == 0)
        suffix = suffix.substr(stem.size());
    else
        suffix = suffix.substr(suffix.find_last_of('/') + 1);
    String type = typeName;
    for (char& c : type)
        c = (char)std::tolower((unsigned char)c);
    return type + "/" + suffix;
}

bool AssetImporter::ImportTexture(const String& filename)
{
    Texture texture;

    stbi_set_flip_vertically_on_load(true);
    auto pData = stbi_load(File::GetPath(filename).c_str(), &texture.width, &texture.height, &texture.channels, 4);
    if (pData == nullptr)
        return false;

    texture.channels = 4;
    texture.depth = 1;

    texture.pixels.resize((i64)texture.width * (i64)texture.height * 4);
    memcpy(texture.pixels.data(), pData, texture.pixels.size());
    stbi_image_free(pData);

    ImportSession session = BeginImport(filename);
    return ImportResource(session, File::RemoveExt(filename) + ".texture", "Texture", texture);
}

template <typename TData>
struct ModelDataWrapper
{
    String name;
    TData data;
};

struct ModelData
{
    List<ModelDataWrapper<Mesh>> meshes;
    List<ModelDataWrapper<Texture>> textures;
    List<ModelDataWrapper<Material>> materials;
    List<ModelDataWrapper<Skeleton>> skeletons;
    List<ModelDataWrapper<Animation>> animations;
};

static Vec3 AssimpVec3(const aiVector3D& v)
{
    return Vec3(v.x, v.y, v.z);
}

static Quat AssimpQuat(const aiQuaternion& q)
{
    return Quat(q.x, q.y, q.z, q.w);
}

static Mat4 AssimpMat4(const aiMatrix4x4& m)
{
    Mat4 mm = Mat4::Identity();
    for (u32 i = 0; i < 4; ++i)
        for (u32 j = 0; j < 4; ++j)
            mm[i][j] = m[j][i];
    return mm;
}

static void AssimpLoadTexture(const aiTexture* pTexture, ModelData& data)
{
    Texture tex;

    stbi_set_flip_vertically_on_load(true);
    auto pData = stbi_load_from_memory((stbi_uc*)pTexture->pcData, pTexture->mWidth * sizeof(aiTexel), &tex.width, &tex.height, &tex.channels, 4);
    if (pData == nullptr)
        return;

    tex.channels = 4;
    tex.pixels.resize((i64)tex.width * (i64)tex.height * 4);
    memcpy(tex.pixels.data(), pData, tex.pixels.size());
    stbi_image_free(pData);

    ModelDataWrapper<Texture> entry;
    entry.name = String("_") + pTexture->mFilename.C_Str();
    entry.data = tex;
    data.textures.emplace_back(entry);
}

static void AssimpLoadMaterial(const aiMaterial* pMaterial, ModelData& data)
{
    for (SizeType j = 0; j < pMaterial->mNumProperties; ++j)
    {
        const auto pProperty = pMaterial->mProperties[j];
        pProperty->mType;
    }

    Material mat;

    ModelDataWrapper<Material> entry;
    entry.name = "_" + String(pMaterial->GetName().C_Str());
    entry.data = mat;
    data.materials.emplace_back(entry);
}

static void AssimpReadHeirarchy(
    HashMap<String, SizeType>& boneMap,
    List<Skeleton::Bone>& bones,
    Tree<String>& boneTree, TreeNodeId nodeId,
    const aiNode* pNode)
{
    String boneName = pNode->mName.C_Str();
    auto it = boneMap.find(boneName);
    if (it == boneMap.end())
    {
        Skeleton::Bone bone;
        bone.local = AssimpMat4(pNode->mTransformation);

        bones.emplace_back(bone);
        boneMap[boneName] = bones.size() - 1;
    }
    else
    {
        auto& bone = bones[it->second];
        bone.local = AssimpMat4(pNode->mTransformation);
    }

    for (SizeType c = 0; c < pNode->mNumChildren; ++c)
    {
        const auto pChild = pNode->mChildren[c];
        
        TreeNodeId childId = boneTree.CreateNode(pChild->mName.C_Str());
        boneTree.AddChild(nodeId, childId);
        AssimpReadHeirarchy(boneMap, bones, boneTree, childId, pChild);
    }
}

static void AssimpLoadSkeleton(const aiScene* pScene, ModelData& data)
{
    List<Skeleton::Bone> bones;
    HashMap<String, SizeType> boneMap;
    Tree<String> boneTree;

    for (u32 m = 0; m < pScene->mNumMeshes; ++m)
    {
        auto pMesh = pScene->mMeshes[m];

        // Extract bone data
        if (pMesh->HasBones())
        {
            for (u32 b = 0; b < pMesh->mNumBones; ++b)
            {
                auto pBone = pMesh->mBones[b];

                String boneName = pBone->mName.C_Str();
                if (boneMap.find(boneName) == boneMap.end())
                {
                    Skeleton::Bone bone;
                    bone.offset = AssimpMat4(pBone->mOffsetMatrix);

                    bones.emplace_back(bone);
                    boneMap[boneName] = bones.size() - 1;
                }
            }
        }
    }

    if (bones.empty())
        return;

    auto pRoot = pScene->mRootNode;
    auto rootId = boneTree.CreateNode(pRoot->mName.C_Str());
    AssimpReadHeirarchy(boneMap, bones, boneTree, rootId, pRoot);

    Skeleton skel(bones, boneMap, boneTree);

    ModelDataWrapper<Skeleton> entry;
    entry.name = "";
    entry.data = skel;
    data.skeletons.emplace_back(entry);
}

static void AssimpLoadMesh(const aiScene* pScene, const aiNode* pNode, ModelData& data)
{
    for (SizeType m = 0; m < pNode->mNumMeshes; ++m)
    {
        auto pMesh = pScene->mMeshes[pNode->mMeshes[m]];

        List<Vec3> vertices;
        List<Vec4> colors;
        List<Vec3> normals;
        List<Vec3> tangents;
        List<Vec2> uvs;
        List<Vec4i> bones;
        List<Vec4> weights;

        List<u32> triangles;

        // Extract vertex data
        vertices.resize(pMesh->mNumVertices);
        colors.resize(pMesh->mNumVertices);
        normals.resize(pMesh->mNumVertices);
        tangents.resize(pMesh->mNumVertices);
        uvs.resize(pMesh->mNumVertices);
        bones.resize(pMesh->mNumVertices);
        weights.resize(pMesh->mNumVertices);

        for (SizeType v = 0; v < pMesh->mNumVertices; ++v)
        {
            auto& vert = vertices[v];

            const auto& p = pMesh->mVertices[v];
            vert = Vec3(p.x, p.y, p.z);

            auto& norm = normals[v];
            norm = Vec3(0, 0, 0);
            if (pMesh->HasNormals())
            {
                const auto& n = pMesh->mNormals[v];
                norm = Vec3(n.x, n.y, n.z);
            }

            auto& tang = tangents[v];
            tang = Vec3(0, 0, 0);
            if (pMesh->HasTangentsAndBitangents())
            {
                const auto& t = pMesh->mTangents[v];
                tang = Vec3(t.x, t.y, t.z);
            }

            auto& uv = uvs[v];
            uv = Vec2(0, 0);
            if (pMesh->HasTextureCoords(0))
            {
                const auto& tc = pMesh->mTextureCoords[0][v];
                uv = Vec2(tc.x, tc.y);
            }

            auto& color = colors[v];
            color = Vec4(1, 1, 1, 1);
            if (pMesh->HasVertexColors(0))
            {
                const auto& c = pMesh->mColors[0][v];
                color = Vec4(c.r, c.g, c.b, c.a);
            }

            auto& bone = bones[v];
            bone = Vec4i(-1, -1, -1, -1);

            auto& weight = weights[v];
            weight = Vec4(0, 0, 0, 0);
        }

        // Extract face data
        triangles.resize(pMesh->mNumFaces * 3LL);

        for (SizeType f = 0; f < pMesh->mNumFaces; ++f)
        {
            const auto& face = pMesh->mFaces[f];
            GAUNTLET_ASSERT(face.mNumIndices == 3, "Only triangles are supported!");

            SizeType idx = f * 3;
            triangles[idx + 0] = face.mIndices[0];
            triangles[idx + 1] = face.mIndices[1];
            triangles[idx + 2] = face.mIndices[2];
        }

        // Extract bone data
        if (pMesh->HasBones())
        {
            // TODO: Handle models with more than one skeleton
            GAUNTLET_ENSURE(data.skeletons.size() > 0);
            auto& skeleton = data.skeletons[0].data;

            u32 boneCount = 0;
            for (u32 b = 0; b < pMesh->mNumBones; ++b)
            {
                const auto pBone = pMesh->mBones[b];

                String boneName = pBone->mName.C_Str();
                auto it = skeleton.GetBoneMap().find(boneName);
                GAUNTLET_ENSURE(it != skeleton.GetBoneMap().end());

                u32 boneIdx = (u32)it->second;
                for (u32 w = 0; w < pBone->mNumWeights; ++w)
                {
                    auto pWeight = pBone->mWeights[w];
                    u32 vertexId = pWeight.mVertexId;

                    GAUNTLET_ENSURE(vertexId <= vertices.size());

                    auto& bone = bones[vertexId];
                    auto& weight = weights[vertexId];
                    u8 minIdx = 0;
                    f32 minWeight = weight[minIdx];

                    for (u8 i = 1; i < SKELETON_MAX_BONES; ++i)
                    {
                        if (weight[i] < minWeight)
                        {
                            minWeight = weight[i];
                            minIdx = i;
                        }
                    }

                    if (pWeight.mWeight > minWeight)
                    {
                        weight[minIdx] = pWeight.mWeight;
                        bone[minIdx] = boneIdx;
                    }
                }
            }
        }

        Mat4 transform = AssimpMat4(pNode->mTransformation);
        Mesh mesh(transform, vertices, colors, normals, tangents, uvs, bones, weights, triangles);

        ModelDataWrapper<Mesh> entry;
        entry.name = String("_") + pNode->mName.C_Str();
        entry.data = mesh;
        data.meshes.emplace_back(entry);
    }

    for (SizeType c = 0; c < pNode->mNumChildren; ++c)
    {
        const auto pChild = pNode->mChildren[c];
        AssimpLoadMesh(pScene, pChild, data);
    }
}

static void AssimpLoadAnimation(const aiAnimation* pAnimation, ModelData& data)
{
    String animationName = pAnimation->mName.C_Str();

    HashMap<String, Animation::Keyframes> channels;
    for (SizeType c = 0; c < pAnimation->mNumChannels; ++c)
    {
        auto pChannel = pAnimation->mChannels[c];
        String channelName = pChannel->mNodeName.C_Str();

        Animation::Keyframes keyframes;
        
        for (SizeType p = 0; p < pChannel->mNumPositionKeys; ++p)
        {
            const auto& k = pChannel->mPositionKeys[p];
            Animation::PositionKey key;
            key.position = AssimpVec3(k.mValue);
            key.timeStamp = (f32)k.mTime;
            keyframes.positionKeys.emplace_back(key);
        }

        for (SizeType r = 0; r < pChannel->mNumRotationKeys; ++r)
        {
            const auto& k = pChannel->mRotationKeys[r];
            Animation::RotationKey key;
            key.rotation = AssimpQuat(k.mValue);
            key.timeStamp = (f32)k.mTime;
            keyframes.rotationKeys.emplace_back(key);
        }

        for (SizeType s = 0; s < pChannel->mNumScalingKeys; ++s)
        {
            const auto& k = pChannel->mScalingKeys[s];
            Animation::ScaleKey key;
            key.scale = AssimpVec3(k.mValue);
            key.timeStamp = (f32)k.mTime;
            keyframes.scaleKeys.emplace_back(key);
        }

        channels.insert(std::make_pair(channelName, keyframes));
    }

    f32 duration = (f32)pAnimation->mDuration;
    f32 tps = (f32)pAnimation->mTicksPerSecond;

    Animation anim(animationName, duration, tps, channels);

    ModelDataWrapper<Animation> entry;
    entry.name = String("_") + pAnimation->mName.C_Str();
    entry.data = anim;
    data.animations.emplace_back(entry);
}

bool AssetImporter::ImportModel(const String& filename)
{
    // Create an instance of the Importer class
    Assimp::Importer importer;
    importer.SetPropertyInteger(AI_CONFIG_PP_SLM_VERTEX_LIMIT, 65536);

    // And have it read the given file with some example postprocessing
    // Usually - if speed is not the most important aspect for you - you'll
    // probably to request more postprocessing than we do in this example.
    const aiScene* pScene = importer.ReadFile(File::GetPath(filename),
        aiProcess_CalcTangentSpace |
        aiProcess_Triangulate |
        aiProcess_JoinIdenticalVertices |
        aiProcess_GenSmoothNormals |
        aiProcess_SplitLargeMeshes |
        //aiProcess_ValidateDataStructure |
        aiProcess_ImproveCacheLocality |
        aiProcess_RemoveRedundantMaterials |
        aiProcess_OptimizeMeshes |
        //aiProcess_PopulateArmatureData |
        //aiProcess_OptimizeGraph |
        aiProcess_SortByPType);

    // If the import failed, report it
    if (pScene == nullptr)
    {
        GAUNTLET_LOGE("Failed to import model: {} - Message: {}", filename, importer.GetErrorString());
        return false;
    }

    ModelData data{};
    ImportSession session = BeginImport(filename);
    
    // Extract textures
    if (pScene->HasTextures())
    {
        data.textures.reserve(pScene->mNumTextures);
        for (SizeType i = 0; i < pScene->mNumTextures; ++i)
        {
            const auto pTexture = pScene->mTextures[i];
            AssimpLoadTexture(pTexture, data);
        }

        for (SizeType i = 0; i < data.textures.size(); ++i)
        {
            String name = File::RemoveExt(filename) + data.textures[i].name + "_" + std::to_string(i) + ".texture";
            ImportResource(session, name, "Texture", data.textures[i].data);
        }
    }

    // Extract materials
    if (pScene->HasMaterials())
    {
        data.materials.reserve(pScene->mNumMaterials);
        for (SizeType i = 0; i < pScene->mNumMaterials; ++i)
        {
            const auto pMaterial = pScene->mMaterials[i];
            AssimpLoadMaterial(pMaterial, data);
        }

        for (SizeType i = 0; i < data.materials.size(); ++i)
        {
            String name = File::RemoveExt(filename) + data.materials[i].name + "_" + std::to_string(i) + ".material";
            ImportResource(session, name, "Material", data.materials[i].data);
        }
    }

    // Extract skeletons
    //if (pScene->hasSkeletons())
    {
        //data.skeletons.reserve(pScene->mNumSkeletons);
        //for (SizeType i = 0; i < pScene->mNumSkeletons; ++i)
        {
            //const auto pSkeleton = pScene->mSkeletons[i];
            AssimpLoadSkeleton(pScene, data);
        }

        for (SizeType i = 0; i < data.skeletons.size(); ++i)
        {
            String name = File::RemoveExt(filename) + data.skeletons[i].name + "_" + std::to_string(i) + ".skeleton";
            ImportResource(session, name, "Skeleton", data.skeletons[i].data);
        }
    }

    // Extract meshes
    //if (pScene->HasMeshes())
    {
        //data.meshes.reserve(pScene->mNumMeshes);
        //for (SizeType i = 0; i < pScene->mNumMeshes; ++i)
        {
            //const auto pMesh = pScene->mMeshes[i];
            AssimpLoadMesh(pScene, pScene->mRootNode, data);
        }
    
        for (SizeType i = 0; i < data.meshes.size(); ++i)
        {
            String name = File::RemoveExt(filename) + data.meshes[i].name + "_" + std::to_string(i) + ".mesh";
            ImportResource(session, name, "Mesh", data.meshes[i].data);
        }
    }

    // Extract animations
    if (pScene->HasAnimations())
    {
        data.skeletons.reserve(pScene->mNumAnimations);
        for (SizeType i = 0; i < pScene->mNumAnimations; ++i)
        {
            const auto pAnimation = pScene->mAnimations[i];
            AssimpLoadAnimation(pAnimation, data);
        }

        for (SizeType i = 0; i < data.animations.size(); ++i)
        {
            String name = File::RemoveExt(filename) + data.animations[i].name + "_" + std::to_string(i) + ".animation";
            ImportResource(session, name, "Animation", data.animations[i].data);
        }
    }

    return session.ok;
}