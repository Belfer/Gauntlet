#include "gauntlet/framework/resources/material.hpp"
#include "gauntlet/framework/resources/material.serial.hpp"

#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>

GraphicsHandle Material::GetDefaultTexture(bool white)
{
    static GraphicsHandle s_textures[2] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
    GraphicsHandle& handle = s_textures[white ? 1 : 0];
    if (handle == INVALID_GRAPHICS_HANDLE)
    {
        const u8 pixel[4] = { white ? (u8)255 : (u8)0, white ? (u8)255 : (u8)0, white ? (u8)255 : (u8)0, 255 };
        TextureInfo info;
        info.width = 1;
        info.height = 1;
        info.format = TextureFormat::RGBA8_UNORM;
        info.flags = TextureFlags::SHADER_RESOURCE;
        handle = Graphics::CreateTexture(info, BufferData(pixel, sizeof(pixel)));
    }
    return handle;
}

Vec4 Material::GetValue(const String& name) const
{
    auto it = m_values.find(name);
    if (it != m_values.end())
        return it->second;
    if (m_shader)
    {
        if (const auto* prop = m_shader.GetData().FindProperty(name))
            return prop->value;
    }
    return Vec4(0, 0, 0, 0);
}

void Material::Pack(Vec4* params, const HashMap<String, Vec4>* overrides) const
{
    for (u32 i = 0; i < MAX_MATERIAL_PARAMS; i++)
        params[i] = Vec4(0, 0, 0, 0);
    if (!m_shader)
        return;

    for (const auto& prop : m_shader.GetData().GetProperties())
    {
        if (prop.type == ShaderPropertyType::TEXTURE)
            continue;

        Vec4 value = prop.value;
        auto it = m_values.find(prop.name);
        if (it != m_values.end())
            value = it->second;
        if (overrides)
        {
            auto ov = overrides->find(prop.name);
            if (ov != overrides->end())
                value = ov->second;
        }
        params[prop.slot] = value;
    }
}

void Material::BindTextures() const
{
    if (!m_shader || m_resources == INVALID_GRAPHICS_HANDLE)
        return;

    for (const auto& prop : m_shader.GetData().GetProperties())
    {
        if (prop.type != ShaderPropertyType::TEXTURE)
            continue;

        GraphicsHandle texture = INVALID_GRAPHICS_HANDLE;
        auto it = m_textures.find(prop.name);
        if (it != m_textures.end() && it->second)
            texture = it->second->GetTexture();
        if (texture == INVALID_GRAPHICS_HANDLE)
            texture = GetDefaultTexture(prop.value.x > 0.5f);
        Graphics::BindResource(m_resources, prop.name.c_str(), texture);
    }
}

GraphicsHandle Material::GetBlitPipeline() const
{
    if (m_blitPipeline != INVALID_GRAPHICS_HANDLE || !m_shader)
        return m_blitPipeline;

    const auto& shaderData = m_shader.GetData();
    if (shaderData.GetVertex() == INVALID_GRAPHICS_HANDLE || shaderData.GetPixel() == INVALID_GRAPHICS_HANDLE)
        return INVALID_GRAPHICS_HANDLE;

    PipelineInfo pipelineInfo;
    pipelineInfo.numRenderTargets = 1;
    pipelineInfo.renderTargetFormats[0] = Graphics::GetColorBufferFormat();
    pipelineInfo.topology = PipelineTopology::TRIANGLES;
    pipelineInfo.faceCull = PipelineFaceCull::NONE;
    pipelineInfo.depthEnable = false;
    pipelineInfo.depthWrite = false;
    pipelineInfo.blendEnable = shaderData.IsBlended();
    pipelineInfo.blend = shaderData.GetBlend();
    pipelineInfo.numElements = 0;
    pipelineInfo.vertShader = shaderData.GetVertex();
    pipelineInfo.pixelShader = shaderData.GetPixel();
    m_blitPipeline = Graphics::CreatePipeline(pipelineInfo);
    return m_blitPipeline;
}

