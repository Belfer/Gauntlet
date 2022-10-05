#include "Engine/Resource.hpp"

#include "Engine/Log.hpp"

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

#include <stb_image.h>
#include <stb_image_resize.h>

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

        MeshData data;
        std::unordered_map<MeshData::Vertex, ushort, MeshData::Vertex::hash_fn> vertexMap;

        // Loop over shapes
        for (size_t s = 0; s < shapes.size(); s++)
        {
            // Loop over faces(polygon)
            size_t index_offset = 0;
            for (size_t f = 0; f < shapes[s].mesh.num_face_vertices.size(); f++)
            {
                // per-face material
                tinyobj::material_t mat = materials[shapes[s].mesh.material_ids[f]];

                size_t fv = size_t(shapes[s].mesh.num_face_vertices[f]);

                // Loop over vertices in the face.
                for (size_t v = 0; v < fv; v++)
                {
                    MeshData::Vertex vert;

                    // access to vertex
                    tinyobj::index_t idx = shapes[s].mesh.indices[index_offset + v];
                    tinyobj::real_t vx = attrib.vertices[3 * size_t(idx.vertex_index) + 0];
                    tinyobj::real_t vy = attrib.vertices[3 * size_t(idx.vertex_index) + 1];
                    tinyobj::real_t vz = attrib.vertices[3 * size_t(idx.vertex_index) + 2];

                    vert.position.x = vx;
                    vert.position.y = vy;
                    vert.position.z = vz;

                    // Check if `normal_index` is zero or positive. negative = no normal data
                    if (idx.normal_index >= 0)
                    {
                        tinyobj::real_t nx = attrib.normals[3 * size_t(idx.normal_index) + 0];
                        tinyobj::real_t ny = attrib.normals[3 * size_t(idx.normal_index) + 1];
                        tinyobj::real_t nz = attrib.normals[3 * size_t(idx.normal_index) + 2];

                        vert.normal.x = nx;
                        vert.normal.y = ny;
                        vert.normal.z = nz;
                    }

                    // Check if `texcoord_index` is zero or positive. negative = no texcoord data
                    if (idx.texcoord_index >= 0)
                    {
                        tinyobj::real_t tx = attrib.texcoords[2 * size_t(idx.texcoord_index) + 0];
                        tinyobj::real_t ty = attrib.texcoords[2 * size_t(idx.texcoord_index) + 1];

                        vert.texcoord.x = tx;
                        vert.texcoord.y = ty;
                    }

                    // Optional: vertex colors
                    // tinyobj::real_t red   = attrib.colors[3*size_t(idx.vertex_index)+0];
                    // tinyobj::real_t green = attrib.colors[3*size_t(idx.vertex_index)+1];
                    // tinyobj::real_t blue  = attrib.colors[3*size_t(idx.vertex_index)+2];
                    //tinyobj::real_t cr = mat.diffuse[0];
                    //tinyobj::real_t cg = mat.diffuse[1];
                    //tinyobj::real_t cb = mat.diffuse[2];
                    //vert.color.r = cr;
                    //vert.color.g = cg;
                    //vert.color.b = cb;

                    // Add vertex and index
                    if (vertexMap.count(vert) == 0)
                    {
                        vertexMap[vert] = (ushort)data.vertices.size();
                        data.vertices.emplace_back(vert);
                    }

                    data.indices.emplace_back(vertexMap[vert]);
                }

                index_offset += fv;
            }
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