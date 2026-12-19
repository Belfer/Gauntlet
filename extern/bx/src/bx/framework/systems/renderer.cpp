#include "bx/framework/systems/renderer.hpp"

#include "bx/framework/components/transform.hpp"
#include "bx/framework/components/camera.hpp"
#include "bx/framework/components/mesh_filter.hpp"
#include "bx/framework/components/mesh_renderer.hpp"
#include "bx/framework/components/animator.hpp"
#include "bx/framework/components/light.hpp"

#include <bx/engine/core/file.hpp>
#include <bx/engine/core/data.hpp>
#include <bx/engine/core/profiler.hpp>
#include <bx/engine/core/resource.hpp>
#include <bx/engine/core/time.hpp>
#include <bx/engine/containers/tree.hpp>
#include <bx/engine/modules/graphics.hpp>
#include <bx/engine/modules/window.hpp>

#include <algorithm>
#include <cmath>

struct ViewData
{
    Vec3 position = Vec3(0, 0, 0);
    Mat4 viewMtx = Mat4::Identity();
    Mat4 projMtx = Mat4::Identity();
    Mat4 viewProjMtx = Mat4::Identity();
};

// GPU layouts below are std140 and must match the shader blocks of the same name.

struct ConstantData
{
    Mat4 viewMtx = Mat4::Identity();
    Mat4 projMtx = Mat4::Identity();
    Mat4 viewProjMtx = Mat4::Identity();
    Vec4 frame = Vec4(0, 0, 0, 0); // x: time (s), y: viewport width, z: viewport height
};

// Must match NUM_LIGHTS in the lit shaders.
static constexpr SizeType MAX_LIGHTS = 32;

// Torch shadows: the lights nearest the camera each render a cube of depth
// (six 90 degree faces) into one atlas. Row = light slot, column = cube face.
static constexpr u32 SHADOW_CASTERS = 4;
static constexpr u32 SHADOW_FACE_SIZE = 512;
static constexpr f32 SHADOW_FAR = 20.0f;      // light range covered by the shadow map
static constexpr f32 SHADOW_CULL_RADIUS = 4.0f; // conservative bounds for one mesh

struct ShadowFace
{
    Vec3 dir;
    Vec3 up;
};

// Standard cube-map face order: +X, -X, +Y, -Y, +Z, -Z (shaders rely on it).
static const ShadowFace SHADOW_FACES[6] =
{
    { Vec3( 1, 0, 0), Vec3(0, -1, 0) },
    { Vec3(-1, 0, 0), Vec3(0, -1, 0) },
    { Vec3( 0, 1, 0), Vec3(0, 0, 1) },
    { Vec3( 0,-1, 0), Vec3(0, 0, -1) },
    { Vec3( 0, 0, 1), Vec3(0, -1, 0) },
    { Vec3( 0, 0,-1), Vec3(0, -1, 0) },
};

struct ShadowPassData
{
    Mat4 viewProjMtx = Mat4::Identity();
    Vec4 light = Vec4(0, 0, 0, 1); // xyz: light position, w: far distance
};

struct ShadowData
{
    Mat4 faceMtx[SHADOW_CASTERS * 6];
    Vec4 params = Vec4(0, 0, 0, 0); // x: far distance, y/z: atlas texel size
};

static const char* SHADOW_VERTEX_SRC = R"(
layout (location = 0) in vec3 Position;
layout (location = 5) in ivec4 Bones;
layout (location = 6) in vec4 Weights;

layout (std140) uniform ShadowPassBuffer
{
    mat4 ShadowViewProj;
    vec4 ShadowLight;
};

layout (std140) uniform ModelBuffer
{
    mat4 WorldMtx;
    mat4 MeshMtx;
    ivec4 LightIndices;
};

#ifdef SKINNED
layout (std140) uniform Animation
{
    mat4 BoneMtx[100];
};
#endif

out vec3 Frag_Position;

