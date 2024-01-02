#include "Editor/AssetImporter.hpp"

#include "Engine/File.hpp"
#include "Engine/Graphics.hpp"
#include "Engine/Containers/List.hpp"
#include "Engine/Containers/HashMap.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_resize.h>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <cstring>
#include <fstream>
#include <sstream>

template <typename T>
static Resource ImportResource(const String& filename, const T& data)
{
    auto hash = ResourceData<T>::MakeHash(filename, ResourceStorage::DISK);
    auto res = Resource::Create(hash, data);

    res.Save(filename);
    res.Unload();

    return res;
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

    texture.pixels.Resize((i64)texture.width * (i64)texture.height * 4);
    memcpy(texture.pixels.Data(), pData, texture.pixels.Count());
    stbi_image_free(pData);

    auto res = ImportResource(File::RemoveExt(filename) + ".texture", texture);
    return res.IsValid();
}

struct ModelData
{
    List<Mesh> meshes;
    List<Texture> textures;
    List<Material> materials;
};

static Mat4 AssimpMat4(const aiMatrix4x4& m)
{
    Mat4 mm = Mat4::Identity();
    for (u32 i = 0; i < 4; ++i)
        for (u32 j = 0; j < 4; ++j)
            mm[i][j] = m[i][j];
    return mm;
}

static void AssimpLoadNode(const aiScene* pScene, const aiNode* pNode, ModelData& data)
{
    for (SizeType i = 0; i < pNode->mNumChildren; ++i)
    {
        auto pChild = pNode->mChildren[i];
        AssimpLoadNode(pScene, pChild, data);
    }

    if (pNode->mNumMeshes == 0)
        return;

    ENGINE_ASSERT(pNode->mNumMeshes == 1 && "Only single meshes supported!");

    List<Vec3> vertices;
    List<Vec4> colors;
    List<Vec3> normals;
    List<Vec3> tangents;
    List<Vec2> uvs;

    List<u32> triangles;

    ENGINE_ASSERT(pNode->mNumMeshes == 1, "Too many meshes!");
    for (SizeType m = 0; m < pNode->mNumMeshes; ++m)
    {
        auto pMesh = pScene->mMeshes[pNode->mMeshes[m]];

        //if (pScene->HasMaterials())
        //{
        //    mesh.materialIdx = pMesh->mMaterialIndex;
        //}

        // Extract vertex data
        vertices.Resize(pMesh->mNumVertices);
        colors.Resize(pMesh->mNumVertices);
        normals.Resize(pMesh->mNumVertices);
        tangents.Resize(pMesh->mNumVertices);
        uvs.Resize(pMesh->mNumVertices);

        for (SizeType v = 0; v < pMesh->mNumVertices; ++v)
        {
            auto& vert = vertices[v];

            const auto& p = pMesh->mVertices[v];
            vert = Vec3(p.x, p.y, p.z);

            if (pMesh->HasNormals())
            {
                auto& norm = normals[v];

                const auto& n = pMesh->mNormals[v];
                norm = Vec3(n.x, n.y, n.z);
            }

            if (pMesh->HasTangentsAndBitangents())
            {
                auto& tang = tangents[v];

                const auto& t = pMesh->mTangents[v];
                tang = Vec3(t.x, t.y, t.z);

                //const auto& bt = pMesh->mBitangents[v];
                //bitn = Vec4(bt.x, bt.y, bt.z, 0.0f);
            }

            if (pMesh->HasTextureCoords(0))
            {
                auto& uv = uvs[v];

                const auto& tc = pMesh->mTextureCoords[0][v];
                uv = Vec2(tc.x, tc.y);
            }

            if (pMesh->HasVertexColors(0))
            {
                auto& color = colors[v];

                const auto& c = pMesh->mColors[0][v];
                color = Vec4(c.r, c.g, c.b, c.a);
            }
        }

        // Extract bone data
        //if (pMesh->HasBones())
        //{
        //    for (u32 b = 0; b < pMesh->mNumBones; ++b)
        //    {
        //        const auto pBone = pMesh->mBones[b];
        //
        //        ModelData::Bone bone;
        //        bone.idx = b;
        //        bone.offset = AssimpMat4(pBone->mOffsetMatrix);
        //        mesh.armature.bones.insert(std::make_pair(pBone->mName.C_Str(), bone));
        //
        //        for (u32 w = 0; w < pBone->mNumWeights; w++)
        //        {
        //            const auto& weight = pBone->mWeights[w];
        //            auto& vert = mesh.vertices[weight.mVertexId];
        //
        //            for (u32 i = 0; i < 4; ++i)
        //            {
        //                if (vert.bones[i] != -1 && vert.weights[i] > weight.mWeight)
        //                    continue;
        //
        //                vert.bones[i] = (f32)b;
        //                vert.weights[i] = weight.mWeight;
        //                break;
        //            }
        //        }
        //    }
        //}

        triangles.Resize(pMesh->mNumFaces * 3);

        for (SizeType f = 0; f < pMesh->mNumFaces; ++f)
        {
            const auto& face = pMesh->mFaces[f];
            ENGINE_ASSERT(face.mNumIndices == 3 && "Only triangles are supported!");

            SizeType idx = f * 3;
            triangles[idx + 0] = face.mIndices[0];
            triangles[idx + 1] = face.mIndices[1];
            triangles[idx + 2] = face.mIndices[2];
        }

        Mesh mesh = Mesh(vertices, colors, normals, tangents, uvs, triangles);
        data.meshes.Add(mesh);
    }
}

