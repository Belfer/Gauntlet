#include "Engine/Graphics.hpp"

#include "Engine/Log.hpp"
#include "Engine/Guard.hpp"
#include "Engine/Window.hpp"
#include "Engine/File.hpp"
#include "Engine/Profiler.hpp"

#include "Engine/Graphics.serial.hpp"
#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>

void Material::CreatePipeline()
{
    const auto& shader = m_shader.GetData<Shader>();
    const char* shaderSrc = shader.GetSource().c_str();

    // Setup
    PipelineInfo pipelineInfo;

    pipelineInfo.numRenderTargets = 1;
    pipelineInfo.rtFormats[0] = Graphics::GetColorBufferFormat();
    pipelineInfo.dsFormat = Graphics::GetDepthBufferFormat();

    pipelineInfo.geomTopology = GeomTopology::TRIANGLES;
    pipelineInfo.faceCull = FaceCull::CCW;
    pipelineInfo.enableDepth = true;

    ShaderInfo shaderInfo;

    ShaderHandle vShader;
    shaderInfo.shaderType = ShaderType::VERTEX;
    shaderInfo.source = shaderSrc;
    Graphics::CreateShader(shaderInfo, vShader);

    ShaderHandle pShader;
    shaderInfo.shaderType = ShaderType::PIXEL;
    shaderInfo.source = shaderSrc;
    Graphics::CreateShader(shaderInfo, pShader);

    LayoutElement layoutElems[] =
    {
        LayoutElement { 0, 0, 3, ValueType::FLOAT32, false },
        LayoutElement { 1, 0, 4, ValueType::FLOAT32, false },
        LayoutElement { 2, 0, 3, ValueType::FLOAT32, false },
        LayoutElement { 3, 0, 3, ValueType::FLOAT32, false },
        LayoutElement { 4, 0, 2, ValueType::FLOAT32, false }
    };

    pipelineInfo.layoutElements = layoutElems;
    pipelineInfo.numElements = 5;

    pipelineInfo.vs = vShader;
    pipelineInfo.ps = pShader;

    Graphics::CreatePipeline(pipelineInfo, m_pipeline);

    BufferInfo cbInfo;
    cbInfo.strideBytes = sizeof(Mat4);
    cbInfo.usage = UsageFlags::DYNAMIC;
    cbInfo.bindFlags = BindFlags::UNIFORM_BUFFER;
    cbInfo.cpuAccessFlags = CpuAccessFlags::WRITE;

    Graphics::CreateBuffer(cbInfo, m_cbuffer);

    Graphics::SetStaticVariable(m_pipeline, ShaderType::VERTEX, "Constants", m_cbuffer);

    //ShaderResourceBinding srb;
    //s_pipeline.CreateShaderResourceBinding(&srb, true);
}

void Material::Bind(const Mat4& viewProj, const Mat4& model) const
{
    Graphics::SetPipeline(m_pipeline);

    Mat4 data[] = { viewProj, model };

    BufferData vpData;
    vpData.dataSize = sizeof(Mat4) * 2;
    vpData.pData = data;
    Graphics::UpdateBuffer(m_cbuffer, vpData);
}

void Mesh::Submit()
{
    List<Vertex> vertices;
    vertices.Resize(m_vertices.Count());

    for (SizeType i = 0; i < vertices.Count(); i++)
    {
        auto& v = vertices[i];
        v.position = m_vertices[i];
        v.color = m_colors[i];
        v.normal = m_normals[i];
        v.tangent = m_tangents[i];
        v.uv = m_uvs[i];
    }

    BufferInfo vbInfo;
    vbInfo.strideBytes = sizeof(Vertex);
    vbInfo.usage = UsageFlags::IMMUTABLE;
    vbInfo.bindFlags = BindFlags::VERTEX_BUFFER;

    BufferData vbData;
    vbData.pData = vertices.Data();
    vbData.dataSize = vertices.Count() * sizeof(Vertex);

    Graphics::CreateBuffer(vbInfo, vbData, vbuffers);

    BufferInfo ibInfo;
    ibInfo.usage = UsageFlags::IMMUTABLE;
    ibInfo.bindFlags = BindFlags::INDEX_BUFFER;

    BufferData ibData;
    ibData.pData = m_triangles.Data();
    ibData.dataSize = m_triangles.Count() * sizeof(i32);

    Graphics::CreateBuffer(ibInfo, ibData, ibuffer);
}

void Mesh::Draw() const
{
    const u64 offset = 0;
    BufferHandle pBuffs[] = { vbuffers };
    Graphics::SetVertexBuffers(0, 1, pBuffs, &offset);
    Graphics::SetIndexBuffer(ibuffer, 0);

    //Graphics::CommitShaderResources(srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

    DrawIndexedAttribs attribs;
    attribs.indexType = ValueType::UINT32;
    attribs.numIndices = m_triangles.Count();
    Graphics::DrawIndexed(attribs);
}

template<>
bool ResourceData<Shader>::Load(const String& filename, Shader& data)
{
    std::ifstream is(File::GetPath(filename));
    if (is.fail())
        return false;

    std::stringstream ss;
    ss << is.rdbuf();

    data.SetSource(ss.str());

    return true;
}

template<>
bool ResourceData<Shader>::Save(const String& filename, const Shader& data)
{
    return false;
}

template<>
bool ResourceData<Texture>::Load(const String& filename, Texture& data)
{
    return false;
}

template<>
bool ResourceData<Texture>::Save(const String& filename, const Texture& data)
{
    return false;
}

template<>
bool ResourceData<Material>::Load(const String& filename, Material& data)
{
    data.m_shader = Resource::Create<Shader>("[assets]/Environment/Shaders/Simple.shader");
    data.CreatePipeline();

    return true;
}

template<>
bool ResourceData<Material>::Save(const String& filename, const Material& data)
{
    return false;
}

template<>
bool ResourceData<Mesh>::Load(const String& filename, Mesh& data)
{
    std::ifstream is(File::GetPath(filename), std::ios::binary);
    cereal::PortableBinaryInputArchive archive(is);
    archive(data);
    
    data.Submit();

    return true;
}

template<>
bool ResourceData<Mesh>::Save(const String& filename, const Mesh& data)
{
    std::ofstream os(File::GetPath(filename), std::ios::binary);
    cereal::PortableBinaryOutputArchive archive(os);
    archive(data);

    return true;
}