void main()
{
    mat4 modelMtx = WorldMtx * MeshMtx;
#ifdef SKINNED
    mat4 boneMtx = mat4(0);
    for (int i = 0; i < 4; i++)
    {
        if (Bones[i] >= 0 && Bones[i] < 100)
            boneMtx += Weights[i] * BoneMtx[Bones[i]];
    }
    modelMtx = WorldMtx * boneMtx * MeshMtx;
#endif
    vec4 worldPos = modelMtx * vec4(Position, 1.0);
    Frag_Position = worldPos.xyz;
    gl_Position = ShadowViewProj * worldPos;
}
)";

static const char* SHADOW_PIXEL_SRC = R"(
layout (std140) uniform ShadowPassBuffer
{
    mat4 ShadowViewProj;
    vec4 ShadowLight;
};

in vec3 Frag_Position;

void main()
{
    // Linear distance to the light keeps the depth bias uniform over the range.
    gl_FragDepth = length(Frag_Position - ShadowLight.xyz) / ShadowLight.w;
}
)";

// Background colour, kept in step with FOG_COLOR in the lit shaders so distant
// geometry fades into it.
static const f32 CLEAR_COLOR[] = { 0.11f, 0.10f, 0.12f, 1.0f };

struct LightData
{
    u32 type = 0;
    f32 intensity = 1.0f;

    i32 shadowMapIndex = -1;
    u32 cascadeCount = 0;
    
    Vec3 position = Vec3(0, 0, 0);
    f32 constant = 1.0f;

    Vec3 direction = Vec3(0, 0, 0);
    f32 linear_cutoff = 0.1f;

    Vec3 color = Vec3(1, 1, 1);
    f32 quadratic_outerCutoff = 0.01f;
};

struct ModelData
{
    Mat4 worldMtx = Mat4::Identity();
    Mat4 meshMtx = Mat4::Identity();
    Vec4i lightIndices = Vec4i(-1, -1, -1, -1);
    Vec4 params = Vec4(1, 0, 0, 0); // x: receives shadows
};

struct DrawCommandData
{
    ModelData model;

    GraphicsHandle vbuffers = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle ibuffer = INVALID_GRAPHICS_HANDLE;
    u32 numIndices = 0;

    GraphicsHandle pipeline = INVALID_GRAPHICS_HANDLE;

    GraphicsHandle matResources = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle animResources = INVALID_GRAPHICS_HANDLE;

    bool castShadows = true;
    bool visible = true; // false for shadow-only renderers
};

class Renderer::Impl
{
public:
    GraphicsHandle constantBuffer = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle modelBuffer = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle lightBuffer = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowBuffer = INVALID_GRAPHICS_HANDLE;

    GraphicsHandle resources = INVALID_GRAPHICS_HANDLE;

    // Shadow pass
    GraphicsHandle shadowMap = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowPassBuffer = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowResources = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowShaders[3] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
    GraphicsHandle shadowPipeline = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowSkinnedPipeline = INVALID_GRAPHICS_HANDLE;

    List<ViewData> views;
    List<LightData> lights;
    List<DrawCommandData> drawCmds;
};

static GraphicsHandle CreateUniformBuffer()
{
    BufferInfo info;
    info.type = BufferType::UNIFORM_BUFFER;
    info.usage = BufferUsage::DYNAMIC;
    info.access = BufferAccess::WRITE;
    return Graphics::CreateBuffer(info);
}

