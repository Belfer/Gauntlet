#include "gauntlet/framework/resources/mesh.hpp"
#include "gauntlet/framework/resources/mesh.serial.hpp"

#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

template<>
bool Resource<Mesh>::Save(const String& filename, const Mesh& data, const AssetHeader& header)
{
    // TODO: Use some sort of compression (research needs to be done)

    // Serialize data
    std::ofstream stream(File::GetPath(filename), std::ios::binary);
    if (stream.fail())
        return false;

    AssetFile::WriteBinaryHeader(stream, header);

    cereal::PortableBinaryOutputArchive archive(stream);
    archive(cereal::make_nvp("mesh", data));

    return true;
}

template<>
bool Resource<Mesh>::Load(const String& filename, Mesh& data)
{
    // Deserialize data
    InputFile streamFile = File::Open(filename);
    std::istream& stream = streamFile.Stream();
    if (stream.fail())
        return false;

    // Skips the header; files from before headers have none.
    AssetFile::ReadBinaryHeader(stream, nullptr);

    cereal::PortableBinaryInputArchive archive(stream);
    archive(cereal::make_nvp("mesh", data));

    // Exporters write a -90 degree turn (Z-up to Y-up) as -89.99999: the entries that should be 0
    // come out at about a millionth of the scale. Tiles placed side by side then put their shared
    // edges at slightly different heights, and the floor shows flickering seams. Snap them to 0,
    // so tiles on a grid meet exactly.
    {
        f32 scale = 0.0f;
        for (int i = 0; i < 12; i++) // the 3x3 part
            if (i % 4 != 3)
                scale = Math::Max(scale, std::fabs(data.m_transform.data[i]));
        for (int i = 0; i < 12; i++)
            if (i % 4 != 3 && std::fabs(data.m_transform.data[i]) < scale * 1e-6f)
                data.m_transform.data[i] = 0.0f;
    }

    // Bounding sphere: the box's centre, and the farthest vertex from it.
    if (!data.m_vertices.empty())
    {
        Vec3 lo = data.m_vertices[0], hi = data.m_vertices[0];
        for (const Vec3& p : data.m_vertices)
        {
            lo = Vec3(Math::Min(lo.x, p.x), Math::Min(lo.y, p.y), Math::Min(lo.z, p.z));
            hi = Vec3(Math::Max(hi.x, p.x), Math::Max(hi.y, p.y), Math::Max(hi.z, p.z));
        }
        const Vec3 c = Vec3((lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f);
        f32 r2 = 0.0f;
        for (const Vec3& p : data.m_vertices)
        {
            const Vec3 d = Vec3(p.x - c.x, p.y - c.y, p.z - c.z);
            r2 = Math::Max(r2, Vec3::Dot(d, d));
        }
        data.m_boundsCenter = c;
        data.m_boundsRadius = Math::Max(std::sqrt(r2), 0.001f);
    }

    // Build graphic components
    List<Mesh::Vertex> vertices;
    vertices.resize(data.m_vertices.size());

    for (SizeType i = 0; i < vertices.size(); i++)
    {
        auto& v = vertices[i];
        v.position = data.m_vertices[i];
        v.color = data.m_colors[i];
        v.normal = data.m_normals[i];
        v.tangent = data.m_tangents[i];
        v.uv = data.m_uvs[i];
        v.bones = data.m_bones[i];
        v.weights = data.m_weights[i];
    }

    BufferInfo vbInfo;
    vbInfo.strideBytes = sizeof(Mesh::Vertex);
    vbInfo.type = BufferType::VERTEX_BUFFER;
    vbInfo.usage = BufferUsage::IMMUTABLE;
    vbInfo.access = BufferAccess::READ;

    BufferData vbData;
    vbData.pData = vertices.data();
    vbData.dataSize = static_cast<u32>(vertices.size() * sizeof(Mesh::Vertex));

    data.m_vbuffers = Graphics::CreateBuffer(vbInfo, vbData);

    BufferInfo ibInfo;
    ibInfo.type = BufferType::INDEX_BUFFER;
    ibInfo.usage = BufferUsage::IMMUTABLE;
    ibInfo.access = BufferAccess::READ;

    BufferData ibData;
    ibData.pData = data.m_triangles.data();
    ibData.dataSize = static_cast<u32>(data.m_triangles.size() * sizeof(i32));

    data.m_ibuffer = Graphics::CreateBuffer(ibInfo, ibData);

    return true;
}

template<>
void Resource<Mesh>::Unload(const Mesh& data)
{
    Graphics::DestroyBuffer(data.m_vbuffers);
    Graphics::DestroyBuffer(data.m_ibuffer);
}