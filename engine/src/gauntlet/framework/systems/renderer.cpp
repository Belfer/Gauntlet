#include "gauntlet/framework/systems/renderer.hpp"

#include "gauntlet/framework/components/transform.hpp"
#include "gauntlet/framework/components/camera.hpp"
#include "gauntlet/framework/components/mesh_filter.hpp"
#include "gauntlet/framework/components/mesh_renderer.hpp"
#include "gauntlet/framework/components/animator.hpp"
#include "gauntlet/framework/components/light.hpp"
#include "gauntlet/framework/systems/particles.hpp"
#include "gauntlet/framework/systems/ui.hpp"

#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/profiler.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/core/time.hpp>
#include <gauntlet/engine/containers/tree.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/engine/modules/window.hpp>
#include <gauntlet/framework/resources/material.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <unordered_map>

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
// The pipeline picks the quality each frame (RenderContext::DrawShadows): casters used, face
// size and filtering. The atlas keeps SHADOW_CASTERS rows whatever the count, so the shaders'
// tile maths never changes; it is only remade when the face size does.
static u32 s_shadowFaceSize = 512;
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

// A light adds nothing beyond this (LIGHT_RANGE in Lighting.glsl). Each object is shaded by the
// lights that reach its bounding sphere, at most MAX_OBJECT_LIGHTS of them (packed four to an int
// in ModelData::lightIndices); as long as no more than that overlap, it looks the same as shading
// every light per pixel, without the cost.
static constexpr f32 LIGHT_RANGE = 11.0f;
static constexpr u32 MAX_OBJECT_LIGHTS = 16;
static constexpr f32 UNBOUNDED_RADIUS = 1.0e6f; // meshes without bounds: never culled

static u32 AlignUp(u32 value, u32 alignment)
{
    return (value + alignment - 1) / alignment * alignment;
}

// Planes of the view frustum (inward normals), from a column-major view-projection matrix.
static void ExtractFrustum(const Mat4& m, Vec4 planes[6])
{
    const f32* d = m.data;
    auto row = [d](int r) { return Vec4(d[r], d[4 + r], d[8 + r], d[12 + r]); };
    const Vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
    const Vec4 p[6] =
    {
        Vec4(r3.x + r0.x, r3.y + r0.y, r3.z + r0.z, r3.w + r0.w),
        Vec4(r3.x - r0.x, r3.y - r0.y, r3.z - r0.z, r3.w - r0.w),
        Vec4(r3.x + r1.x, r3.y + r1.y, r3.z + r1.z, r3.w + r1.w),
        Vec4(r3.x - r1.x, r3.y - r1.y, r3.z - r1.z, r3.w - r1.w),
        Vec4(r3.x + r2.x, r3.y + r2.y, r3.z + r2.z, r3.w + r2.w),
        Vec4(r3.x - r2.x, r3.y - r2.y, r3.z - r2.z, r3.w - r2.w),
    };
    for (int i = 0; i < 6; ++i)
    {
        const f32 len = std::sqrt(p[i].x * p[i].x + p[i].y * p[i].y + p[i].z * p[i].z);
        const f32 inv = len > 0.0f ? 1.0f / len : 0.0f;
        planes[i] = Vec4(p[i].x * inv, p[i].y * inv, p[i].z * inv, p[i].w * inv);
    }
}

static bool SphereInFrustum(const Vec4 planes[6], const Vec3& c, f32 r)
{
    for (int i = 0; i < 6; ++i)
        if (planes[i].x * c.x + planes[i].y * c.y + planes[i].z * c.z + planes[i].w < -r)
            return false;
    return true;
}

// Most static casters of one mesh drawn by one instanced shadow draw (a mat4 each: 8 KB).
static constexpr u32 SHADOW_INSTANCES = 128;

static const char* SHADOW_VERTEX_SRC = R"(
layout (location = 0) in vec3 Position;
layout (location = 5) in ivec4 Bones;
layout (location = 6) in vec4 Weights;

layout (std140) uniform ShadowPassBuffer
{
    mat4 ShadowViewProj;
    vec4 ShadowLight;
};

#ifdef INSTANCED
// Each caster's world * mesh matrix, read at gl_InstanceID.
layout (std140) uniform ShadowInstances
{
    mat4 InstanceMtx[SHADOW_INSTANCES];
};
#else
layout (std140) uniform ModelBuffer
{
    mat4 WorldMtx;
    mat4 MeshMtx;
    ivec4 LightIndices;
};
#endif

#ifdef SKINNED
layout (std140) uniform Animation
{
    mat4 BoneMtx[100];
};
#endif

out vec3 Frag_Position;

void main()
{
#ifdef INSTANCED
    mat4 modelMtx = InstanceMtx[gl_InstanceID];
#else
    mat4 modelMtx = WorldMtx * MeshMtx;
#endif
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

// Procedural night sky, seen above the roofless dungeon. Drawn after opaque geometry
// at the far plane so it only fills pixels nothing else covered.
struct SkyData
{
    Mat4 invViewProj = Mat4::Identity();
    Vec4 cameraPos = Vec4(0, 0, 0, 0); // w: time (s)
};

static const char* SKY_VERTEX_SRC = R"(
layout (std140) uniform SkyBuffer
{
    mat4 InvViewProj;
    vec4 CameraPos;
};

out vec3 Frag_Dir; // w is 1, so this interpolates linearly in screen space

void main()
{
    // One triangle that covers the screen.
    vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    gl_Position = vec4(pos, 0.99999, 1.0);

    vec4 far = InvViewProj * vec4(pos, 1.0, 1.0);
    Frag_Dir = far.xyz / far.w - CameraPos.xyz;
}
)";

static const char* SKY_PIXEL_SRC = R"(
layout (std140) uniform SkyBuffer
{
    mat4 InvViewProj;
    vec4 CameraPos;
};

in vec3 Frag_Dir;

layout (location = 0) out vec4 Out_Color;

// Matches the clear colour, so the horizon melts into the fog of distant walls.
const vec3 HORIZON = vec3(0.110, 0.100, 0.120);
const vec3 ZENITH  = vec3(0.020, 0.028, 0.070);
const vec3 MOON_DIR = normalize(vec3(-0.45, 0.55, 0.70));