static GraphicsHandle CreateShadowPipeline(GraphicsHandle vertShader, GraphicsHandle pixelShader)
{
    // Same vertex layout as Material pipelines; only position and skinning are read.
    LayoutElement layoutElems[] =
    {
        LayoutElement { 0, 0, 3, GraphicsValueType::FLOAT32, false, 0, 0 },
        LayoutElement { 1, 0, 4, GraphicsValueType::FLOAT32, false, 0, 0 },
        LayoutElement { 2, 0, 3, GraphicsValueType::FLOAT32, false, 0, 0 },
        LayoutElement { 3, 0, 3, GraphicsValueType::FLOAT32, false, 0, 0 },
        LayoutElement { 4, 0, 2, GraphicsValueType::FLOAT32, false, 0, 0 },
        LayoutElement { 5, 0, 4, GraphicsValueType::INT32, false, 0, 0 },
        LayoutElement { 6, 0, 4, GraphicsValueType::FLOAT32, false, 0, 0 }
    };

    PipelineInfo info;
    info.numRenderTargets = 0;
    info.depthStencilFormat = TextureFormat::D32_FLOAT;
    info.topology = PipelineTopology::TRIANGLES;
    info.faceCull = PipelineFaceCull::NONE; // thin, single-sided walls must still block light
    info.depthEnable = true;
    info.layoutElements = layoutElems;
    info.numElements = 7;
    info.vertShader = vertShader;
    info.pixelShader = pixelShader;
    return Graphics::CreatePipeline(info);
}

void Renderer::Initialize()
{
    m_impl = new Renderer::Impl();

    m_impl->constantBuffer = CreateUniformBuffer();
    m_impl->modelBuffer = CreateUniformBuffer();
    m_impl->lightBuffer = CreateUniformBuffer();
    m_impl->shadowBuffer = CreateUniformBuffer();
    m_impl->shadowPassBuffer = CreateUniformBuffer();

    // Shadow atlas
    {
        TextureInfo info;
        info.format = TextureFormat::D32_FLOAT;
        info.width = SHADOW_FACE_SIZE * 6;
        info.height = SHADOW_FACE_SIZE * SHADOW_CASTERS;
        info.flags = TextureFlags::SHADER_RESOURCE | TextureFlags::DEPTH_STENCIL;
        m_impl->shadowMap = Graphics::CreateTexture(info);
    }

    // Shadow shaders and pipelines (static and skinned)
    {
        const String skinnedSrc = String("#define SKINNED\n") + SHADOW_VERTEX_SRC;

        ShaderInfo info;
        info.shaderType = ShaderType::VERTEX;
        info.source = SHADOW_VERTEX_SRC;
        m_impl->shadowShaders[0] = Graphics::CreateShader(info);

        info.source = skinnedSrc.c_str();
        m_impl->shadowShaders[1] = Graphics::CreateShader(info);

        info.shaderType = ShaderType::PIXEL;
        info.source = SHADOW_PIXEL_SRC;
        m_impl->shadowShaders[2] = Graphics::CreateShader(info);

        m_impl->shadowPipeline = CreateShadowPipeline(m_impl->shadowShaders[0], m_impl->shadowShaders[2]);
        m_impl->shadowSkinnedPipeline = CreateShadowPipeline(m_impl->shadowShaders[1], m_impl->shadowShaders[2]);
    }

    // Resources shared by every lit draw
    {
        ResourceBindingElement resourceElems[] =
        {
            ResourceBindingElement { ShaderType::VERTEX, "ConstantBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::VERTEX, "ModelBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::PIXEL, "LightBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::PIXEL, "ShadowBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::PIXEL, "ShadowMap", 1, ResourceBindingType::TEXTURE, ResourceBindingAccess::STATIC }
        };

        ResourceBindingInfo resourceBindingInfo;
        resourceBindingInfo.resources = resourceElems;
        resourceBindingInfo.numResources = 5;
        m_impl->resources = Graphics::CreateResourceBinding(resourceBindingInfo);

        Graphics::BindResource(m_impl->resources, "ConstantBuffer", m_impl->constantBuffer);
        Graphics::BindResource(m_impl->resources, "ModelBuffer", m_impl->modelBuffer);
        Graphics::BindResource(m_impl->resources, "LightBuffer", m_impl->lightBuffer);
        Graphics::BindResource(m_impl->resources, "ShadowBuffer", m_impl->shadowBuffer);
        Graphics::BindResource(m_impl->resources, "ShadowMap", m_impl->shadowMap);
    }

    // Resources for the shadow pass
    {
        ResourceBindingElement resourceElems[] =
        {
            ResourceBindingElement { ShaderType::VERTEX, "ShadowPassBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::VERTEX, "ModelBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC }
        };

        ResourceBindingInfo resourceBindingInfo;
        resourceBindingInfo.resources = resourceElems;
        resourceBindingInfo.numResources = 2;
        m_impl->shadowResources = Graphics::CreateResourceBinding(resourceBindingInfo);

        Graphics::BindResource(m_impl->shadowResources, "ShadowPassBuffer", m_impl->shadowPassBuffer);
        Graphics::BindResource(m_impl->shadowResources, "ModelBuffer", m_impl->modelBuffer);
    }
}

