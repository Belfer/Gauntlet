#include "Engine/Resource.hpp"

#include "Engine/Log.hpp"
#include "Engine/ResourceData.hpp"

#include <cassert>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace Gaun
{
    static std::unordered_map<std::size_t, ShaderData> g_shaderDataMap;

    template<>
    bool ResourceDatabase<ShaderData>::HasData(std::size_t hash)
    {
        return g_shaderDataMap.find(hash) != g_shaderDataMap.end();
    }

    template<>
    const ShaderData& ResourceDatabase<ShaderData>::GetData(std::size_t hash)
    {
        auto it = g_shaderDataMap.find(hash);
        assert(it != g_shaderDataMap.end() && "Map does not contain data!");
        return it->second;
    }

    template<>
    bool ResourceLoader<ShaderData>::LoadImpl(std::size_t hash, const std::string& filename)
    {
        auto it = g_shaderDataMap.find(hash);
        if (it != g_shaderDataMap.end())
            return true;

        std::ifstream is(ASSETS_PATH + filename);
        std::stringstream ss;
        ss << is.rdbuf();

        ShaderData data;
        data.text = ss.str();

        g_shaderDataMap.insert(std::make_pair(hash, data));
        return true;
    }

    template<>
    bool ResourceLoader<ShaderData>::UnloadImpl(std::size_t hash, const std::string& filename)
    {
        auto it = g_shaderDataMap.find(hash);
        if (it == g_shaderDataMap.end())
            return false;

        g_shaderDataMap.erase(it);

        return true;
    }
}

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace Gaun
{
    static std::unordered_map<std::size_t, TextureData> g_textureDataMap;

    template<>
    bool ResourceDatabase<TextureData>::HasData(std::size_t hash)
    {
        return g_textureDataMap.find(hash) != g_textureDataMap.end();
    }

    template<>
    const TextureData& ResourceDatabase<TextureData>::GetData(std::size_t hash)
    {
        auto it = g_textureDataMap.find(hash);
        assert(it != g_textureDataMap.end() && "Map does not contain data!");
        return it->second;
    }

    template<>
    bool ResourceLoader<TextureData>::LoadImpl(std::size_t hash, const std::string& filename)
    {
        auto it = g_textureDataMap.find(hash);
        if (it != g_textureDataMap.end())
            return true;

        TextureData data;
        stbi_set_flip_vertically_on_load(true);
        auto pData = stbi_load((ASSETS_PATH + filename).c_str(), &data.width, &data.height, &data.channels, 4);
        if (pData == nullptr)
            return false;

        data.pixels.resize((i64)data.width * (i64)data.height * 4);
        memcpy(data.pixels.data(), pData, data.pixels.size());
        stbi_image_free(pData);
        
        g_textureDataMap.insert(std::make_pair(hash, data));
        return true;
    }

    template<>
    bool ResourceLoader<TextureData>::UnloadImpl(std::size_t hash, const std::string& filename)
    {
        auto it = g_textureDataMap.find(hash);
        if (it == g_textureDataMap.end())
            return false;

        g_textureDataMap.erase(it);

        return true;
    }
}

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

namespace Gaun
{
    static std::unordered_map<std::size_t, ModelData> g_modelDataMap;

    template<>
    bool ResourceDatabase<ModelData>::HasData(std::size_t hash)
    {
        return g_modelDataMap.find(hash) != g_modelDataMap.end();
    }

    template<>
    const ModelData& ResourceDatabase<ModelData>::GetData(std::size_t hash)
    {
        auto it = g_modelDataMap.find(hash);
        assert(it != g_modelDataMap.end() && "Map does not contain data!");
        return it->second;
    }