float Hash(vec3 p)
{
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

void main()
{
    vec3 dir = normalize(Frag_Dir);
    float up = clamp(dir.y, 0.0, 1.0);

    vec3 color = mix(HORIZON, ZENITH, pow(up, 0.6));

    // A faint violet band low in the sky.
    color += vec3(0.05, 0.02, 0.08) * exp(-abs(dir.y - 0.12) * 9.0);

    // Stars: one candidate per cell, soft dot, slow twinkle.
    vec3 cell = floor(dir * 140.0);
    float h = Hash(cell);
    if (h > 0.985)
    {
        vec3 center = (cell + 0.5 + (vec3(Hash(cell + 1.7), Hash(cell + 3.1), Hash(cell + 5.3)) - 0.5) * 0.6) / 140.0;
        float d = length(dir - normalize(center)) * 140.0;
        float twinkle = 0.6 + 0.4 * sin(CameraPos.w * (1.0 + h * 3.0) + h * 40.0);
        color += vec3(0.85, 0.85, 1.0) * smoothstep(0.35, 0.0, d) * twinkle * smoothstep(0.0, 0.25, up);
    }

    // Moon disc and glow.
    float m = dot(dir, MOON_DIR);
    color += vec3(0.90, 0.88, 0.80) * smoothstep(0.9988, 0.9993, m);
    color += vec3(0.20, 0.22, 0.32) * pow(max(m, 0.0), 64.0) * 0.6;

    Out_Color = vec4(DisplayToHdr(color), 1.0);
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
    f32 shadowStrength = 0.0f; // 0..1, how much of its shadow a caster applies
    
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
    Vec4i lightIndices = Vec4i(-1, -1, -1, -1); // unused: kept for the shaders' buffer layout
    Vec4 params = Vec4(1, 0, 0, 0); // x: receives shadows, y: active light count
    Vec4 highlight = Vec4(0, 0, 0, 0); // rgb: colour, a: amount
};
// Instanced draws read an array of these (std140 stride: its size).
static_assert(sizeof(ModelData) == 176, "ModelData must match the shaders' ModelBuffer");

struct MaterialData
{
    Vec4 params[MAX_MATERIAL_PARAMS];
};

struct DrawCommandData
{
    ModelData model;
    MaterialData material;

    GraphicsHandle vbuffers = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle ibuffer = INVALID_GRAPHICS_HANDLE;
    u32 numIndices = 0;

    GraphicsHandle pipeline = INVALID_GRAPHICS_HANDLE;

    GraphicsHandle matResources = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle animResources = INVALID_GRAPHICS_HANDLE;

    bool castShadows = true;
    bool visible = true;  // false for shadow-only renderers
    bool blended = false; // transparent material, drawn after the sky
    u32 layers = 1;

    // The renderer's property overrides, for override materials (null: none). Draw commands
    // only live for the frame, while the renderers they point at can't change.
    const HashMap<String, Vec4>* overrides = nullptr;

    Vec3 center = Vec3(0, 0, 0); // world bounding sphere
    f32 radius = UNBOUNDED_RADIUS;
    u32 modelOffset = 0;    // where its ModelData and MaterialData are in this frame's arenas
    u32 materialOffset = 0;

    // Instancing. Draws with the same drawId (same mesh and material, no per-renderer overrides,
    // not skinned, not blended) can share one instanced draw; shadowId the same for the shadow
    // pass, where the material doesn't matter. NO_INSTANCING: drawn on its own.
    const Material* materialRes = nullptr;
    Mat4 modelMtx = Mat4::Identity(); // worldMtx * meshMtx
    u32 drawId = ~0u;
    u32 shadowId = ~0u;
};

static constexpr u32 NO_INSTANCING = ~0u;

// GAUNTLET_INSTANCING=0 draws every object on its own, as before instancing (to compare).
static bool s_instancing = true;

// What makes draws share an instanced draw: the same mesh and (in the lit passes) material.
struct InstanceKey
{
    const Material* material;
    GraphicsHandle vbuffers;
    GraphicsHandle ibuffer;
    u32 numIndices;
    bool operator==(const InstanceKey& o) const
    {
        return material == o.material && vbuffers == o.vbuffers && ibuffer == o.ibuffer && numIndices == o.numIndices;
    }
};

struct InstanceKeyHash
{
    SizeType operator()(const InstanceKey& k) const
    {
        u64 h = (u64)(uintptr_t)k.material * 0x9E3779B97F4A7C15ull;
        h ^= ((u64)k.vbuffers + 0x632BE59BD9B4E019ull + (h << 6) + (h >> 2));
        h ^= ((u64)k.ibuffer + 0x85EBCA77C2B2AE63ull + (h << 6) + (h >> 2));
        h ^= ((u64)k.numIndices + 0x27D4EB2F165667C5ull + (h << 6) + (h >> 2));
        return (SizeType)h;
    }
};

// One draw of DrawRenderers: a run of members sharing a drawId, or a single draw.
struct DrawBatch
{
    u32 first = 0;     // into Impl::members
    u32 count = 0;
    GraphicsHandle pipeline = INVALID_GRAPHICS_HANDLE; // instanced pipeline, or invalid: draw one by one
    u32 instanceOffset = 0; // the members' ModelData in the instance arena
};

// One draw of a shadow face: count casters of one mesh (instanced), or a skinned one (count 0).
struct ShadowBatch
{
    u32 cmd = 0;
    u32 count = 0;
    u32 offset = 0; // their matrices in the shadow instance arena
};

struct DrawOrder
{
    f32 key;
    u32 index;
};

class Renderer::Impl
{
public:
    GraphicsHandle constantBuffer = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle modelBuffer = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle lightBuffer = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowBuffer = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle materialBuffer = INVALID_GRAPHICS_HANDLE;

    GraphicsHandle resources = INVALID_GRAPHICS_HANDLE;

    // Shadow pass
    GraphicsHandle shadowMap = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowPassBuffer = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowResources = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowShaders[3] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
    GraphicsHandle shadowPipeline = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowSkinnedPipeline = INVALID_GRAPHICS_HANDLE;

    // Sky
    GraphicsHandle skyShaders[2] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
    GraphicsHandle skyPipeline = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle skyBuffer = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle skyResources = INVALID_GRAPHICS_HANDLE;

    List<ViewData> views;
    List<LightData> lights;
    List<u32> lightShadowIgnore; // per light, MeshRenderer layers that cast no shadow from it
    List<DrawCommandData> drawCmds;

    // Every draw's ModelData and MaterialData go up once a frame, into one buffer each; draws
    // bind their range. Override materials (an outline mask) pack theirs per call.
    GraphicsHandle modelArena = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle materialArena = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle overrideArena = INVALID_GRAPHICS_HANDLE;
    List<u8> modelStaging;
    List<u8> materialStaging;
    List<u8> overrideStaging;
    u32 modelStride = 256;
    u32 materialStride = 256;
    List<DrawOrder> order;

    // The view being drawn, for culling and sorting.
    Vec4 frustum[6];
    Vec3 viewPos = Vec3(0, 0, 0);
    bool hasFrustum = false;

    // The shadow pass in progress (BeginShadows .. EndShadows).
    ShadowData shadowData;
    GraphicsHandle passArena = INVALID_GRAPHICS_HANDLE;
    List<u8> passStaging;
    u32 passStride = 256;
    i32 slotLight[SHADOW_CASTERS] = { -1, -1, -1, -1 };
    List<u32> slotCasters[SHADOW_CASTERS]; // draws near each caster that cast shadows from it

    // Instancing: ids handed out per frame (CollectDrawCommands), the batches of the
    // DrawRenderers call in progress, and each shadow face's batches.
    std::unordered_map<InstanceKey, u32, InstanceKeyHash> instanceIds;
    u32 numInstanceIds = 0;
    GraphicsHandle instanceArena = INVALID_GRAPHICS_HANDLE;
    List<u8> instanceStaging;
    List<i32> batchOf;
    List<DrawBatch> batches;
    List<u32> memberBatch;
    List<u32> members;
    GraphicsHandle shadowInstanceShader = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowInstancedPipeline = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shadowInstanceArena = INVALID_GRAPHICS_HANDLE;
    List<u8> shadowInstanceStaging;
    List<ShadowBatch> faceBatches[SHADOW_CASTERS][6];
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
    Data::Declare<String>("Render Pipeline", "", DataTarget::GAME, "The Wren RenderPipeline class that draws each frame. Empty: the built-in forward renderer.");

    m_impl = new Renderer::Impl();

    if (const char* env = getenv("GAUNTLET_INSTANCING"))
        s_instancing = strcmp(env, "0") != 0;

    m_impl->constantBuffer = CreateUniformBuffer();
    m_impl->modelBuffer = CreateUniformBuffer();
    m_impl->lightBuffer = CreateUniformBuffer();
    m_impl->shadowBuffer = CreateUniformBuffer();
    m_impl->materialBuffer = CreateUniformBuffer();
    m_impl->shadowPassBuffer = CreateUniformBuffer();
    m_impl->modelArena = CreateUniformBuffer();
    m_impl->materialArena = CreateUniformBuffer();
    m_impl->overrideArena = CreateUniformBuffer();
    m_impl->passArena = CreateUniformBuffer();
    m_impl->instanceArena = CreateUniformBuffer();
    m_impl->shadowInstanceArena = CreateUniformBuffer();
    const u32 alignment = Graphics::GetUniformBufferAlignment();
    m_impl->modelStride = AlignUp(sizeof(ModelData), alignment);
    m_impl->materialStride = AlignUp(sizeof(MaterialData), alignment);
    m_impl->passStride = AlignUp(sizeof(ShadowPassData), alignment);
    m_impl->passStaging.resize(m_impl->passStride * SHADOW_CASTERS * 6);

    // Shadow atlas
    {
        TextureInfo info;
        info.format = TextureFormat::D32_FLOAT;
        info.width = s_shadowFaceSize * 6;
        info.height = s_shadowFaceSize * SHADOW_CASTERS;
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

        const String instancedSrc = "#define INSTANCED\n#define SHADOW_INSTANCES " + std::to_string(SHADOW_INSTANCES) + "\n" + SHADOW_VERTEX_SRC;
        info.shaderType = ShaderType::VERTEX;
        info.source = instancedSrc.c_str();
        m_impl->shadowInstanceShader = Graphics::CreateShader(info);
        if (m_impl->shadowInstanceShader != INVALID_GRAPHICS_HANDLE)
            m_impl->shadowInstancedPipeline = CreateShadowPipeline(m_impl->shadowInstanceShader, m_impl->shadowShaders[2]);
    }

    // Resources shared by every lit draw
    {
        ResourceBindingElement resourceElems[] =
        {
            ResourceBindingElement { ShaderType::VERTEX, "ConstantBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::VERTEX, "ModelBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::PIXEL, "LightBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::PIXEL, "ShadowBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::PIXEL, "ShadowMap", 1, ResourceBindingType::TEXTURE, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::PIXEL, "MaterialBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC }
        };

        ResourceBindingInfo resourceBindingInfo;
        resourceBindingInfo.resources = resourceElems;
        resourceBindingInfo.numResources = 6;
        m_impl->resources = Graphics::CreateResourceBinding(resourceBindingInfo);

        Graphics::BindResource(m_impl->resources, "ConstantBuffer", m_impl->constantBuffer);
        Graphics::BindResource(m_impl->resources, "ModelBuffer", m_impl->modelBuffer);
        Graphics::BindResource(m_impl->resources, "LightBuffer", m_impl->lightBuffer);
        Graphics::BindResource(m_impl->resources, "ShadowBuffer", m_impl->shadowBuffer);
        Graphics::BindResource(m_impl->resources, "ShadowMap", m_impl->shadowMap);
        Graphics::BindResource(m_impl->resources, "MaterialBuffer", m_impl->materialBuffer);
    }

    // Resources for the shadow pass
    {
        ResourceBindingElement resourceElems[] =
        {
            ResourceBindingElement { ShaderType::VERTEX, "ShadowPassBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::VERTEX, "ModelBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
            ResourceBindingElement { ShaderType::VERTEX, "ShadowInstances", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC }
        };

        ResourceBindingInfo resourceBindingInfo;
        resourceBindingInfo.resources = resourceElems;
        resourceBindingInfo.numResources = 3;
        m_impl->shadowResources = Graphics::CreateResourceBinding(resourceBindingInfo);

        Graphics::BindResource(m_impl->shadowResources, "ShadowPassBuffer", m_impl->shadowPassBuffer);
        Graphics::BindResource(m_impl->shadowResources, "ModelBuffer", m_impl->modelBuffer);
        Graphics::BindResource(m_impl->shadowResources, "ShadowInstances", m_impl->shadowInstanceArena);
    }

    // Sky
    {
        ShaderInfo info;
        info.shaderType = ShaderType::VERTEX;
        info.source = SKY_VERTEX_SRC;
        m_impl->skyShaders[0] = Graphics::CreateShader(info);
        info.shaderType = ShaderType::PIXEL;
        const String skyPixelSrc = String(DISPLAY_TO_HDR_GLSL) + SKY_PIXEL_SRC;
        info.source = skyPixelSrc.c_str();
        m_impl->skyShaders[1] = Graphics::CreateShader(info);

        PipelineInfo pipelineInfo;
        pipelineInfo.numRenderTargets = 1;
        pipelineInfo.renderTargetFormats[0] = Graphics::GetColorBufferFormat();
        pipelineInfo.depthStencilFormat = Graphics::GetDepthBufferFormat();
        pipelineInfo.topology = PipelineTopology::TRIANGLES;
        pipelineInfo.faceCull = PipelineFaceCull::NONE;
        pipelineInfo.depthEnable = true;
        pipelineInfo.depthWrite = false;
        pipelineInfo.vertShader = m_impl->skyShaders[0];
        pipelineInfo.pixelShader = m_impl->skyShaders[1];
        m_impl->skyPipeline = Graphics::CreatePipeline(pipelineInfo);

        m_impl->skyBuffer = CreateUniformBuffer();

        ResourceBindingElement resourceElems[] =
        {
            ResourceBindingElement { ShaderType::VERTEX, "SkyBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC }
        };
        ResourceBindingInfo resourceBindingInfo;
        resourceBindingInfo.resources = resourceElems;
        resourceBindingInfo.numResources = 1;
        m_impl->skyResources = Graphics::CreateResourceBinding(resourceBindingInfo);
        Graphics::BindResource(m_impl->skyResources, "SkyBuffer", m_impl->skyBuffer);
    }

    Particles::Initialize();
    UI::Initialize();
}

void Renderer::Shutdown()
{
    Graphics::DestroyBuffer(m_impl->constantBuffer);
    Graphics::DestroyBuffer(m_impl->modelBuffer);
    Graphics::DestroyBuffer(m_impl->lightBuffer);
    Graphics::DestroyBuffer(m_impl->shadowBuffer);
    Graphics::DestroyBuffer(m_impl->materialBuffer);
    Graphics::DestroyBuffer(m_impl->shadowPassBuffer);
    Graphics::DestroyBuffer(m_impl->modelArena);
    Graphics::DestroyBuffer(m_impl->materialArena);
    Graphics::DestroyBuffer(m_impl->overrideArena);
    Graphics::DestroyBuffer(m_impl->passArena);
    Graphics::DestroyBuffer(m_impl->instanceArena);
    Graphics::DestroyBuffer(m_impl->shadowInstanceArena);

    Graphics::DestroyPipeline(m_impl->shadowPipeline);
    Graphics::DestroyPipeline(m_impl->shadowSkinnedPipeline);
    for (GraphicsHandle shader : m_impl->shadowShaders)
        Graphics::DestroyShader(shader);
    if (m_impl->shadowInstancedPipeline != INVALID_GRAPHICS_HANDLE)
        Graphics::DestroyPipeline(m_impl->shadowInstancedPipeline);
    if (m_impl->shadowInstanceShader != INVALID_GRAPHICS_HANDLE)
        Graphics::DestroyShader(m_impl->shadowInstanceShader);
    Graphics::DestroyTexture(m_impl->shadowMap);

    Graphics::DestroyResourceBinding(m_impl->resources);
    Graphics::DestroyResourceBinding(m_impl->shadowResources);

    Graphics::DestroyPipeline(m_impl->skyPipeline);
    Graphics::DestroyShader(m_impl->skyShaders[0]);
    Graphics::DestroyShader(m_impl->skyShaders[1]);
    Graphics::DestroyBuffer(m_impl->skyBuffer);
    Graphics::DestroyResourceBinding(m_impl->skyResources);

    RenderContext::Shutdown();
    UI::Shutdown();
    Particles::Shutdown();

    delete m_impl;
    m_impl = nullptr;
}

void Renderer::UpdateAnimators()
{
    PROFILE_SCOPE("Animators", ProfileCategory::ANIMATION);
    EntityManager::ForEach<Animator>(
        [&](Entity entity, Animator& anim)
        {
            anim.Update();
        });
}

namespace
{
    struct Output
    {
        GraphicsHandle color = INVALID_GRAPHICS_HANDLE;
        GraphicsHandle depth = INVALID_GRAPHICS_HANDLE;
        i32 width = 0;
        i32 height = 0;
    };
    Output s_output;

    void GetOutputSize(i32& w, i32& h)
    {
        if (s_output.width > 0)
        {
            w = s_output.width;
            h = s_output.height;
        }
        else
            Window::GetSize(&w, &h);
    }
}

void Renderer::SetOutput(GraphicsHandle color, GraphicsHandle depth, u32 width, u32 height)
{
    s_output.color = color;
    s_output.depth = depth;
    s_output.width = (i32)Math::Max(width, 1u);
    s_output.height = (i32)Math::Max(height, 1u);
}

void Renderer::ClearOutput()
{
    s_output = Output();
}

void Renderer::UpdateCameras()
{
    PROFILE_SECTION("Cameras");
    m_impl->views.clear();

    EntityManager::ForEach<Transform, Camera>(
        [&](Entity entity, const Transform& trx, Camera& cam)
        {
            i32 width, height;
            GetOutputSize(width, height);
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
    PROFILE_SECTION("Lights");
    m_impl->lights.clear();
    m_impl->lightShadowIgnore.clear();

    EntityManager::ForEach<Transform, Light>(
        [&](Entity entity, const Transform& trx, const Light& l)
        {
            AppendLight(trx.GetPosition(), l);
        });

    UploadLights();
}

void Renderer::AppendLight(const Vec3& position, const Light& l)
{
    if (m_impl->lights.size() >= MAX_LIGHTS)
        return;
    LightData light;
    light.position = position;
    light.intensity = l.GetIntensity();
    light.constant = l.GetConstant();
    light.linear_cutoff = l.GetLinear();
    light.quadratic_outerCutoff = l.GetQuadratic();
    light.color = l.GetColor();
    m_impl->lights.emplace_back(light);
    m_impl->lightShadowIgnore.emplace_back(l.GetShadowIgnoreLayers());
}

void Renderer::UploadLights()
{
    BufferData bufferData;
    bufferData.dataSize = sizeof(LightData) * m_impl->lights.size();
    bufferData.pData = m_impl->lights.data();
    Graphics::UpdateBuffer(m_impl->lightBuffer, bufferData);
}

void Renderer::Update()
{
    PROFILE_FUNCTION_IN(ProfileCategory::RENDER);
    UpdateAnimators();
    UpdateCameras();
    UpdateLights();

    Particles::Update(Time::GetDeltaTime());
}

// Draw lists made (frames, and asset previews): materials prepare once for each.
static u64 s_drawFrame = 0;
// A renderer's materials, looked up once (null: not loaded).
static List<const Material*> s_materials;

void Renderer::CollectDrawCommands()
{
    PROFILE_SECTION("Collect Draws");
    m_impl->drawCmds.clear();

    // Materials bind their textures and pack their params once per frame, not once per renderer
    // that uses them (see Material::PrepareFrame).
    ++s_drawFrame;

    EntityManager::ForEach<Transform, MeshFilter, MeshRenderer>(
        [&](Entity entity, const Transform& trx, const MeshFilter& mf, const MeshRenderer& mr)
        {
            GraphicsHandle animResources = INVALID_GRAPHICS_HANDLE;
            if (entity.HasComponent<Animator>())
                animResources = entity.GetComponent<Animator>().GetResources();
            AppendRenderer(trx.GetMatrix(), mf, mr, animResources);
        });

    FinishDrawCommands();
}

void Renderer::BeginPreview()
{
    m_impl->drawCmds.clear();
    m_impl->lights.clear();
    m_impl->lightShadowIgnore.clear();
    ++s_drawFrame;
}

void Renderer::AddPreviewRenderer(const Mat4& worldMtx, const MeshFilter& mf, const MeshRenderer& mr, GraphicsHandle animResources)
{
    AppendRenderer(worldMtx, mf, mr, animResources);
}

void Renderer::AddPreviewLight(const Vec3& position, const Light& light)
{
    AppendLight(position, light);
}

void Renderer::EndPreview()
{
    UploadLights();
    FinishDrawCommands();
}

void Renderer::AppendRenderer(const Mat4& worldMtx, const MeshFilter& mf, const MeshRenderer& mr, GraphicsHandle animResources)
{
    auto& cmds = m_impl->drawCmds;
    if (mr.GetMaterialCount() == 0)
        return;
    const u64 frame = s_drawFrame;

    s_materials.clear();
    for (const auto& material : mr.GetMaterials())
    {
        if (!material)
        {
            s_materials.push_back(nullptr);
            continue;
        }

        const Material& materialData = material.GetData();
        materialData.PrepareFrame(frame);
        s_materials.push_back(&materialData);
    }

    const ShadowCastingMode shadowMode = mr.GetShadowCastingMode();
    const HashMap<String, Vec4>* overrides = mr.GetPropertyOverrides().empty() ? nullptr : &mr.GetPropertyOverrides();
    
    SizeType index = 0;
    for (const auto& mesh : mf.GetMeshes())
    {
        // Meshes reuse the materials in order when there are fewer materials than meshes.
        const Material* materialPtr = s_materials[index++ % s_materials.size()];
        if (!materialPtr || !mesh)
            continue;

        const auto& meshData = mesh.GetData();
        const auto& materialData = *materialPtr;

        cmds.emplace_back();
        DrawCommandData& cmd = cmds.back();
        cmd.model.meshMtx = meshData.GetMatrix();
        cmd.model.worldMtx = worldMtx;
        cmd.model.params = Vec4(mr.GetReceiveShadows() ? 1.0f : 0.0f, 0.0f, 0, 0);
        cmd.model.highlight = mr.GetHighlight();
        if (overrides)
            materialData.Pack(cmd.material.params, overrides);
        else
            memcpy(cmd.material.params, materialData.GetPackedParams(), sizeof(cmd.material.params));
        cmd.overrides = overrides;
        cmd.layers = mr.GetLayers();
        cmd.materialRes = materialPtr;

        cmd.vbuffers = meshData.GetVertexBuffers();
        cmd.ibuffer = meshData.GetIndexBuffer();
        cmd.numIndices = static_cast<u32>(meshData.GetTriangles().size());
        cmd.pipeline = materialData.GetPipeline();
        cmd.matResources = materialData.GetResources();
        cmd.animResources = animResources;

        cmd.blended = materialData.IsBlendedPrepared();
        cmd.castShadows = shadowMode != ShadowCastingMode::OFF && !cmd.blended;
        cmd.visible = shadowMode != ShadowCastingMode::SHADOWS_ONLY;

        // World bounding sphere. Skinned meshes move away from their bind pose: pad them.
        cmd.modelMtx = worldMtx * cmd.model.meshMtx;
        const f32* d = cmd.modelMtx.data;
        if (meshData.GetBoundsRadius() > 0.0f)
        {
            const Vec3& c = meshData.GetBoundsCenter();
            cmd.center = Vec3(d[0] * c.x + d[4] * c.y + d[8] * c.z + d[12],
                              d[1] * c.x + d[5] * c.y + d[9] * c.z + d[13],
                              d[2] * c.x + d[6] * c.y + d[10] * c.z + d[14]);
            const f32 sx = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            const f32 sy = d[4] * d[4] + d[5] * d[5] + d[6] * d[6];
            const f32 sz = d[8] * d[8] + d[9] * d[9] + d[10] * d[10];
            cmd.radius = meshData.GetBoundsRadius() * std::sqrt(Math::Max(sx, Math::Max(sy, sz)));
            if (animResources != INVALID_GRAPHICS_HANDLE)
                cmd.radius = cmd.radius * 1.5f + 0.5f;
        }
        else
        {
            cmd.center = Vec3(d[12], d[13], d[14]);
            cmd.radius = UNBOUNDED_RADIUS;
        }
    }
}

void Renderer::FinishDrawCommands()
{
    auto& cmds = m_impl->drawCmds;

    // Instancing ids: one per mesh and material (lit passes), one per mesh (shadows).
    auto& ids = m_impl->instanceIds;
    ids.clear();
    auto idOf = [&ids](const InstanceKey& key)
    {
        return ids.emplace(key, (u32)ids.size()).first->second;
    };
    for (auto& cmd : cmds)
    {
        if (!s_instancing || cmd.animResources != INVALID_GRAPHICS_HANDLE)
            continue;
        cmd.shadowId = idOf(InstanceKey{ nullptr, cmd.vbuffers, cmd.ibuffer, cmd.numIndices });
        if (!cmd.overrides && !cmd.blended)
            cmd.drawId = idOf(InstanceKey{ cmd.materialRes, cmd.vbuffers, cmd.ibuffer, cmd.numIndices });
    }
    m_impl->numInstanceIds = (u32)ids.size();

    // Each draw's lights: those whose range reaches its bounds, nearest first if too many.
    const auto& lights = m_impl->lights;
    for (auto& cmd : cmds)
    {
        f32 dist[MAX_OBJECT_LIGHTS];
        i32 found[MAX_OBJECT_LIGHTS];
        u32 count = 0;
        for (SizeType i = 0; i < lights.size(); ++i)
        {
            const Vec3 delta = Vec3(lights[i].position.x - cmd.center.x, lights[i].position.y - cmd.center.y, lights[i].position.z - cmd.center.z);
            const f32 d2 = Vec3::Dot(delta, delta);
            const f32 reach = LIGHT_RANGE + cmd.radius;
            if (d2 > reach * reach)
                continue;
            if (count < MAX_OBJECT_LIGHTS)
            {
                dist[count] = d2;
                found[count++] = (i32)i;
                continue;
            }
            u32 farthest = 0;
            for (u32 k = 1; k < count; ++k)
                if (dist[k] > dist[farthest])
                    farthest = k;
            if (d2 < dist[farthest])
            {
                dist[farthest] = d2;
                found[farthest] = (i32)i;
            }
        }
        i32 packed[4] = { 0, 0, 0, 0 };
        for (u32 k = 0; k < count; ++k)
            packed[k >> 2] |= found[k] << ((k & 3) * 8);
        cmd.model.lightIndices = Vec4i(packed[0], packed[1], packed[2], packed[3]);
        cmd.model.params.y = (f32)count;
    }

    // One upload each for every draw's model and material data.
    const u32 modelStride = m_impl->modelStride;
    const u32 materialStride = m_impl->materialStride;
    m_impl->modelStaging.resize((SizeType)modelStride * Math::Max<SizeType>(cmds.size(), 1));
    m_impl->materialStaging.resize((SizeType)materialStride * Math::Max<SizeType>(cmds.size(), 1));
    for (SizeType i = 0; i < cmds.size(); ++i)
    {
        cmds[i].modelOffset = (u32)i * modelStride;
        cmds[i].materialOffset = (u32)i * materialStride;
        memcpy(m_impl->modelStaging.data() + cmds[i].modelOffset, &cmds[i].model, sizeof(ModelData));
        memcpy(m_impl->materialStaging.data() + cmds[i].materialOffset, &cmds[i].material, sizeof(MaterialData));
    }
    Graphics::UpdateBuffer(m_impl->modelArena, BufferData(m_impl->modelStaging.data(), (u32)m_impl->modelStaging.size()));
    Graphics::UpdateBuffer(m_impl->materialArena, BufferData(m_impl->materialStaging.data(), (u32)m_impl->materialStaging.size()));
}

void Renderer::SetViewFrustum(const Mat4& viewProjMtx, const Vec3& viewPos)
{
    ExtractFrustum(viewProjMtx, m_impl->frustum);
    m_impl->viewPos = viewPos;
    m_impl->hasFrustum = true;
}

void Renderer::DrawCommand(const GraphicsHandle pipeline, u32 numResourceBindings, const GraphicsHandle* pResourcesBindings, u32 numBuffers, const GraphicsHandle* pBuffers, const u64* offset, const GraphicsHandle indexBuffer, u32 count, u32 instances)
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
    attribs.numInstances = instances;
    Graphics::DrawIndexed(attribs);
}

void Renderer::DrawCommands()
{
    DrawCommandList(false);
}

void Renderer::DrawCommandList(bool blended)
{
    DrawRenderers(blended ? RenderQueue::TRANSLUCENT : RenderQueue::GEOMETRY, ~0u, nullptr);
}

void Renderer::DrawRenderers(RenderQueue queue, u32 layerMask, const Material* overrideMaterial, bool ownTextures)
{
    GraphicsHandle overridePipeline = INVALID_GRAPHICS_HANDLE;
    if (overrideMaterial)
    {
        overridePipeline = overrideMaterial->GetPipeline();
        if (overridePipeline == INVALID_GRAPHICS_HANDLE)
            return;
        overrideMaterial->BindTextures();
    }

    // What the camera can see, sorted: opaque front to back (the depth test then skips hidden
    // pixels), blended back to front (so they layer correctly).
    const auto& cmds = m_impl->drawCmds;
    auto& order = m_impl->order;
    order.clear();
    const Vec3 eye = m_impl->viewPos;
    for (SizeType i = 0; i < cmds.size(); ++i)
    {
        const auto& cmd = cmds[i];
        if (!cmd.visible || (cmd.layers & layerMask) == 0)
            continue;
        if (queue == RenderQueue::GEOMETRY && cmd.blended)
            continue;
        if (queue == RenderQueue::TRANSLUCENT && !cmd.blended)
            continue;
        if (m_impl->hasFrustum && !SphereInFrustum(m_impl->frustum, cmd.center, cmd.radius))
            continue;
        const Vec3 delta = Vec3(cmd.center.x - eye.x, cmd.center.y - eye.y, cmd.center.z - eye.z);
        const f32 d2 = Vec3::Dot(delta, delta);
        order.push_back(DrawOrder{ cmd.blended ? -d2 : d2, (u32)i });
    }
    std::sort(order.begin(), order.end(), [](const DrawOrder& a, const DrawOrder& b) { return a.key < b.key; });
    if (order.empty())
        return;

    // An override material packs its parameters (with each renderer's overrides) for this call.
    GraphicsHandle materialArena = m_impl->materialArena;
    if (overrideMaterial)
    {
        const u32 stride = m_impl->materialStride;
        m_impl->overrideStaging.resize((SizeType)stride * order.size());
        MaterialData params;
        for (SizeType k = 0; k < order.size(); ++k)
        {
            overrideMaterial->Pack(params.params, cmds[order[k].index].overrides);
            memcpy(m_impl->overrideStaging.data() + k * stride, &params, sizeof(MaterialData));
        }
        Graphics::UpdateBuffer(m_impl->overrideArena, BufferData(m_impl->overrideStaging.data(), (u32)m_impl->overrideStaging.size()));
        materialArena = m_impl->overrideArena;
    }

    const GraphicsHandle resources = m_impl->resources;
    auto drawOne = [&](const DrawCommandData& cmd, SizeType k)
    {
        Graphics::BindResourceRange(resources, "ModelBuffer", m_impl->modelArena, cmd.modelOffset, sizeof(ModelData));
        Graphics::BindResourceRange(resources, "MaterialBuffer", materialArena,
            overrideMaterial ? (u32)k * m_impl->materialStride : cmd.materialOffset, sizeof(MaterialData));

        // The override's own textures go first, as defaults the renderer's material replaces.
        const bool own = overrideMaterial && ownTextures;
        GraphicsHandle resourceBindings[]
        {
            resources,
            overrideMaterial ? overrideMaterial->GetResources() : cmd.matResources,
            own ? cmd.matResources : cmd.animResources,
            cmd.animResources
        };

        const u64 offset = 0;
        GraphicsHandle pBuffs[] = { cmd.vbuffers };

        DrawCommand(overrideMaterial ? overridePipeline : cmd.pipeline, own ? 4 : 3, resourceBindings, 1, pBuffs, &offset, cmd.ibuffer, cmd.numIndices);
    };

    // Blended draws keep their back to front order, and an override material packs its
    // parameters per draw: those draw one by one.
    if (overrideMaterial || queue == RenderQueue::TRANSLUCENT)
    {
        for (SizeType k = 0; k < order.size(); ++k)
            drawOne(cmds[order[k].index], k);
    }
    else
    {
        // Draws of the same mesh and material become one instanced draw (up to MAX_DRAW_INSTANCES),
        // drawn where the nearest of them is in the front to back order. Each instance keeps its
        // own ModelData: transform, lights, shadow receiving and highlight.
        auto& batchOf = m_impl->batchOf;
        auto& batches = m_impl->batches;
        auto& memberBatch = m_impl->memberBatch;
        auto& members = m_impl->members;
        batchOf.assign(m_impl->numInstanceIds, -1);
        batches.clear();
        memberBatch.resize(order.size());
        for (SizeType k = 0; k < order.size(); ++k)
        {
            const u32 id = cmds[order[k].index].drawId;
            i32 b = id != NO_INSTANCING ? batchOf[id] : -1;
            if (b < 0 || batches[b].count >= MAX_DRAW_INSTANCES)
            {
                b = (i32)batches.size();
                batches.emplace_back();
                if (id != NO_INSTANCING)
                    batchOf[id] = b;
            }
            batches[b].count++;
            memberBatch[k] = (u32)b;
        }
        u32 first = 0;
        for (auto& batch : batches)
        {
            batch.first = first;
            first += batch.count;
            batch.count = 0;
        }
        members.resize(order.size());
        for (SizeType k = 0; k < order.size(); ++k)
        {
            DrawBatch& batch = batches[memberBatch[k]];
            members[batch.first + batch.count++] = order[k].index;
        }

        // The instances' ModelData, one upload for the call. Each batch's array starts aligned and
        // is bound whole (MAX_DRAW_INSTANCES entries), so the buffer runs on past the last one.
        const u32 alignment = Graphics::GetUniformBufferAlignment();
        const u32 arraySize = (u32)sizeof(ModelData) * MAX_DRAW_INSTANCES;
        auto& staging = m_impl->instanceStaging;
        staging.clear();
        u32 end = 0;
        for (auto& batch : batches)
        {
            if (batch.count < 2)
                continue;
            batch.pipeline = cmds[members[batch.first]].materialRes->GetInstancedPipeline();
            if (batch.pipeline == INVALID_GRAPHICS_HANDLE)
                continue;
            batch.instanceOffset = AlignUp((u32)staging.size(), alignment);
            staging.resize(batch.instanceOffset + batch.count * sizeof(ModelData));
            for (u32 m = 0; m < batch.count; ++m)
                memcpy(staging.data() + batch.instanceOffset + m * sizeof(ModelData), &cmds[members[batch.first + m]].model, sizeof(ModelData));
            end = batch.instanceOffset + arraySize;
        }
        if (end > 0)
        {
            staging.resize(Math::Max<SizeType>(staging.size(), end));
            Graphics::UpdateBuffer(m_impl->instanceArena, BufferData(staging.data(), (u32)staging.size()));
        }

        for (const auto& batch : batches)
        {
            if (batch.pipeline == INVALID_GRAPHICS_HANDLE)
            {
                for (u32 m = 0; m < batch.count; ++m)
                    drawOne(cmds[members[batch.first + m]], 0);
                continue;
            }

            const auto& cmd = cmds[members[batch.first]];
            Graphics::BindResourceRange(resources, "ModelBuffer", m_impl->instanceArena, batch.instanceOffset, arraySize);
            Graphics::BindResourceRange(resources, "MaterialBuffer", materialArena, cmd.materialOffset, sizeof(MaterialData));
            GraphicsHandle resourceBindings[] = { resources, cmd.matResources };
            const u64 offset = 0;
            GraphicsHandle pBuffs[] = { cmd.vbuffers };
            DrawCommand(batch.pipeline, 2, resourceBindings, 1, pBuffs, &offset, cmd.ibuffer, cmd.numIndices, batch.count);
        }
    }

    // Blits and others fill these buffers whole.
    Graphics::BindResource(resources, "ModelBuffer", m_impl->modelBuffer);
    Graphics::BindResource(resources, "MaterialBuffer", m_impl->materialBuffer);
}

GraphicsHandle Renderer::GetGlobalResources() const
{
    return m_impl->resources;
}

GraphicsHandle Renderer::GetMaterialBuffer() const
{
    return m_impl->materialBuffer;
}

void Renderer::DrawSky(const Vec3& cameraPos, const Mat4& viewProjMtx)
{
    SkyData sky;
    sky.invViewProj = viewProjMtx.Inverse();
    sky.cameraPos = Vec4(cameraPos.x, cameraPos.y, cameraPos.z, Time::GetTime());
    Graphics::UpdateBuffer(m_impl->skyBuffer, BufferData(&sky, sizeof(SkyData)));

    Graphics::SetPipeline(m_impl->skyPipeline);
    Graphics::CommitResources(m_impl->skyPipeline, m_impl->skyResources);
    Graphics::Draw(DrawAttribs(3));
}

void Renderer::DrawTransparent(const Mat4& viewMtx, const Mat4& viewProjMtx)
{
    DrawCommandList(true);
    Particles::Render(viewMtx, viewProjMtx);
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

void Renderer::RenderShadows(const Vec3& viewPos, u32 casters, u32 faceSize, bool soft)
{
    BeginShadows(faceSize);
    i32 lights[SHADOW_CASTERS];
    f32 strengths[SHADOW_CASTERS];
    const u32 count = FindShadowCasters(viewPos, casters, lights, strengths);
    for (u32 slot = 0; slot < count; ++slot)
    {
        SetShadowCaster(slot, lights[slot], strengths[slot]);
        for (u32 face = 0; face < 6; ++face)
            DrawShadowFace(slot, face);
    }
    EndShadows(soft);
}

void Renderer::BeginShadows(u32 faceSize)
{
    faceSize = Math::Clamp<u32>(faceSize, 128, 1024);

    // A new face size: a new atlas, bound where the old one was.
    if (faceSize != s_shadowFaceSize)
    {
        s_shadowFaceSize = faceSize;
        Graphics::DestroyTexture(m_impl->shadowMap);
        TextureInfo info;
        info.format = TextureFormat::D32_FLOAT;
        info.width = s_shadowFaceSize * 6;
        info.height = s_shadowFaceSize * SHADOW_CASTERS;
        info.flags = TextureFlags::SHADER_RESOURCE | TextureFlags::DEPTH_STENCIL;
        m_impl->shadowMap = Graphics::CreateTexture(info);
        Graphics::BindResource(m_impl->resources, "ShadowMap", m_impl->shadowMap);
    }

    for (auto& light : m_impl->lights)
    {
        light.shadowMapIndex = -1;
        light.shadowStrength = 0.0f;
    }
    for (u32 slot = 0; slot < SHADOW_CASTERS; ++slot)
    {
        m_impl->slotLight[slot] = -1;
        m_impl->slotCasters[slot].clear();
        for (auto& batches : m_impl->faceBatches[slot])
            batches.clear();
    }
    m_impl->shadowInstanceStaging.clear();

    Graphics::SetRenderTarget(m_impl->shadowMap, INVALID_GRAPHICS_HANDLE);
    Graphics::ClearDepthStencil(m_impl->shadowMap, GraphicsClearFlags::DEPTH, 1.0f, 0);
}

u32 Renderer::FindShadowCasters(const Vec3& position, u32 count, i32* outLights, f32* outStrengths) const
{
    const auto& lights = m_impl->lights;
    count = Math::Min<u32>(count, SHADOW_CASTERS);

    // The nearest count + 1 lights: the one after the last caster sets where shadows fade.
    std::pair<f32, i32> nearest[SHADOW_CASTERS + 1];
    u32 found = 0;
    for (SizeType i = 0; i < lights.size(); ++i)
    {
        const Vec3 delta = Vec3(lights[i].position.x - position.x, lights[i].position.y - position.y, lights[i].position.z - position.z);
        const std::pair<f32, i32> entry(Vec3::Dot(delta, delta), (i32)i);
        if (found < count + 1)
            nearest[found++] = entry;
        else if (entry < nearest[found - 1])
            nearest[found - 1] = entry;
        else
            continue;
        std::sort(nearest, nearest + found);
    }

    // As the viewer moves, the closest lights change. A caster's shadow fades out as it nears
    // the distance of the first light without one, so when they swap places neither has any
    // shadow to pop: no flicker while the camera moves.
    const u32 casters = Math::Min(found, count);
    const bool more = found > casters;
    const f32 nextDistance = more ? std::sqrt(nearest[casters].first) : 0.0f;
    for (u32 slot = 0; slot < casters; ++slot)
    {
        outLights[slot] = nearest[slot].second;
        if (more)
        {
            const f32 band = Math::Max(nextDistance * 0.25f, 0.5f); // fade over the last quarter
            const f32 t = Math::Clamp((nextDistance - std::sqrt(nearest[slot].first)) / band, 0.0f, 1.0f);
            outStrengths[slot] = t * t * (3.0f - 2.0f * t);
        }
        else
        {
            outStrengths[slot] = 1.0f;
        }
    }
    return casters;
}

void Renderer::SetShadowCaster(u32 slot, i32 lightIndex, f32 strength)
{
    auto& lights = m_impl->lights;
    if (slot >= SHADOW_CASTERS || lightIndex < 0 || lightIndex >= (i32)lights.size())
        return;

    LightData& light = lights[lightIndex];
    light.shadowMapIndex = (i32)slot;
    light.shadowStrength = Math::Clamp(strength, 0.0f, 1.0f);
    m_impl->slotLight[slot] = lightIndex;

    // The six face cameras, for the pass and for the lit shaders.
    const Mat4 faceProj = Mat4::Perspective(90.0f, 1.0f, 0.05f, SHADOW_FAR);
    for (u32 face = 0; face < 6; ++face)
    {
        const Mat4 view = Mat4::LookAt(light.position, light.position + SHADOW_FACES[face].dir, SHADOW_FACES[face].up);
        const Mat4 viewProj = faceProj * view;
        m_impl->shadowData.faceMtx[slot * 6 + face] = viewProj;

        ShadowPassData pass;
        pass.viewProjMtx = viewProj;
        pass.light = Vec4(light.position.x, light.position.y, light.position.z, SHADOW_FAR);
        memcpy(m_impl->passStaging.data() + (slot * 6 + face) * m_impl->passStride, &pass, sizeof(ShadowPassData));
    }
    Graphics::UpdateBuffer(m_impl->passArena, BufferData(m_impl->passStaging.data(), (u32)m_impl->passStaging.size()));

    // The draws this light can reach, once; each face then only tests these.
    auto& casters = m_impl->slotCasters[slot];
    casters.clear();
    const u32 ignoreLayers = m_impl->lightShadowIgnore[lightIndex];
    const auto& cmds = m_impl->drawCmds;
    for (SizeType i = 0; i < cmds.size(); ++i)
    {
        const auto& cmd = cmds[i];
        if (!cmd.castShadows || (cmd.layers & ignoreLayers) != 0)
            continue;
        const Vec3 delta = Vec3(cmd.center.x - light.position.x, cmd.center.y - light.position.y, cmd.center.z - light.position.z);
        const f32 reach = SHADOW_FAR + Math::Min(cmd.radius, SHADOW_FAR);
        if (Vec3::Dot(delta, delta) > reach * reach)
            continue;
        casters.push_back((u32)i);
    }

    // Each face's draws: the casters it sees, those of one mesh as one instanced draw (skinned ones
    // on their own, last). Casters sorted by mesh make each mesh's instances one run per face.
    std::sort(casters.begin(), casters.end(), [&cmds](u32 a, u32 b)
    {
        return cmds[a].shadowId != cmds[b].shadowId ? cmds[a].shadowId < cmds[b].shadowId : a < b;
    });
    const bool instancing = s_instancing && m_impl->shadowInstancedPipeline != INVALID_GRAPHICS_HANDLE;
    const u32 alignment = Graphics::GetUniformBufferAlignment();
    const u32 arraySize = (u32)sizeof(Mat4) * SHADOW_INSTANCES;
    auto& staging = m_impl->shadowInstanceStaging;
    u32 end = 0;
    for (u32 face = 0; face < 6; ++face)
    {
        auto& batches = m_impl->faceBatches[slot][face];
        batches.clear();
        for (u32 i : casters)
        {
            const auto& cmd = cmds[i];
            const Vec3 toObject = Vec3(cmd.center.x - light.position.x, cmd.center.y - light.position.y, cmd.center.z - light.position.z);
            if (cmd.radius < SHADOW_FAR && !InShadowFace(toObject, SHADOW_FACES[face], cmd.radius))
                continue;

            if (!instancing || cmd.shadowId == NO_INSTANCING)
            {
                batches.push_back(ShadowBatch{ i, 0, 0 });
                continue;
            }
            if (batches.empty() || batches.back().count == 0 || batches.back().count >= SHADOW_INSTANCES
                || cmds[batches.back().cmd].shadowId != cmd.shadowId)
            {
                const u32 offset = AlignUp((u32)staging.size(), alignment);
                batches.push_back(ShadowBatch{ i, 0, offset });
                staging.resize(offset);
                end = offset + arraySize;
            }
            ShadowBatch& batch = batches.back();
            staging.resize(staging.size() + sizeof(Mat4));
            memcpy(staging.data() + batch.offset + batch.count * sizeof(Mat4), cmd.modelMtx.data, sizeof(Mat4));
            batch.count++;
        }
    }
    // Earlier slots' matrices stay in the buffer, so the faces can be drawn in any order.
    if (end > 0)
    {
        const SizeType used = staging.size();
        staging.resize(Math::Max<SizeType>(used, end));
        Graphics::UpdateBuffer(m_impl->shadowInstanceArena, BufferData(staging.data(), (u32)staging.size()));
        staging.resize(used);
    }
}

void Renderer::DrawShadowFace(u32 slot, u32 face)
{
    if (slot >= SHADOW_CASTERS || face >= 6 || m_impl->slotLight[slot] < 0)
        return;

    const f32 viewport[] = { (f32)(face * s_shadowFaceSize), (f32)(slot * s_shadowFaceSize), (f32)s_shadowFaceSize, (f32)s_shadowFaceSize };
    Graphics::SetViewport(viewport);

    const GraphicsHandle resources = m_impl->shadowResources;
    Graphics::BindResourceRange(resources, "ShadowPassBuffer", m_impl->passArena, (slot * 6 + face) * m_impl->passStride, sizeof(ShadowPassData));

    const auto& cmds = m_impl->drawCmds;
    const u32 arraySize = (u32)sizeof(Mat4) * SHADOW_INSTANCES;
    for (const auto& batch : m_impl->faceBatches[slot][face])
    {
        const auto& cmd = cmds[batch.cmd];
        const u64 offset = 0;
        if (batch.count > 0)
        {
            Graphics::BindResourceRange(resources, "ShadowInstances", m_impl->shadowInstanceArena, batch.offset, arraySize);
            DrawCommand(m_impl->shadowInstancedPipeline, 1, &resources, 1, &cmd.vbuffers, &offset, cmd.ibuffer, cmd.numIndices, batch.count);
            continue;
        }

        Graphics::BindResourceRange(resources, "ModelBuffer", m_impl->modelArena, cmd.modelOffset, sizeof(ModelData));
        const bool skinned = cmd.animResources != INVALID_GRAPHICS_HANDLE;
        const GraphicsHandle resourceBindings[] = { resources, cmd.animResources };
        DrawCommand(skinned ? m_impl->shadowSkinnedPipeline : m_impl->shadowPipeline,
            skinned ? 2 : 1, resourceBindings, 1, &cmd.vbuffers, &offset, cmd.ibuffer, cmd.numIndices);
    }
}

void Renderer::EndShadows(bool soft)
{
    m_impl->shadowData.params = Vec4(SHADOW_FAR, 1.0f / (s_shadowFaceSize * 6), 1.0f / (s_shadowFaceSize * SHADOW_CASTERS), soft ? 1.0f : 0.0f);
    auto& lights = m_impl->lights;
    Graphics::UpdateBuffer(m_impl->lightBuffer, BufferData(lights.data(), static_cast<u32>(sizeof(LightData) * lights.size())));
    Graphics::UpdateBuffer(m_impl->shadowBuffer, BufferData(&m_impl->shadowData, sizeof(ShadowData)));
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

void Renderer::RenderView(const ::RenderView& view)
{
    PROFILE_SECTION("View");
    RenderContext::Begin(this, view);

    const String& pipeline = Data::GetString("Render Pipeline", "", DataTarget::GAME);
    if (view.debugMode != ViewDebugMode::NONE)
        RenderDebugView(view.debugMode);
    else if (pipeline.empty() || !Script::RenderPipeline(pipeline))
        RenderBuiltinPipeline();

    RenderContext::End();
}

// Used when the project has no render pipeline script, or it fails: what the Wren
// ForwardPipeline does without its post effects.
void Renderer::RenderBuiltinPipeline()
{
    static Resource<Material> s_tonemap;
    if (!s_tonemap.IsValid())
    {
        static const char* TONEMAP_SRC = R"(
#pragma property Source texture black
#pragma property Exposure float 1.3
#pragma property Vignette float 0.35
#ifdef VERTEX
out vec2 Frag_UV;
void main()
{
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    Frag_UV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
#endif
#ifdef PIXEL
in vec2 Frag_UV;
layout (location = 0) out vec4 Out_Color;
vec3 Tonemap(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main()
{
    vec3 color = pow(Tonemap(texture(Source, Frag_UV).rgb * Exposure), vec3(1.0 / 2.2));
    vec2 d = Frag_UV - 0.5;
    color *= 1.0 - Vignette * smoothstep(0.2, 0.8, dot(d, d) * 2.0);
    Out_Color = vec4(color, 1.0);
}
#endif
)";
        ResourceOwnerScope owner("Renderer");
        Shader shader;
        shader.Build(TONEMAP_SRC);
        Resource<Shader> shaderRes = Resource<Shader>::Create(shader, "[engine]/BuiltinTonemap.shader");
        Material material;
        material.SetShader(shaderRes);
        s_tonemap = Resource<Material>::Create(material, "[engine]/BuiltinTonemap.material");
    }

    const GraphicsHandle hdr = RenderContext::GetTemporary(1.0f, true);
    RenderContext::DrawShadows();
    RenderContext::SetTarget(hdr);
    RenderContext::ClearBackground();
    RenderContext::SetupCamera();
    RenderContext::DrawRenderers(RenderQueue::GEOMETRY, ~0u, nullptr);
    RenderContext::DrawSky();
    RenderContext::DrawRenderers(RenderQueue::TRANSLUCENT, ~0u, nullptr);
    RenderContext::DrawParticles();
    RenderContext::DrawGizmos();
    RenderContext::Blit(hdr, INVALID_GRAPHICS_HANDLE, s_tonemap.GetData());
}

// The scene view's debug views, straight into the view's (display) target: every renderer
// drawn with one material that shows its normals, a UV checker, its surface colour without
// lighting (its material's Albedo texture), or flat grey under the physics shapes; or nothing
// but the gizmo lines (the scene view adds the meshes' edges for the wireframe).
void Renderer::RenderDebugView(ViewDebugMode mode)
{
    static Resource<Material> s_debug[4];
    if (!s_debug[0].IsValid())
    {
        static const char* SRC = R"(
#pragma cull none
#pragma property Albedo texture white
#ifdef VERTEX
layout (location = 0) in vec3 Position;
layout (location = 2) in vec3 Normal;
layout (location = 4) in vec2 UV;
layout (location = 5) in ivec4 Bones;
layout (location = 6) in vec4 Weights;
layout (std140) uniform ConstantBuffer { mat4 ViewMtx; mat4 ProjMtx; mat4 ViewProjMtx; vec4 FrameParams; };
layout (std140) uniform ModelBuffer { mat4 WorldMtx; mat4 MeshMtx; ivec4 LightIndices; vec4 ModelParams; vec4 ModelHighlight; };
layout (std140) uniform Animation { mat4 BoneMtx[100]; };
out vec3 Frag_Normal;
out vec2 Frag_UV;
out vec3 Frag_View;
void main()
{
    mat4 skin = mat4(1.0);
    float total = Weights.x + Weights.y + Weights.z + Weights.w;
    if (total > 0.01)
    {
        skin = mat4(0.0);
        for (int i = 0; i < 4; ++i)
            if (Bones[i] >= 0 && Bones[i] < 100)
                skin += Weights[i] * BoneMtx[Bones[i]];
    }
    mat4 world = WorldMtx * skin * MeshMtx;
    Frag_Normal = (world * vec4(Normal, 0.0)).xyz;
    Frag_UV = UV;
    Frag_View = -vec3(ViewMtx[0].z, ViewMtx[1].z, ViewMtx[2].z);
    gl_Position = ViewProjMtx * world * vec4(Position, 1.0);
}
#endif
#ifdef PIXEL
in vec3 Frag_Normal;
in vec2 Frag_UV;
in vec3 Frag_View;
layout (location = 0) out vec4 Out_Color;
void main()
{
    vec3 n = normalize(Frag_Normal);
    float facing = 0.55 + 0.45 * abs(dot(n, normalize(Frag_View)));
#if DEBUG_MODE == 0
    Out_Color = vec4(n * 0.5 + 0.5, 1.0);
#elif DEBUG_MODE == 2
    Out_Color = vec4(texture(Albedo, Frag_UV).rgb, 1.0);
#elif DEBUG_MODE == 3
    Out_Color = vec4(vec3(0.3) * facing, 1.0);
#else
    vec2 cell = floor(Frag_UV * 8.0);
    float check = mod(cell.x + cell.y, 2.0);
    vec3 tint = vec3(fract(Frag_UV), 0.35);
    Out_Color = vec4(mix(tint * 0.55, tint, check) * facing, 1.0);
#endif
}
#endif
)";
        ResourceOwnerScope owner("Renderer");
        const char* names[4] = { "Normals", "Uvs", "Unshaded", "Colliders" };
        for (int i = 0; i < 4; ++i)
        {
            Shader shader;
            shader.Build(String("#define DEBUG_MODE ") + std::to_string(i) + "\n" + SRC);
            Resource<Shader> shaderRes = Resource<Shader>::Create(shader, String("[engine]/Debug") + names[i] + ".shader");
            Material material;
            material.SetShader(shaderRes);
            s_debug[i] = Resource<Material>::Create(material, String("[engine]/Debug") + names[i] + ".material");
        }
    }

    RenderContext::SetTarget(INVALID_GRAPHICS_HANDLE);
    RenderContext::Clear(Vec4(0.13f, 0.13f, 0.15f, 1.0f), true);
    RenderContext::SetupCamera();
    int index = -1;
    switch (mode)
    {
    case ViewDebugMode::NORMALS: index = 0; break;
    case ViewDebugMode::UVS: index = 1; break;
    case ViewDebugMode::UNSHADED: index = 2; break;
    case ViewDebugMode::COLLIDERS: index = 3; break;
    default: break;
    }
    if (index >= 0)
    {
        const Material& material = s_debug[index].GetData();
        DrawRenderers(RenderQueue::ALL, ~0u, &material, mode == ViewDebugMode::UNSHADED);
    }
    RenderContext::DrawGizmos();
}

void Renderer::Render()
{
    PROFILE_FUNCTION_IN(ProfileCategory::RENDER);
    CollectDrawCommands();
    Graphics::UpdateDebugLines();

    i32 w, h;
    GetOutputSize(w, h);
    for (const auto& view : m_impl->views)
    {
        ::RenderView rv;
        rv.position = view.position;
        rv.viewMtx = view.viewMtx;
        rv.projMtx = view.projMtx;
        rv.viewProjMtx = view.viewProjMtx;
        rv.width = (u32)Math::Max(w, 1);
        rv.height = (u32)Math::Max(h, 1);
        rv.target = s_output.color;
        rv.depth = s_output.depth;
        RenderView(rv);

        UI::SetCamera(view.viewProjMtx, (f32)w, (f32)h);
    }

    // The game UI goes on top of the (last) view.
    Graphics::SetRenderTarget(s_output.color, s_output.depth);
    const f32 viewport[] = { 0.0f, 0.0f, (f32)w, (f32)h };
    Graphics::SetViewport(viewport);
    UI::Render();
}

// ---------------------------------------------------------------------------------------------
// RenderContext

namespace
{
    struct TempTexture
    {
        GraphicsHandle handle = INVALID_GRAPHICS_HANDLE;
        GraphicsHandle depth = INVALID_GRAPHICS_HANDLE; // its own depth, made when a smaller one is drawn into
        u32 width = 0;
        u32 height = 0;
        bool hdr = false;
        bool inUse = false;
        u32 idle = 0; // cameras rendered without it
    };

    Renderer* s_renderer = nullptr;
    ::RenderView s_view;
    GraphicsHandle s_currentTarget = INVALID_GRAPHICS_HANDLE;
    List<TempTexture> s_temps;
    HashMap<String, GraphicsHandle> s_globals;

    GraphicsHandle s_depth = INVALID_GRAPHICS_HANDLE;
    u32 s_depthWidth = 0;
    u32 s_depthHeight = 0;

    const TempTexture* FindTemp(GraphicsHandle handle)
    {
        for (const auto& temp : s_temps)
            if (temp.handle == handle)
                return &temp;
        return nullptr;
    }

    // Depth for offscreen targets the size of the camera.
    GraphicsHandle ViewDepth()
    {
        if (s_view.depth != INVALID_GRAPHICS_HANDLE)
            return s_view.depth;

        if (s_depth == INVALID_GRAPHICS_HANDLE || s_depthWidth != s_view.width || s_depthHeight != s_view.height)
        {
            if (s_depth != INVALID_GRAPHICS_HANDLE)
                Graphics::DestroyTexture(s_depth);

            TextureInfo info;
            info.width = s_view.width;
            info.height = s_view.height;
            info.format = TextureFormat::D24_UNORM_S8_UINT;
            info.flags = TextureFlags::DEPTH_STENCIL | TextureFlags::SHADER_RESOURCE;
            s_depth = Graphics::CreateTexture(info);
            s_depthWidth = s_view.width;
            s_depthHeight = s_view.height;
        }
        return s_depth;
    }

    // The depth a render texture draws with: the view's at full size, its own when smaller.
    GraphicsHandle TempDepth(TempTexture& temp)
    {
        if (temp.width == s_view.width && temp.height == s_view.height)
            return ViewDepth();
        if (temp.depth == INVALID_GRAPHICS_HANDLE)
        {
            TextureInfo info;
            info.width = temp.width;
            info.height = temp.height;
            info.format = TextureFormat::D24_UNORM_S8_UINT;
            info.flags = TextureFlags::DEPTH_STENCIL | TextureFlags::SHADER_RESOURCE;
            temp.depth = Graphics::CreateTexture(info);
        }
        return temp.depth;
    }

    TempTexture* FindTempMutable(GraphicsHandle handle)
    {
        for (auto& temp : s_temps)
            if (temp.handle == handle)
                return &temp;
        return nullptr;
    }

    // What a blit may sample: render textures and the depth buffers GetDepth hands out.
    bool IsReadable(GraphicsHandle handle)
    {
        if (handle == INVALID_GRAPHICS_HANDLE)
            return false;
        if (handle == s_depth || handle == s_view.depth)
            return true;
        for (const auto& temp : s_temps)
            if (temp.handle == handle || temp.depth == handle)
                return true;
        return false;
    }

    // Binds target (a render texture, or the camera's) with its depth, or without any.
    void BindTarget(GraphicsHandle target, bool depth)
    {
        TempTexture* temp = FindTempMutable(target);
        if (!temp)
            Graphics::SetRenderTarget(s_view.target, depth ? s_view.depth : INVALID_GRAPHICS_HANDLE);
        else
            Graphics::SetRenderTarget(target, depth ? TempDepth(*temp) : INVALID_GRAPHICS_HANDLE);
    }
}

void RenderContext::Begin(Renderer* renderer, const ::RenderView& view)
{
    s_renderer = renderer;
    s_view = view;
    renderer->SetViewFrustum(view.viewProjMtx, view.position);
    s_currentTarget = INVALID_GRAPHICS_HANDLE;
    s_globals.clear();
}

void RenderContext::End()
{
    // Free textures no camera has used for a while (e.g. after a resize).
    for (auto it = s_temps.begin(); it != s_temps.end();)
    {
        it->idle = it->inUse ? 0 : it->idle + 1;
        it->inUse = false;
        if (it->idle > 8)
        {
            Graphics::DestroyTexture(it->handle);
            if (it->depth != INVALID_GRAPHICS_HANDLE)
                Graphics::DestroyTexture(it->depth);
            it = s_temps.erase(it);
        }
        else
            ++it;
    }

    // Leave the camera's own target bound, e.g. for the editor's overlays.
    Graphics::SetRenderTarget(s_view.target, s_view.depth);
    const f32 viewport[] = { 0.0f, 0.0f, (f32)s_view.width, (f32)s_view.height };
    Graphics::SetViewport(viewport);

    s_globals.clear();
    s_renderer = nullptr;
}

void RenderContext::Shutdown()
{
    for (const auto& temp : s_temps)
    {
        Graphics::DestroyTexture(temp.handle);
        if (temp.depth != INVALID_GRAPHICS_HANDLE)
            Graphics::DestroyTexture(temp.depth);
    }
    s_temps.clear();
    if (s_depth != INVALID_GRAPHICS_HANDLE)
        Graphics::DestroyTexture(s_depth);
    s_depth = INVALID_GRAPHICS_HANDLE;
}

const ::RenderView& RenderContext::GetView()
{
    return s_view;
}

GraphicsHandle RenderContext::GetTemporary(f32 scale, bool hdr)
{
    const u32 width = Math::Max(1u, (u32)(s_view.width * scale));
    const u32 height = Math::Max(1u, (u32)(s_view.height * scale));

    for (auto& temp : s_temps)
    {
        if (!temp.inUse && temp.width == width && temp.height == height && temp.hdr == hdr)
        {
            temp.inUse = true;
            return temp.handle;
        }
    }

    TextureInfo info;
    info.width = width;
    info.height = height;
    info.format = hdr ? TextureFormat::RGBA16_FLOAT : TextureFormat::RGBA8_UNORM;
    info.flags = TextureFlags::SHADER_RESOURCE | TextureFlags::RENDER_TARGET | TextureFlags::LINEAR_FILTER;

    TempTexture temp;
    temp.handle = Graphics::CreateTexture(info);
    temp.width = width;
    temp.height = height;
    temp.hdr = hdr;
    temp.inUse = true;
    s_temps.push_back(temp);
    return temp.handle;
}

u32 RenderContext::GetWidth(GraphicsHandle texture)
{
    const TempTexture* temp = FindTemp(texture);
    return temp ? temp->width : s_view.width;
}

u32 RenderContext::GetHeight(GraphicsHandle texture)
{
    const TempTexture* temp = FindTemp(texture);
    return temp ? temp->height : s_view.height;
}

GraphicsHandle RenderContext::GetDepth(GraphicsHandle texture)
{
    if (TempTexture* temp = FindTempMutable(texture))
        return TempDepth(*temp);
    return s_view.depth;
}

void RenderContext::SetTarget(GraphicsHandle target)
{
    // Full size shares the view's depth; a smaller one (a reduced render scale) gets its own.
    if (!FindTemp(target))
        target = INVALID_GRAPHICS_HANDLE;
    BindTarget(target, true);

    s_currentTarget = target;
    const f32 viewport[] = { 0.0f, 0.0f, (f32)GetWidth(target), (f32)GetHeight(target) };
    Graphics::SetViewport(viewport);
}

void RenderContext::Clear(const Vec4& color, bool depth)
{
    const f32 clear[] = { color.x, color.y, color.z, color.w };
    Graphics::ClearRenderTarget(s_currentTarget, clear);
    if (depth)
        Graphics::ClearDepthStencil(INVALID_GRAPHICS_HANDLE, GraphicsClearFlags::DEPTH, 1.0f, 0);
}

void RenderContext::ClearBackground()
{
    PROFILE_SECTION("Clear");
    const Vec3 hdr = DisplayToHdr(Vec3(CLEAR_COLOR[0], CLEAR_COLOR[1], CLEAR_COLOR[2]));
    Clear(Vec4(hdr.x, hdr.y, hdr.z, 1.0f), true);
}

void RenderContext::DrawShadows(u32 lights, u32 faceSize, bool soft)
{
    PROFILE_SECTION("Shadows");
    if (!s_renderer)
        return;
    s_renderer->RenderShadows(s_view.position, lights, faceSize, soft);
    SetTarget(s_currentTarget);
}

void RenderContext::BeginShadows(u32 faceSize)
{
    if (s_renderer)
        s_renderer->BeginShadows(faceSize);
}

u32 RenderContext::FindShadowCasters(const Vec3& position, u32 count, i32* outLights, f32* outStrengths)
{
    return s_renderer ? s_renderer->FindShadowCasters(position, count, outLights, outStrengths) : 0;
}

void RenderContext::SetShadowCaster(u32 slot, i32 light, f32 strength)
{
    if (s_renderer)
        s_renderer->SetShadowCaster(slot, light, strength);
}

void RenderContext::DrawShadowFace(u32 slot, u32 face)
{
    PROFILE_SECTION("Shadow Face");
    if (s_renderer)
        s_renderer->DrawShadowFace(slot, face);
}

void RenderContext::EndShadows(bool soft)
{
    if (!s_renderer)
        return;
    s_renderer->EndShadows(soft);
    SetTarget(s_currentTarget);
}

void RenderContext::SetupCamera()
{
    if (s_renderer)
        s_renderer->BindConstants(s_view.viewMtx, s_view.projMtx, s_view.viewProjMtx, (f32)s_view.width, (f32)s_view.height);
}

void RenderContext::DrawRenderers(RenderQueue queue, u32 layerMask, const Material* overrideMaterial)
{
    PROFILE_SECTION("Draw Renderers");
    if (s_renderer)
        s_renderer->DrawRenderers(queue, layerMask, overrideMaterial);
}

void RenderContext::DrawSky()
{
    PROFILE_SECTION("Sky");
    if (s_renderer)
        s_renderer->DrawSky(s_view.position, s_view.viewProjMtx);
}

void RenderContext::DrawParticles()
{
    PROFILE_SCOPE("Draw Particles", ProfileCategory::PARTICLES);
    if (s_view.preview)
        return; // the scene's particles, not the asset's
    Particles::Render(s_view.viewMtx, s_view.viewProjMtx);
}

void RenderContext::DrawGizmos()
{
    PROFILE_SECTION("Gizmos");
    if (s_view.preview)
        return; // the scene's lines; previews draw their own overlays
    Graphics::DrawDebugLines(s_view.viewProjMtx);
}

void RenderContext::SetGlobalTexture(const String& name, GraphicsHandle texture)
{
    s_globals[name] = texture;
}

void RenderContext::Blit(GraphicsHandle source, GraphicsHandle target, const Material& material)
{
    PROFILE_SECTION("Blit");
    if (!s_renderer)
        return;

    const GraphicsHandle pipeline = material.GetBlitPipeline();
    if (pipeline == INVALID_GRAPHICS_HANDLE)
        return;

    // Without depth: a blit tests none, and may be reading the target's.
    SetTarget(target);
    BindTarget(s_currentTarget, false);
    material.BindTextures();

    MaterialData params;
    material.Pack(params.params);
    Graphics::UpdateBuffer(s_renderer->GetMaterialBuffer(), BufferData(&params, sizeof(MaterialData)));

    // "Source" and the global textures, bound after the material's own so they win.
    List<ResourceBindingElement> elems;
    List<GraphicsHandle> textures;
    if (IsReadable(source))
    {
        elems.push_back(ResourceBindingElement { ShaderType::PIXEL, "Source", 1, ResourceBindingType::TEXTURE, ResourceBindingAccess::DYNAMIC });
        textures.push_back(source);
    }
    for (const auto& global : s_globals)
    {
        if (!IsReadable(global.second))
            continue;
        elems.push_back(ResourceBindingElement { ShaderType::PIXEL, global.first.c_str(), 1, ResourceBindingType::TEXTURE, ResourceBindingAccess::DYNAMIC });
        textures.push_back(global.second);
    }

    GraphicsHandle binding = INVALID_GRAPHICS_HANDLE;
    if (!elems.empty())
    {
        ResourceBindingInfo info;
        info.resources = elems.data();
        info.numResources = static_cast<u32>(elems.size());
        binding = Graphics::CreateResourceBinding(info);
        for (SizeType i = 0; i < elems.size(); i++)
            Graphics::BindResource(binding, elems[i].name, textures[i]);
    }

    Graphics::SetPipeline(pipeline);
    Graphics::CommitResources(pipeline, s_renderer->GetGlobalResources());
    if (material.GetResources() != INVALID_GRAPHICS_HANDLE)
        Graphics::CommitResources(pipeline, material.GetResources());
    if (binding != INVALID_GRAPHICS_HANDLE)
    {
        Graphics::CommitResources(pipeline, binding);
        Graphics::DestroyResourceBinding(binding);
    }

    Graphics::Draw(DrawAttribs(3));

    // Drawing into the target after this tests depth again, as after SetTarget.
    BindTarget(s_currentTarget, true);
}

Vec3 RenderContext::DisplayToHdr(const Vec3& color)
{
    auto inverse = [](f32 c)
    {
        const f32 y = Math::Min(std::pow(Math::Max(c, 0.0f), 2.2f), 0.98f);
        const f32 a = 2.43f * y - 2.51f;
        const f32 b = 0.59f * y - 0.03f;
        const f32 k = 0.14f * y;
        return (-b - std::sqrt(b * b - 4.0f * a * k)) / (2.0f * a) / 1.3f;
    };
    return Vec3(inverse(color.x), inverse(color.y), inverse(color.z));
}