void Renderer::Shutdown()
{
    Graphics::DestroyBuffer(m_impl->constantBuffer);
    Graphics::DestroyBuffer(m_impl->modelBuffer);
    Graphics::DestroyBuffer(m_impl->lightBuffer);
    Graphics::DestroyBuffer(m_impl->shadowBuffer);
    Graphics::DestroyBuffer(m_impl->shadowPassBuffer);

    Graphics::DestroyPipeline(m_impl->shadowPipeline);
    Graphics::DestroyPipeline(m_impl->shadowSkinnedPipeline);
    for (GraphicsHandle shader : m_impl->shadowShaders)
        Graphics::DestroyShader(shader);
    Graphics::DestroyTexture(m_impl->shadowMap);

    Graphics::DestroyResourceBinding(m_impl->resources);
    Graphics::DestroyResourceBinding(m_impl->shadowResources);

    delete m_impl;
    m_impl = nullptr;
}

Vec4i Renderer::GetLightIndices(const Vec3& pos)
{
    // Pick the four lights that contribute most at this position, so large
    // scenes with many torches still light each object from the nearest ones.
    struct Candidate { i32 index; f32 weight; };
    Candidate best[4] = { { -1, 0.0f }, { -1, 0.0f }, { -1, 0.0f }, { -1, 0.0f } };

    for (SizeType i = 0; i < m_impl->lights.size(); ++i)
    {
        const LightData& light = m_impl->lights[i];
        Vec3 delta = light.position - pos;
        const f32 dist = std::sqrt(delta.SqrMagnitude());
        const f32 atten = light.constant + light.linear_cutoff * dist + light.quadratic_outerCutoff * dist * dist;
        const f32 weight = light.intensity / Math::Max(atten, 0.0001f);

        for (i32 slot = 0; slot < 4; ++slot)
        {
            if (best[slot].index == -1 || weight > best[slot].weight)
            {
                for (i32 j = 3; j > slot; --j)
                    best[j] = best[j - 1];
                best[slot] = { static_cast<i32>(i), weight };
                break;
            }
        }
    }

    return Vec4i(best[0].index, best[1].index, best[2].index, best[3].index);
}

void Renderer::UpdateAnimators()
{
    EntityManager::ForEach<Animator>(
        [&](Entity entity, Animator& anim)
        {
            anim.Update();
        });
}

void Renderer::UpdateCameras()
{
    m_impl->views.clear();

    EntityManager::ForEach<Transform, Camera>(
        [&](Entity entity, const Transform& trx, Camera& cam)
        {
            i32 width, height;
            Window::GetSize(&width, &height);
            cam.SetAspect((f32)width / (height == 0 ? 1.0f : (f32)height));

            Vec3 fwd = trx.GetRotation() * Vec3::Forward();
            cam.SetView(Mat4::LookAt(trx.GetPosition(), trx.GetPosition() + fwd, Vec3(0, 1, 0)));
            cam.Update();

            ViewData view;
            view.position = trx.GetPosition();
            view.viewMtx = cam.GetView();
            view.projMtx = cam.GetProjection();
            view.viewProjMtx = cam.GetViewProjection();
            m_impl->views.emplace_back(view);
        });
}