GraphicsHandle Material::GetSkyPipeline() const
{
    if (m_skyPipeline != INVALID_GRAPHICS_HANDLE || !m_shader)
        return m_skyPipeline;

    const auto& shaderData = m_shader.GetData();
    if (shaderData.GetVertex() == INVALID_GRAPHICS_HANDLE || shaderData.GetPixel() == INVALID_GRAPHICS_HANDLE)
        return INVALID_GRAPHICS_HANDLE;

    PipelineInfo pipelineInfo;
    pipelineInfo.numRenderTargets = 1;
    pipelineInfo.renderTargetFormats[0] = Graphics::GetColorBufferFormat();
    pipelineInfo.depthStencilFormat = Graphics::GetDepthBufferFormat();
    pipelineInfo.topology = PipelineTopology::TRIANGLES;
    pipelineInfo.faceCull = PipelineFaceCull::NONE;
    pipelineInfo.depthEnable = true;
    pipelineInfo.depthWrite = false;
    pipelineInfo.blendEnable = shaderData.IsBlended();
    pipelineInfo.blend = shaderData.GetBlend();
    pipelineInfo.numElements = 0;
    pipelineInfo.vertShader = shaderData.GetVertex();
    pipelineInfo.pixelShader = shaderData.GetPixel();
    m_skyPipeline = Graphics::CreatePipeline(pipelineInfo);
    return m_skyPipeline;
}

// The vertex layout of every mesh (Mesh's vertex buffer).
static const LayoutElement MESH_LAYOUT[] =
{
    LayoutElement { 0, 0, 3, GraphicsValueType::FLOAT32, false, 0, 0 },
    LayoutElement { 1, 0, 4, GraphicsValueType::FLOAT32, false, 0, 0 },
    LayoutElement { 2, 0, 3, GraphicsValueType::FLOAT32, false, 0, 0 },
    LayoutElement { 3, 0, 3, GraphicsValueType::FLOAT32, false, 0, 0 },
    LayoutElement { 4, 0, 2, GraphicsValueType::FLOAT32, false, 0, 0 },
    LayoutElement { 5, 0, 4, GraphicsValueType::INT32, false, 0, 0 },
    LayoutElement { 6, 0, 4, GraphicsValueType::FLOAT32, false, 0, 0 }
};

static PipelineInfo MeshPipelineInfo(const Shader& shaderData)
{
    PipelineInfo pipelineInfo;
    pipelineInfo.numRenderTargets = 1;
    pipelineInfo.renderTargetFormats[0] = Graphics::GetColorBufferFormat();
    pipelineInfo.depthStencilFormat = Graphics::GetDepthBufferFormat();
    pipelineInfo.topology = PipelineTopology::TRIANGLES;
    pipelineInfo.faceCull = shaderData.GetCull();
    pipelineInfo.depthEnable = true;
    pipelineInfo.depthWrite = shaderData.GetDepthWrite();
    if (shaderData.IsBlended())
    {
        pipelineInfo.blendEnable = true;
        pipelineInfo.blend = shaderData.GetBlend();
    }
    pipelineInfo.layoutElements = MESH_LAYOUT;
    pipelineInfo.numElements = 7;
    pipelineInfo.vertShader = shaderData.GetVertex();
    pipelineInfo.pixelShader = shaderData.GetPixel();
    return pipelineInfo;
}

GraphicsHandle Material::GetInstancedPipeline() const
{
    if (m_instancedTried || !m_shader)
        return m_instancedPipeline;
    m_instancedTried = true;

    const auto& shaderData = m_shader.GetData();
    const GraphicsHandle vertex = shaderData.GetInstancedVertex();
    if (vertex == INVALID_GRAPHICS_HANDLE || shaderData.GetPixel() == INVALID_GRAPHICS_HANDLE)
        return INVALID_GRAPHICS_HANDLE;

    PipelineInfo pipelineInfo = MeshPipelineInfo(shaderData);
    pipelineInfo.vertShader = vertex;
    m_instancedPipeline = Graphics::CreatePipeline(pipelineInfo);
    return m_instancedPipeline;
}