static void AssimpCalcHierarchy(const aiScene* pScene, HashMap<String, Mat4>& matrices, f32 animTime, aiNode* pNode, const aiMatrix4x4& parent)
{
    /*String name = pNode->mName.C_Str();

    const aiAnimation* pAnimation = pScene->mAnimations[0];

    aiMatrix4x4 transform = pNode->mTransformation;

    const aiNodeAnim* pNodeAnim = FindNodeAnim(pAnimation, name);

    if (pNodeAnim)
    {
        // Interpolate scaling and generate scaling transformation matrix
        aiVector3D scale;
        //CalcInterpolatedScaling(Scaling, AnimationTime, pNodeAnim);
        //Matrix4f ScalingM;
        //ScalingM.InitScaleTransform(Scaling.x, Scaling.y, Scaling.z);

        // Interpolate rotation and generate rotation transformation matrix
        aiQuaternion rotation;
        //CalcInterpolatedRotation(RotationQ, AnimationTime, pNodeAnim);
        //Matrix4f RotationM = Matrix4f(RotationQ.GetMatrix());

        // Interpolate translation and generate translation transformation matrix
        aiVector3D translation;
        //CalcInterpolatedPosition(Translation, AnimationTime, pNodeAnim);
        //Matrix4f TranslationM;
        //TranslationM.InitTranslationTransform(Translation.x, Translation.y, Translation.z);

        // Combine the above transformations
        //transform = TranslationM * RotationM * ScalingM;
    }

    aiMatrix4x4 global = parent * transform;

    matrices[name] = m_GlobalInverseTransform * GlobalTransformation * m_BoneInfo[BoneIndex].BoneOffset;

    for (SizeType i = 0; i < pNode->mNumChildren; i++) {
        Assimp_CalcHierarchy(pScene, matrices, animTime, pNode->mChildren[i], global);
    }*/
}