void Renderer::UpdateLights()
{
    m_impl->lights.clear();

    EntityManager::ForEach<Transform, Light>(
        [&](Entity entity, const Transform& trx, const Light& l)
        {
            LightData light;
            light.position = trx.GetPosition();
            light.intensity = l.GetIntensity();
            light.constant = l.GetConstant();
            light.linear_cutoff = l.GetLinear();
            light.quadratic_outerCutoff = l.GetQuadratic();
            light.color = l.GetColor();
            if (m_impl->lights.size() < MAX_LIGHTS)
                m_impl->lights.emplace_back(light);
        });

    BufferData bufferData;
    bufferData.dataSize = sizeof(LightData) * m_impl->lights.size();
    bufferData.pData = m_impl->lights.data();
    Graphics::UpdateBuffer(m_impl->lightBuffer, bufferData);
}

void Renderer::Update()
{
    UpdateAnimators();
    UpdateCameras();
    UpdateLights();
}

void Renderer::CollectDrawCommands()
{
    m_impl->drawCmds.clear();

    EntityManager::ForEach<Transform, MeshFilter, MeshRenderer>(
        [&](Entity entity, const Transform& trx, const MeshFilter& mf, const MeshRenderer& mr)
        {
            if (mr.GetMaterialCount() == 0)
                return;

            GraphicsHandle animResources = INVALID_GRAPHICS_HANDLE;
            if (entity.HasComponent<Animator>())
                animResources = entity.GetComponent<Animator>().GetResources();

            for (const auto& material : mr.GetMaterials())
            {
                if (!material)
                    continue;

                const auto& materialData = material.GetData();
                GraphicsHandle resources = materialData.GetResources();
                for (const auto& entry : materialData.GetTextures())
                {
                    GraphicsHandle texture = entry.second ? entry.second->GetTexture() : INVALID_GRAPHICS_HANDLE;
                    Graphics::BindResource(resources, entry.first.c_str(), texture);
                }
            }

            const ShadowCastingMode shadowMode = mr.GetShadowCastingMode();
            const Vec4i lightIndices = GetLightIndices(trx.GetPosition());

            SizeType index = 0;
            for (const auto& mesh : mf.GetMeshes())
            {
                // Meshes reuse the materials in order when there are fewer materials than meshes.
                const auto& material = mr.GetMaterial(index++ % mr.GetMaterialCount());
                if (!mesh || !material)
                    continue;

                const auto& meshData = mesh.GetData();
                const auto& materialData = material.GetData();

                DrawCommandData cmd;
                cmd.model.meshMtx = meshData.GetMatrix();
                cmd.model.worldMtx = trx.GetMatrix();
                cmd.model.lightIndices = lightIndices;
                cmd.model.params = Vec4(mr.GetReceiveShadows() ? 1.0f : 0.0f, 0, 0, 0);

                cmd.vbuffers = meshData.GetVertexBuffers();
                cmd.ibuffer = meshData.GetIndexBuffer();
                cmd.numIndices = static_cast<u32>(meshData.GetTriangles().size());
                cmd.pipeline = materialData.GetPipeline();
                cmd.matResources = materialData.GetResources();
                cmd.animResources = animResources;

                cmd.castShadows = shadowMode != ShadowCastingMode::OFF;
                cmd.visible = shadowMode != ShadowCastingMode::SHADOWS_ONLY;

                m_impl->drawCmds.emplace_back(cmd);
            }
        });
}