    static void MeshDataLoadImpl_AssimpLoadNode(const aiScene* pScene, const aiNode* pNode, ModelData& data)
    {
        for (std::size_t i = 0; i < pNode->mNumChildren; ++i)
        {
            auto pChild = pNode->mChildren[i];
            MeshDataLoadImpl_AssimpLoadNode(pScene, pChild, data);
        }

        if (pNode->mNumMeshes == 0)
            return;

        for (std::size_t m = 0; m < pNode->mNumMeshes; ++m)
        {
            auto pMesh = pScene->mMeshes[pNode->mMeshes[m]];
            auto pMaterial = pScene->mMaterials[pMesh->mMaterialIndex];

            //assert(pMesh->mPrimitiveTypes == aiPrimitiveType::aiPrimitiveType_NGONEncodingFlag && "Only triangles are supported!");

            ModelData::Mesh mesh;
            ModelData::Material material;

            aiColor3D c(0.f, 0.f, 0.f);
            pMaterial->Get(AI_MATKEY_COLOR_DIFFUSE, c);
            material.diffuse = glm::vec3(c.r, c.g, c.b);

            mesh.vertices.resize(pMesh->mNumVertices);
            for (std::size_t v = 0; v < pMesh->mNumVertices; ++v)
            {
                auto& vert = mesh.vertices[v];
                
                const auto& p = pMesh->mVertices[v];
                vert.position = glm::vec4(p.x, p.y, p.z, 1.0f);

                if (pMesh->HasNormals())
                {
                    const auto& n = pMesh->mNormals[v];
                    vert.normal = glm::vec4(n.x, n.y, n.z, 1.0f);
                }

                if (pMesh->HasTangentsAndBitangents())
                {
                    const auto& t = pMesh->mTangents[v];
                    const auto& bt = pMesh->mBitangents[v];
                    vert.tangent = glm::vec4(t.x, t.y, t.z, 1.0f);
                    //vert.bitangent = glm::vec4(bt.x, bt.y, bt.z, 0.0f);
                }

                /*if (pMesh->HasTextureCoords(0))
                {
                    const auto& tc = pMesh->mTextureCoords[idx];
                    vert.texcoord = glm::vec2(tc[0].x, tc[0].y);
                }*/

                if (pMesh->HasVertexColors(0))
                {
                    const auto& c = pMesh->mColors[v];
                    vert.position.w = c[0].r;
                    vert.normal.w = c[0].g;
                    vert.tangent.w = c[0].b;
                }
            }

            mesh.indices.resize(pMesh->mNumFaces * (std::size_t)3);
            for (std::size_t f = 0; f < pMesh->mNumFaces; ++f)
            {
                const auto& face = pMesh->mFaces[f];
                assert(face.mNumIndices == 3 && "Only triangles are supported!");
                
                for (std::size_t i = 0; i < face.mNumIndices; ++i)
                {
                    auto idx = face.mIndices[i];
                    mesh.indices[f * 3 + i] = idx;
                }
            }

            data.meshes.emplace_back(mesh);
        }
    }

    static bool MeshDataLoadImpl_Assimp(std::size_t hash, const std::string& filename, ModelData& data)
    {
        // Create an instance of the Importer class
        Assimp::Importer importer;
        importer.SetPropertyInteger(AI_CONFIG_PP_SLM_VERTEX_LIMIT, 65536);

        // And have it read the given file with some example postprocessing
        // Usually - if speed is not the most important aspect for you - you'll
        // probably to request more postprocessing than we do in this example.
        const aiScene* pScene = importer.ReadFile(ASSETS_PATH + filename,
            aiProcess_CalcTangentSpace |
            aiProcess_Triangulate |
            aiProcess_JoinIdenticalVertices |
            aiProcess_GenSmoothNormals |
            aiProcess_SplitLargeMeshes |
            aiProcess_PreTransformVertices |
            ////aiProcess_ValidateDataStructure |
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

        // Now we can access the file's contents.
        auto pNode = pScene->mRootNode;
        MeshDataLoadImpl_AssimpLoadNode(pScene, pNode, data);

        // We're done. Everything will be cleaned up by the importer destructor
        return true;
    }

    template<>
    bool ResourceLoader<ModelData>::LoadImpl(std::size_t hash, const std::string& filename)
    {
        auto it = g_modelDataMap.find(hash);
        if (it != g_modelDataMap.end())
            return true;

        ModelData data;

        if (!MeshDataLoadImpl_Assimp(hash, filename, data))
            return false;

        g_modelDataMap.insert(std::make_pair(hash, data));
        return true;
    }

    template<>
    bool ResourceLoader<ModelData>::UnloadImpl(std::size_t hash, const std::string& filename)
    {
        auto it = g_modelDataMap.find(hash);
        if (it == g_modelDataMap.end())
            return false;

        g_modelDataMap.erase(it);

        return true;
    }
}