//static bool AssimpLoadTextureResource(const String& filename, const aiScene* pScene, const aiMaterial* pMaterial, aiTextureType type, Resource<TextureData>& resource)
//{
//    int numTextures = pMaterial->GetTextureCount(type);
//    if (numTextures == 0)
//        return false;
//
//    aiString textureName;
//    if (pMaterial->Get(AI_MATKEY_TEXTURE(type, 0), textureName) != aiReturn_SUCCESS)
//        return false;
//
//    if (auto texture = pScene->GetEmbeddedTexture(textureName.C_Str()))
//    {
//        resource = Resource<TextureData>(filename + "/" + textureName.C_Str(), ResourceStorage::MEMORY);
//        TextureData data;
//
//        stbi_set_flip_vertically_on_load(true);
//        auto pData = stbi_load_from_memory((stbi_uc*)texture->pcData, texture->mWidth * sizeof(aiTexel), &data.width, &data.height, &data.channels, 4);
//        if (pData == nullptr)
//            return false;
//
//        data.channels = 4;
//        data.pixels.resize((i64)data.width * (i64)data.height * 4);
//        memcpy(data.pixels.data(), pData, data.pixels.size());
//        stbi_image_free(pData);
//
//        return resource.Load(&data);
//    }
//
//    resource = Resource<TextureData>(textureName.C_Str(), ResourceStorage::DISK);
//    return true;
//}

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
        //aiProcess_OptimizeGraph |
        aiProcess_SortByPType);

    // If the import failed, report it
    if (pScene == nullptr)
    {
        Log::Error(importer.GetErrorString());
        return false;
    }

    // Extract material data
    //if (pScene->HasMaterials())
    //{
    //    data.materials.resize(pScene->mNumMaterials);
    //    for (SizeType i = 0; i < pScene->mNumMaterials; ++i)
    //    {
    //        const auto pMaterial = pScene->mMaterials[i];
    //        auto& material = data.materials[i];
    //
    //        aiColor3D c(1.f, 1.f, 1.f);
    //        if (pMaterial->Get(AI_MATKEY_COLOR_DIFFUSE, c) == aiReturn_SUCCESS)
    //            material.diffuse = Vec4(c.r, c.g, c.b, 1.0f);
    //
    //        // Load textures
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_DIFFUSE, material.albedoMap))
    //        //    Log::Warning("Failed to load albedo texture from model: {}", filename);
    //        //
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_NORMALS, material.normalMap))
    //        //    Log::Warning("Failed to load normal texture from model: {}", filename);
    //        //
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_METALNESS, material.metallicMap))
    //        //    Log::Warning("Failed to load metallic texture from model: {}", filename);
    //        //
    //        // TODO: texture name is the same as aiTextureType_METALNESS
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_DIFFUSE_ROUGHNESS, material.roughnessMap))
    //        //    Log::Warning("Failed to load roughness texture from model: {}", filename);
    //        //
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_AMBIENT_OCCLUSION, material.aoMap))
    //        //    Log::Warning("Failed to load AO texture from model: {}", filename);
    //    }
    //}

    //if (pScene->HasAnimations())
    //{
    //    aiMatrix4x4 rootInvMatrix = pScene->mRootNode->mTransformation;
    //    rootInvMatrix = rootInvMatrix.Inverse();
    //
    //    data.animations.resize(pScene->mNumAnimations);
    //    for (SizeType i = 0; i < pScene->mNumAnimations; ++i)
    //    {
    //        const auto pAnim = pScene->mAnimations[i];
    //        auto& anim = data.animations[i];
    //
    //        for (SizeType j = 0; j < pAnim->mNumChannels; ++j)
    //        {
    //            const auto pChannel = pAnim->mChannels[j];
    //            std::vector<Mat4> keyframes;
    //            anim.keyframes.insert(std::make_pair(pChannel->mNodeName.C_Str(), keyframes));
    //        }
    //
    //        /*f32 time = 0.f;
    //        bool baking = true;
    //        while (baking)
    //        {
    //            f32 tps = pAnim->mTicksPerSecond != 0 ? pAnim->mTicksPerSecond : 25.0f;
    //            f32 ticks = time * tps;
    //            f32 animTime = glm::mod(ticks, (f32)pAnim->mDuration);
    //
    //            std::unordered_map<String, glm::mat4> matrices;
    //            Assimp_CalcHierarchy(pScene, matrices, animTime, pScene->mRootNode, pScene->mRootNode->mTransformation);
    //
    //            for (const auto& it : matrices)
    //            {
    //                auto it2 = anim.keyframes.find(it.first);
    //                assert(it2 != anim.keyframes.end() && "");
    //                it2->second.emplace_back(it.second);
    //            }
    //        }*/
    //    }
    //}

    // Now we can access the file's contents.
    auto pNode = pScene->mRootNode;

    ModelData data;
    AssimpLoadNode(pScene, pNode, data);

    for (SizeType i = 0; i < data.meshes.Count(); ++i)
    {
        String name = File::RemoveExt(filename) + "." + std::to_string(i) + ".mesh";
        auto res = ImportResource(name, data.meshes[i]);
    }

    // We're done. Everything will be cleaned up by the importer destructor
    return true;
}