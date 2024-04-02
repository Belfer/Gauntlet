#include "Engine/Modules/Graphics.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Core/Guard.hpp"
#include "Engine/Core/File.hpp"
#include "Engine/Core/Profiler.hpp"

#include "Engine/Modules/Graphics.serial.hpp"

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>

bool Graphics::Initialize(void* device)
{
    return InitializeBackend(device);
}

void Graphics::Shutdown()
{
    ShutdownBackend();
}

void Graphics::Reload()
{
}

void Graphics::Render()
{
}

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

    GraphicsHandle vShader;
    shaderInfo.shaderType = ShaderType::VERTEX;
    shaderInfo.source = shaderSrc;
    vShader = Graphics::CreateShader(shaderInfo);

    GraphicsHandle pShader;
    shaderInfo.shaderType = ShaderType::PIXEL;
    shaderInfo.source = shaderSrc;
    pShader = Graphics::CreateShader(shaderInfo);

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

    m_pipeline = Graphics::CreatePipeline(pipelineInfo);

    BufferInfo cbInfo;
    cbInfo.strideBytes = sizeof(Mat4);
    cbInfo.usage = UsageFlags::DYNAMIC;
    cbInfo.bindFlags = BindFlags::UNIFORM_BUFFER;
    cbInfo.cpuAccessFlags = CpuAccessFlags::WRITE;

    m_cbuffer = Graphics::CreateBuffer(cbInfo);

    Graphics::SetStaticVariable(m_pipeline, ShaderType::VERTEX, "Constants", m_cbuffer);

    //ShaderResourceBinding srb;
    //s_pipeline.CreateShaderResourceBinding(&srb, true);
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
    vbData.dataSize = static_cast<u32>(vertices.Count() * sizeof(Vertex));

    vbuffers = Graphics::CreateBuffer(vbInfo, vbData);

    BufferInfo ibInfo;
    ibInfo.usage = UsageFlags::IMMUTABLE;
    ibInfo.bindFlags = BindFlags::INDEX_BUFFER;

    BufferData ibData;
    ibData.pData = m_triangles.Data();
    ibData.dataSize = static_cast<u32>(m_triangles.Count() * sizeof(i32));

    ibuffer = Graphics::CreateBuffer(ibInfo, ibData);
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
    std::ifstream is(File::GetPath(filename), std::ios::binary);
    cereal::PortableBinaryInputArchive archive(is);
    archive(data);

    return true;
}

template<>
bool ResourceData<Texture>::Save(const String& filename, const Texture& data)
{
    // TODO: Use astc compression: https://developer.nvidia.com/astc-texture-compression-for-game-assets
    // Possibly using this lib: https://github.com/ARM-software/astc-encoder

    std::ofstream os(File::GetPath(filename), std::ios::binary);
    cereal::PortableBinaryOutputArchive archive(os);
    archive(data);

    return true;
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
    // TODO: Use some sort of compression (research needs to be done)

    std::ofstream os(File::GetPath(filename), std::ios::binary);
    cereal::PortableBinaryOutputArchive archive(os);
    archive(data);

    return true;
}