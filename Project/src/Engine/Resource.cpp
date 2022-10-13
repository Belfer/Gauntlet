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

#define TINYOBJLOADER_IMPLEMENTATION
#include <tiny_obj_loader.h>

namespace Gaun
{
    static std::unordered_map<std::size_t, MeshData> g_meshDataMap;

    template<>
    bool ResourceDatabase<MeshData>::HasData(std::size_t hash)
    {
        return g_meshDataMap.find(hash) != g_meshDataMap.end();
    }

    template<>
    const MeshData& ResourceDatabase<MeshData>::GetData(std::size_t hash)
    {
        auto it = g_meshDataMap.find(hash);
        assert(it != g_meshDataMap.end() && "Map does not contain data!");
        return it->second;
    }

    template<>
    bool ResourceLoader<MeshData>::LoadImpl(std::size_t hash, const std::string& filename)
    {
        auto it = g_meshDataMap.find(hash);
        if (it != g_meshDataMap.end())
            return true;

        tinyobj::ObjReaderConfig config;
        config.triangulate = true;
        config.triangulation_method = "simple";
        config.vertex_color = true;
        config.mtl_search_path = ASSETS_PATH + filename.substr(0, filename.find_last_of('/') + 1);

        tinyobj::ObjReader reader;
        if (!reader.ParseFromFile(ASSETS_PATH + filename, config))
        {
            if (!reader.Error().empty())
                Log::Print(LogLevel::ERROR, "TinyObjReader: {}", reader.Error());

            return false;
        }

        if (!reader.Warning().empty())
            Log::Print(LogLevel::WARNING, "TinyObjReader: {}", reader.Warning());

        auto& attrib = reader.GetAttrib();
        auto& shapes = reader.GetShapes();
        auto& materials = reader.GetMaterials();

        assert(shapes.size() == 1 && "Only one shape supported!");
        assert(materials.size() == 1 && "Only one material supported!");

        MeshData data;
        for (const auto& mat : materials)
        {
            MeshData::Material material;
            material.diffuse = Resource<TextureData>(mat.diffuse_texname);
            data.materials.emplace_back(material);
        }
        
        // Loop over shapes
        for (const tinyobj::shape_t& shape : shapes)
        {
            MeshData::Model model;
            model.name = shape.name;
            model.materialIdx = 0;

            std::unordered_map<glm::mat4, uint32_t> uniqueVertices;

            for (const auto& index : shape.mesh.indices)
            {
                MeshData::Vertex vert;
                vert.position.x = attrib.vertices[3 * size_t(index.vertex_index) + 0];
                vert.position.y = attrib.vertices[3 * size_t(index.vertex_index) + 1];
                vert.position.z = attrib.vertices[3 * size_t(index.vertex_index) + 2];

                vert.position.w = attrib.colors[3 * size_t(index.vertex_index) + 0];
                vert.normal.w = attrib.colors[3 * size_t(index.vertex_index) + 1];
                vert.tangent.w = attrib.colors[3 * size_t(index.vertex_index) + 2];

                if (index.normal_index >= 0)
                {
                    vert.normal.x = attrib.normals[3 * size_t(index.normal_index) + 0];
                    vert.normal.y = attrib.normals[3 * size_t(index.normal_index) + 1];
                    vert.normal.z = attrib.normals[3 * size_t(index.normal_index) + 2];
                }

                if (index.texcoord_index >= 0)
                {
                    vert.texcoord.x = attrib.texcoords[2 * size_t(index.texcoord_index) + 0];
                    vert.texcoord.y = attrib.texcoords[2 * size_t(index.texcoord_index) + 1];
                }

                glm::mat4 vertexId;
                vertexId[0] = vert.position;
                vertexId[1] = vert.normal;
                vertexId[2] = vert.tangent;
                vertexId[3] = glm::vec4(vert.texcoord, vert.bones);
                if (uniqueVertices.count(vertexId) == 0)
                {
                    uniqueVertices[vertexId] = static_cast<uint32_t>(model.vertices.size());
                    model.vertices.emplace_back(vert);
                }

                model.indices.emplace_back(uniqueVertices[vertexId]);
            }

            uniqueVertices.clear();
            data.models.emplace_back(model);
        }

        g_meshDataMap.insert(std::make_pair(hash, data));
        return true;
    }

    template<>
    bool ResourceLoader<MeshData>::UnloadImpl(std::size_t hash, const std::string& filename)
    {
        auto it = g_meshDataMap.find(hash);
        if (it == g_meshDataMap.end())
            return false;

        g_meshDataMap.erase(it);

        return true;
    }
}