void Material::BuildPipeline()
{
    if (m_instancedPipeline != INVALID_GRAPHICS_HANDLE)
        Graphics::DestroyPipeline(m_instancedPipeline);
    m_instancedPipeline = INVALID_GRAPHICS_HANDLE;
    m_instancedTried = false;

    if (m_blitPipeline != INVALID_GRAPHICS_HANDLE)
    {
        Graphics::DestroyPipeline(m_blitPipeline);
        m_blitPipeline = INVALID_GRAPHICS_HANDLE;
    }
    if (m_skyPipeline != INVALID_GRAPHICS_HANDLE)
    {
        Graphics::DestroyPipeline(m_skyPipeline);
        m_skyPipeline = INVALID_GRAPHICS_HANDLE;
    }

    if (m_pipeline != INVALID_GRAPHICS_HANDLE)
    {
        Graphics::DestroyPipeline(m_pipeline);
        m_pipeline = INVALID_GRAPHICS_HANDLE;
    }

    if (m_resources != INVALID_GRAPHICS_HANDLE)
    {
        Graphics::DestroyResourceBinding(m_resources);
        m_resources = INVALID_GRAPHICS_HANDLE;
    }

    if (!m_shader)
        return;

    const auto& shaderData = m_shader.GetData();

    // Build graphic components
    m_pipeline = Graphics::CreatePipeline(MeshPipelineInfo(shaderData));

    // One binding per texture property.
    List<ResourceBindingElement> resourceElems;
    for (const auto& prop : shaderData.GetProperties())
    {
        if (prop.type == ShaderPropertyType::TEXTURE)
            resourceElems.push_back(ResourceBindingElement { ShaderType::PIXEL, prop.name.c_str(), 1, ResourceBindingType::TEXTURE, ResourceBindingAccess::DYNAMIC });
    }

    if (!resourceElems.empty())
    {
        ResourceBindingInfo resourceBindingInfo;
        resourceBindingInfo.resources = resourceElems.data();
        resourceBindingInfo.numResources = static_cast<u32>(resourceElems.size());
        m_resources = Graphics::CreateResourceBinding(resourceBindingInfo);
        BindTextures();
    }
}

template<>
bool Resource<Material>::Save(const String& filename, const Material& data, const AssetHeader& header)
{
    // Serialize data
    std::ofstream stream(File::GetPath(filename));
    if (stream.fail())
        return false;

    cereal::JSONOutputArchive archive(stream);
    archive(cereal::make_nvp("meta", AssetHeaderNvp{ header }));
    archive(cereal::make_nvp("material", data));

    return true;
}

template<>
bool Resource<Material>::Load(const String& filename, Material& data)
{
    // Deserialize data
    InputFile streamFile = File::Open(filename, false);
    std::istream& stream = streamFile.Stream();
    if (stream.fail())
        return false;

    cereal::JSONInputArchive archive(stream);
    archive(cereal::make_nvp("material", data));

    data.BuildPipeline();
    return true;
}

void SaveMaterialInline(cereal::JSONOutputArchive& ar, const void* material)
{
    ar(cereal::make_nvp("data", *static_cast<const Material*>(material)));
}

bool LoadMaterialInline(const String& dataJson, void* material)
{
    Material& data = *static_cast<Material*>(material);
    std::istringstream stream("{\"data\": " + dataJson + "}");
    cereal::JSONInputArchive archive(stream);
    archive(cereal::make_nvp("data", data));
    data.BuildPipeline();
    return true;
}

template<>
void Resource<Material>::Unload(const Material& data)
{
    Graphics::DestroyPipeline(data.m_pipeline);
    Graphics::DestroyPipeline(data.m_blitPipeline);
    if (data.m_skyPipeline != INVALID_GRAPHICS_HANDLE)
        Graphics::DestroyPipeline(data.m_skyPipeline);
    if (data.m_instancedPipeline != INVALID_GRAPHICS_HANDLE)
        Graphics::DestroyPipeline(data.m_instancedPipeline);
    Graphics::DestroyResourceBinding(data.m_resources);
}