void Renderer::DrawCommand(const GraphicsHandle pipeline, u32 numResourceBindings, const GraphicsHandle* pResourcesBindings, u32 numBuffers, const GraphicsHandle* pBuffers, const u64* offset, const GraphicsHandle indexBuffer, u32 count)
{
    Graphics::SetPipeline(pipeline);

    for (u32 i = 0; i < numResourceBindings; ++i)
    {
        auto resourceBinding = pResourcesBindings[i];
        if (resourceBinding != INVALID_GRAPHICS_HANDLE)
            Graphics::CommitResources(pipeline, resourceBinding);
    }

    Graphics::SetVertexBuffers(0, numBuffers, pBuffers, offset);
    Graphics::SetIndexBuffer(indexBuffer, 0);

    DrawIndexedAttribs attribs;
    attribs.indexType = GraphicsValueType::UINT32;
    attribs.numIndices = count;
    Graphics::DrawIndexed(attribs);
}

void Renderer::DrawCommands()
{
    for (const auto& cmd : m_impl->drawCmds)
    {
        if (!cmd.visible)
            continue;

        BufferData bufferData;
        bufferData.dataSize = sizeof(ModelData);
        bufferData.pData = &cmd.model;
        Graphics::UpdateBuffer(m_impl->modelBuffer, bufferData);

        GraphicsHandle resourceBindings[]
        {
            m_impl->resources,
            cmd.matResources,
            cmd.animResources
        };

        const u64 offset = 0;
        GraphicsHandle pBuffs[] = { cmd.vbuffers };

        DrawCommand(cmd.pipeline, 3, resourceBindings, 1, pBuffs, &offset, cmd.ibuffer, cmd.numIndices);
    }
}

// Rough visibility test of a bounding sphere against one 90 degree cube face.
static bool InShadowFace(const Vec3& toObject, const ShadowFace& face, f32 radius)
{
    const Vec3 right = Vec3::Cross(face.dir, face.up);
    const f32 along = Vec3::Dot(toObject, face.dir);
    if (along < -radius)
        return false;

    const f32 reach = along + radius * 1.4143f;
    return std::abs(Vec3::Dot(toObject, right)) <= reach
        && std::abs(Vec3::Dot(toObject, face.up)) <= reach;
}

