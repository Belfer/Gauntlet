#include "gauntlet/framework/resources/mesh.hpp"
#include "gauntlet/framework/resources/mesh.serial.hpp"

#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/log.hpp>

#include <meshoptimizer.h>
#include <gauntlet/engine/modules/graphics.hpp>

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

static_assert(sizeof(Mesh::Vertex) == 44, "Mesh::Vertex is the packed GPU vertex");

namespace
{
    i8 Snorm8(f32 v) { return static_cast<i8>(std::lround(Math::Clamp(v, -1.0f, 1.0f) * 127.0f)); }
    u8 Unorm8(f32 v) { return static_cast<u8>(std::lround(Math::Clamp(v, 0.0f, 1.0f) * 255.0f)); }
    f32 FromSnorm8(i8 v) { return Math::Max(v / 127.0f, -1.0f); }
    f32 FromUnorm8(u8 v) { return v / 255.0f; }

    // Snaps the transform, finds the bounds and makes the GPU buffers.
    void Finish(Mesh& data, const List<Mesh::Vertex>& vertices, GraphicsHandle& vbuffer, GraphicsHandle& ibuffer, Mat4& transform, Vec3& center, f32& radius)
    {
        // Exporters write a -90 degree turn (Z-up to Y-up) as -89.99999: the entries that should be 0
        // come out at about a millionth of the scale. Tiles placed side by side then put their shared
        // edges at slightly different heights, and the floor shows flickering seams. Snap them to 0,
        // so tiles on a grid meet exactly.
        {
            f32 scale = 0.0f;
            for (int i = 0; i < 12; i++) // the 3x3 part
                if (i % 4 != 3)
                    scale = Math::Max(scale, std::fabs(transform.data[i]));
            for (int i = 0; i < 12; i++)
                if (i % 4 != 3 && std::fabs(transform.data[i]) < scale * 1e-6f)
                    transform.data[i] = 0.0f;
        }

        // Bounding sphere: the box's centre, and the farthest vertex from it.
        const List<Vec3>& positions = data.GetVertices();
        if (!positions.empty())
        {
            Vec3 lo = positions[0], hi = positions[0];
            for (const Vec3& p : positions)
            {
                lo = Vec3(Math::Min(lo.x, p.x), Math::Min(lo.y, p.y), Math::Min(lo.z, p.z));
                hi = Vec3(Math::Max(hi.x, p.x), Math::Max(hi.y, p.y), Math::Max(hi.z, p.z));
            }
            const Vec3 c = Vec3((lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f);
            f32 r2 = 0.0f;
            for (const Vec3& p : positions)
            {
                const Vec3 d = Vec3(p.x - c.x, p.y - c.y, p.z - c.z);
                r2 = Math::Max(r2, Vec3::Dot(d, d));
            }
            center = c;
            radius = Math::Max(std::sqrt(r2), 0.001f);
        }

        BufferInfo vbInfo;
        vbInfo.strideBytes = sizeof(Mesh::Vertex);
        vbInfo.type = BufferType::VERTEX_BUFFER;
        vbInfo.usage = BufferUsage::IMMUTABLE;
        vbInfo.access = BufferAccess::READ;
        vbuffer = Graphics::CreateBuffer(vbInfo, BufferData(vertices.data(), static_cast<u32>(vertices.size() * sizeof(Mesh::Vertex))));

        BufferInfo ibInfo;
        ibInfo.type = BufferType::INDEX_BUFFER;
        ibInfo.usage = BufferUsage::IMMUTABLE;
        ibInfo.access = BufferAccess::READ;
        const List<u32>& triangles = data.GetTriangles();
        ibuffer = Graphics::CreateBuffer(ibInfo, BufferData(triangles.data(), static_cast<u32>(triangles.size() * sizeof(u32))));
    }
}

const LayoutElement* Mesh::GetLayout()
{
    static const LayoutElement layout[LAYOUT_ELEMENTS] =
    {
        LayoutElement { 0, 0, 3, GraphicsValueType::FLOAT32, false, 0, 0 },	// position
        LayoutElement { 1, 0, 4, GraphicsValueType::UINT8, true, 0, 0 },	// colour
        LayoutElement { 2, 0, 4, GraphicsValueType::INT8, true, 0, 0 },		// normal
        LayoutElement { 3, 0, 4, GraphicsValueType::INT8, true, 0, 0 },		// tangent
        LayoutElement { 4, 0, 2, GraphicsValueType::FLOAT32, false, 0, 0 },	// uv
        LayoutElement { 5, 0, 4, GraphicsValueType::INT16, false, 0, 0 },	// bones (integers)
        LayoutElement { 6, 0, 4, GraphicsValueType::UINT8, true, 0, 0 }		// weights
    };
    return layout;
}

void Mesh::PackVertices(const Mesh& mesh, List<Vertex>& out)
{
    const SizeType count = mesh.m_vertices.size();
    out.resize(count);
    for (SizeType i = 0; i < count; i++)
    {
        Vertex& v = out[i];
        v.position = mesh.m_vertices[i];
        const Vec4 color = i < mesh.m_colors.size() ? mesh.m_colors[i] : Vec4(1, 1, 1, 1);
        const Vec3 normal = i < mesh.m_normals.size() ? mesh.m_normals[i] : Vec3(0, 1, 0);
        const Vec3 tangent = i < mesh.m_tangents.size() ? mesh.m_tangents[i] : Vec3(1, 0, 0);
        v.uv = i < mesh.m_uvs.size() ? mesh.m_uvs[i] : Vec2(0, 0);
        const Vec4i bones = i < mesh.m_bones.size() ? mesh.m_bones[i] : Vec4i(0, 0, 0, 0);
        const Vec4 weights = i < mesh.m_weights.size() ? mesh.m_weights[i] : Vec4(0, 0, 0, 0);
        const f32 c[4] = { color.x, color.y, color.z, color.w };
        const f32 n[3] = { normal.x, normal.y, normal.z };
        const f32 t[3] = { tangent.x, tangent.y, tangent.z };
        const i32 b[4] = { bones.x, bones.y, bones.z, bones.w };
        const f32 w[4] = { weights.x, weights.y, weights.z, weights.w };
        for (int k = 0; k < 4; k++)
        {
            v.color[k] = Unorm8(c[k]);
            v.normal[k] = k < 3 ? Snorm8(n[k]) : 0;
            v.tangent[k] = k < 3 ? Snorm8(t[k]) : 0;
            v.bones[k] = static_cast<i16>(Math::Clamp(b[k], -32768, 32767));
            v.weights[k] = Unorm8(w[k]);
        }
        // The rounded weights keep the sum the floats had (1 for skinned vertices): the
        // difference goes to the largest, so a skinned vertex never drifts from its bones.
        const f32 sum = w[0] + w[1] + w[2] + w[3];
        if (sum > 0.0f)
        {
            const int target = static_cast<int>(std::lround(Math::Clamp(sum, 0.0f, 1.0f) * 255.0f));
            int total = 0, largest = 0;
            for (int k = 0; k < 4; k++)
            {
                total += v.weights[k];
                if (v.weights[k] > v.weights[largest])
                    largest = k;
            }
            v.weights[largest] = static_cast<u8>(Math::Clamp(int(v.weights[largest]) + target - total, 0, 255));
        }
    }
}

void Mesh::UnpackVertices(const List<Vertex>& vertices, Mesh& mesh)
{
    const SizeType count = vertices.size();
    mesh.m_vertices.resize(count);
    mesh.m_colors.resize(count);
    mesh.m_normals.resize(count);
    mesh.m_tangents.resize(count);
    mesh.m_uvs.resize(count);
    mesh.m_bones.resize(count);
    mesh.m_weights.resize(count);
    for (SizeType i = 0; i < count; i++)
    {
        const Vertex& v = vertices[i];
        mesh.m_vertices[i] = v.position;
        mesh.m_colors[i] = Vec4(FromUnorm8(v.color[0]), FromUnorm8(v.color[1]), FromUnorm8(v.color[2]), FromUnorm8(v.color[3]));
        mesh.m_normals[i] = Vec3(FromSnorm8(v.normal[0]), FromSnorm8(v.normal[1]), FromSnorm8(v.normal[2]));
        mesh.m_tangents[i] = Vec3(FromSnorm8(v.tangent[0]), FromSnorm8(v.tangent[1]), FromSnorm8(v.tangent[2]));
        mesh.m_uvs[i] = v.uv;
        mesh.m_bones[i] = Vec4i(v.bones[0], v.bones[1], v.bones[2], v.bones[3]);
        mesh.m_weights[i] = Vec4(FromUnorm8(v.weights[0]), FromUnorm8(v.weights[1]), FromUnorm8(v.weights[2]), FromUnorm8(v.weights[3]));
    }
}

bool Mesh::WriteCooked(std::ostream& stream, const Mat4& transform, const List<Vertex>& vertices, const List<u32>& indices, const AssetHeader& header)
{
    if (indices.size() % 3 != 0)
        return false;
    List<u8> vertexBytes(meshopt_encodeVertexBufferBound(vertices.size(), sizeof(Vertex)));
    vertexBytes.resize(meshopt_encodeVertexBuffer(vertexBytes.data(), vertexBytes.size(), vertices.data(), vertices.size(), sizeof(Vertex)));
    List<u8> indexBytes(meshopt_encodeIndexBufferBound(indices.size(), vertices.size()));
    indexBytes.resize(meshopt_encodeIndexBuffer(indexBytes.data(), indexBytes.size(), indices.data(), indices.size()));

    AssetHeader written = header;
    written.version = COOKED_VERSION;
    if (written.type.empty())
        written.type = "Mesh";
    AssetFile::WriteBinaryHeader(stream, written);
    cereal::PortableBinaryOutputArchive archive(stream);
    const u32 vertexCount = static_cast<u32>(vertices.size()), indexCount = static_cast<u32>(indices.size());
    archive(cereal::make_nvp("transform", transform), vertexCount, indexCount, vertexBytes, indexBytes);
    return static_cast<bool>(stream);
}

bool Mesh::Read(std::istream& stream, Mesh& mesh, AssetHeader* header, List<Vertex>* cooked)
{
    if (stream.fail())
        return false;

    // Skips the header; files from before headers have none.
    AssetHeader read;
    const bool hasHeader = AssetFile::ReadBinaryHeader(stream, &read);
    if (header)
        *header = read;

    try
    {
        cereal::PortableBinaryInputArchive archive(stream);
        if (!hasHeader || read.version < COOKED_VERSION)
        {
            archive(cereal::make_nvp("mesh", mesh));
            return true;
        }

        u32 vertexCount = 0, indexCount = 0;
        List<u8> vertexBytes, indexBytes;
        archive(cereal::make_nvp("transform", mesh.m_transform), vertexCount, indexCount, vertexBytes, indexBytes);
        List<Vertex> vertices(vertexCount);
        mesh.m_triangles.resize(indexCount);
        if (meshopt_decodeVertexBuffer(vertices.data(), vertexCount, sizeof(Vertex), vertexBytes.data(), vertexBytes.size()) != 0
            || meshopt_decodeIndexBuffer(mesh.m_triangles.data(), indexCount, sizeof(u32), indexBytes.data(), indexBytes.size()) != 0)
            return false;
        UnpackVertices(vertices, mesh);
        if (cooked)
            *cooked = std::move(vertices);
        return true;
    }
    catch (std::exception&)
    {
        return false;
    }
}

template<>
bool Resource<Mesh>::Save(const String& filename, const Mesh& data, const AssetHeader& header)
{
    // Serialize data
    std::ofstream stream(File::GetPath(filename), std::ios::binary);
    if (stream.fail())
        return false;

    AssetHeader written = header;
    written.version = 1;	// the float streams; cooked meshes are written by Mesh::WriteCooked
    AssetFile::WriteBinaryHeader(stream, written);

    cereal::PortableBinaryOutputArchive archive(stream);
    archive(cereal::make_nvp("mesh", data));

    return true;
}

template<>
bool Resource<Mesh>::Load(const String& filename, Mesh& data)
{
    InputFile streamFile = File::Open(filename);
    List<Mesh::Vertex> vertices;
    if (!Mesh::Read(streamFile.Stream(), data, nullptr, &vertices))
    {
        GAUNTLET_LOGE("{}: not a mesh, or it's damaged", filename);
        return false;
    }
    if (vertices.empty())
        Mesh::PackVertices(data, vertices);
    Finish(data, vertices, data.m_vbuffers, data.m_ibuffer, data.m_transform, data.m_boundsCenter, data.m_boundsRadius);
    return true;
}

template<>
void Resource<Mesh>::Unload(const Mesh& data)
{
    Graphics::DestroyBuffer(data.m_vbuffers);
    Graphics::DestroyBuffer(data.m_ibuffer);
}