void Renderer::RenderShadows(const Vec3& viewPos)
{
    auto& lights = m_impl->lights;

    // Pick the lights closest to the viewer as shadow casters.
    List<std::pair<f32, i32>> byDistance;
    for (SizeType i = 0; i < lights.size(); ++i)
    {
        lights[i].shadowMapIndex = -1;
        const Vec3 delta = lights[i].position - viewPos;
        byDistance.emplace_back(Vec3::Dot(delta, delta), static_cast<i32>(i));
    }
    std::sort(byDistance.begin(), byDistance.end());

    const u32 numCasters = static_cast<u32>(Math::Min<SizeType>(byDistance.size(), SHADOW_CASTERS));
    const Mat4 faceProj = Mat4::Perspective(90.0f, 1.0f, 0.05f, SHADOW_FAR);

    ShadowData shadowData;
    shadowData.params = Vec4(SHADOW_FAR, 1.0f / (SHADOW_FACE_SIZE * 6), 1.0f / (SHADOW_FACE_SIZE * SHADOW_CASTERS), 0.0f);

    for (u32 slot = 0; slot < numCasters; ++slot)
    {
        LightData& light = lights[byDistance[slot].second];
        light.shadowMapIndex = static_cast<i32>(slot);
        for (u32 face = 0; face < 6; ++face)
        {
            const Mat4 view = Mat4::LookAt(light.position, light.position + SHADOW_FACES[face].dir, SHADOW_FACES[face].up);
            shadowData.faceMtx[slot * 6 + face] = faceProj * view;
        }
    }

    Graphics::UpdateBuffer(m_impl->lightBuffer, BufferData(lights.data(), static_cast<u32>(sizeof(LightData) * lights.size())));
    Graphics::UpdateBuffer(m_impl->shadowBuffer, BufferData(&shadowData, sizeof(ShadowData)));

    Graphics::SetRenderTarget(m_impl->shadowMap, INVALID_GRAPHICS_HANDLE);
    Graphics::ClearDepthStencil(m_impl->shadowMap, GraphicsClearFlags::DEPTH, 1.0f, 0);

    for (u32 slot = 0; slot < numCasters; ++slot)
    {
        const LightData& light = lights[byDistance[slot].second];

        for (u32 face = 0; face < 6; ++face)
        {
            const f32 viewport[] = { (f32)(face * SHADOW_FACE_SIZE), (f32)(slot * SHADOW_FACE_SIZE), (f32)SHADOW_FACE_SIZE, (f32)SHADOW_FACE_SIZE };
            Graphics::SetViewport(viewport);

            ShadowPassData pass;
            pass.viewProjMtx = shadowData.faceMtx[slot * 6 + face];
            pass.light = Vec4(light.position.x, light.position.y, light.position.z, SHADOW_FAR);
            Graphics::UpdateBuffer(m_impl->shadowPassBuffer, BufferData(&pass, sizeof(ShadowPassData)));

            for (const auto& cmd : m_impl->drawCmds)
            {
                if (!cmd.castShadows)
                    continue;

                const f32* m = cmd.model.worldMtx.data;
                const Vec3 toObject = Vec3(m[12], m[13], m[14]) - light.position;
                if (Vec3::Dot(toObject, toObject) > (SHADOW_FAR + SHADOW_CULL_RADIUS) * (SHADOW_FAR + SHADOW_CULL_RADIUS))
                    continue;
                if (!InShadowFace(toObject, SHADOW_FACES[face], SHADOW_CULL_RADIUS))
                    continue;

                Graphics::UpdateBuffer(m_impl->modelBuffer, BufferData(&cmd.model, sizeof(ModelData)));

                const bool skinned = cmd.animResources != INVALID_GRAPHICS_HANDLE;
                const GraphicsHandle resourceBindings[] = { m_impl->shadowResources, cmd.animResources };
                const u64 offset = 0;
                DrawCommand(skinned ? m_impl->shadowSkinnedPipeline : m_impl->shadowPipeline,
                    skinned ? 2 : 1, resourceBindings, 1, &cmd.vbuffers, &offset, cmd.ibuffer, cmd.numIndices);
            }
        }
    }
}

const f32* Renderer::GetClearColor()
{
    return CLEAR_COLOR;
}

void Renderer::BindConstants(const Mat4& viewMtx, const Mat4& projMtx, const Mat4& viewProjMtx, f32 viewportWidth, f32 viewportHeight)
{
    ConstantData constants;
    constants.viewMtx = viewMtx;
    constants.projMtx = projMtx;
    constants.viewProjMtx = viewProjMtx;
    constants.frame = Vec4(Time::GetTime(), viewportWidth, viewportHeight, 0.0f);

    BufferData bufferData;
    bufferData.dataSize = sizeof(ConstantData);
    bufferData.pData = &constants;
    Graphics::UpdateBuffer(m_impl->constantBuffer, bufferData);
}

void Renderer::Render()
{
    CollectDrawCommands();
    Graphics::UpdateDebugLines();

    i32 w, h;
    Window::GetSize(&w, &h);
    for (const auto& view : m_impl->views)
    {
        RenderShadows(view.position);

        GraphicsHandle renderTarget = Graphics::GetCurrentBackBufferRT();
        GraphicsHandle depthStencil = Graphics::GetDepthBuffer();
        Graphics::SetRenderTarget(renderTarget, depthStencil);

        const f32 viewport[] = { 0.0f, 0.0f, (f32)w, (f32)h };
        Graphics::SetViewport(viewport);

        Graphics::ClearRenderTarget(renderTarget, CLEAR_COLOR);
        Graphics::ClearDepthStencil(depthStencil, GraphicsClearFlags::DEPTH, 1.0f, 0);
        
        BindConstants(view.viewMtx, view.projMtx, view.viewProjMtx, (f32)w, (f32)h);
        DrawCommands();

        Graphics::DrawDebugLines(view.viewProjMtx);
    }
}