#include "gauntlet/framework/systems/particles.hpp"
#include <gauntlet/engine/core/profiler.hpp>
#include "gauntlet/framework/systems/render_context.hpp"

#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <algorithm>
#include <random>

static const char* PARTICLE_VERTEX_SRC = R"(
layout (location = 0) in vec3 Position;
layout (location = 1) in vec2 UV;
layout (location = 2) in vec4 Color;

layout (std140) uniform ParticleBuffer
{
    mat4 ViewProj;
};

out vec2 Frag_UV;
out vec4 Frag_Color;

void main()
{
    gl_Position = ViewProj * vec4(Position, 1.0);
    Frag_UV = UV;
    Frag_Color = Color;
}
)";

static const char* PARTICLE_PIXEL_SRC = R"(
in vec2 Frag_UV;
in vec4 Frag_Color;

layout (location = 0) out vec4 Out_Color;

void main()
{
    // Soft round falloff, no texture needed.
    float d = length(Frag_UV * 2.0 - 1.0);
    float a = smoothstep(1.0, 0.0, d);
    Out_Color = vec4(DisplayToHdr(Frag_Color.rgb), Frag_Color.a * a * a);
}
)";

struct Particle
{
    Vec3 position;
    Vec3 velocity;
    Vec4 color;
    Vec4 colorEnd;
    f32 size = 0.1f;
    f32 age = 0.0f;
    f32 life = 1.0f;
    f32 gravity = 0.0f;
    bool additive = true;
};

struct ParticleVertex
{
    Vec3 position;
    f32 u, v;
    Vec4 color;
};

struct ParticleState
{
    List<Particle> particles;
    List<ParticleVertex> vertices[2]; // 0: alpha blended, 1: additive

    GraphicsHandle shaders[2] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
    GraphicsHandle pipelines[2] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
    GraphicsHandle uniforms = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle vertexBuffers[2] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
    GraphicsHandle resources = INVALID_GRAPHICS_HANDLE;

    std::mt19937 rng{ 1337 };
};

static ParticleState* g_particles = nullptr;

static f32 RandomRange(f32 lo, f32 hi)
{
    std::uniform_real_distribution<f32> dist(lo, hi);
    return dist(g_particles->rng);
}

static Vec4 Lerp(const Vec4& a, const Vec4& b, f32 t)
{
    return Vec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

static GraphicsHandle CreateParticlePipeline(GraphicsHandle vs, GraphicsHandle ps, PipelineBlend blend)
{
    LayoutElement layout[] =
    {
        LayoutElement { 0, 0, 3, GraphicsValueType::FLOAT32, false, 0, 0 },
        LayoutElement { 1, 0, 2, GraphicsValueType::FLOAT32, false, 0, 0 },
        LayoutElement { 2, 0, 4, GraphicsValueType::FLOAT32, false, 0, 0 },
    };

    PipelineInfo info;
    info.numRenderTargets = 1;
    info.renderTargetFormats[0] = Graphics::GetColorBufferFormat();
    info.depthStencilFormat = Graphics::GetDepthBufferFormat();
    info.topology = PipelineTopology::TRIANGLES;
    info.faceCull = PipelineFaceCull::NONE;
    info.depthEnable = true;   // hidden behind walls...
    info.depthWrite = false;   // ...but never hide each other
    info.blendEnable = true;
    info.blend = blend;
    info.layoutElements = layout;
    info.numElements = 3;
    info.vertShader = vs;
    info.pixelShader = ps;
    return Graphics::CreatePipeline(info);
}

void Particles::Initialize()
{
    g_particles = new ParticleState();
    g_particles->particles.reserve(MAX_PARTICLES);

    ShaderInfo shaderInfo;
    shaderInfo.shaderType = ShaderType::VERTEX;
    shaderInfo.source = PARTICLE_VERTEX_SRC;
    g_particles->shaders[0] = Graphics::CreateShader(shaderInfo);
    shaderInfo.shaderType = ShaderType::PIXEL;
    const String pixelSrc = String(DISPLAY_TO_HDR_GLSL) + PARTICLE_PIXEL_SRC;
    shaderInfo.source = pixelSrc.c_str();
    g_particles->shaders[1] = Graphics::CreateShader(shaderInfo);

    g_particles->pipelines[0] = CreateParticlePipeline(g_particles->shaders[0], g_particles->shaders[1], PipelineBlend::ALPHA);
    g_particles->pipelines[1] = CreateParticlePipeline(g_particles->shaders[0], g_particles->shaders[1], PipelineBlend::ADDITIVE);

    BufferInfo uniformInfo;
    uniformInfo.type = BufferType::UNIFORM_BUFFER;
    g_particles->uniforms = Graphics::CreateBuffer(uniformInfo);

    BufferInfo vertexInfo;
    vertexInfo.type = BufferType::VERTEX_BUFFER;
    vertexInfo.strideBytes = sizeof(ParticleVertex);
    g_particles->vertexBuffers[0] = Graphics::CreateBuffer(vertexInfo);
    g_particles->vertexBuffers[1] = Graphics::CreateBuffer(vertexInfo);

    ResourceBindingElement elems[] =
    {
        ResourceBindingElement { ShaderType::VERTEX, "ParticleBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
    };
    ResourceBindingInfo bindingInfo;
    bindingInfo.resources = elems;
    bindingInfo.numResources = 1;
    g_particles->resources = Graphics::CreateResourceBinding(bindingInfo);
    Graphics::BindResource(g_particles->resources, "ParticleBuffer", g_particles->uniforms);
}

void Particles::Shutdown()
{
    if (g_particles == nullptr)
        return;

    Graphics::DestroyResourceBinding(g_particles->resources);
    Graphics::DestroyBuffer(g_particles->vertexBuffers[0]);
    Graphics::DestroyBuffer(g_particles->vertexBuffers[1]);
    Graphics::DestroyBuffer(g_particles->uniforms);
    Graphics::DestroyPipeline(g_particles->pipelines[0]);
    Graphics::DestroyPipeline(g_particles->pipelines[1]);
    Graphics::DestroyShader(g_particles->shaders[0]);
    Graphics::DestroyShader(g_particles->shaders[1]);

    delete g_particles;
    g_particles = nullptr;
}

void Particles::Emit(const Vec3& position, const Vec3& velocity, f32 spread, i32 count,
    const Vec4& color, const Vec4& colorEnd, f32 size, f32 life, f32 gravity, bool additive)
{
    if (g_particles == nullptr)
        return;

    for (i32 i = 0; i < count && g_particles->particles.size() < MAX_PARTICLES; ++i)
    {
        Particle p;
        p.position = position;
        p.velocity = velocity + Vec3(RandomRange(-spread, spread), RandomRange(-spread, spread), RandomRange(-spread, spread));
        p.color = color;
        p.colorEnd = colorEnd;
        p.size = size * RandomRange(0.7f, 1.3f);
        p.life = std::max(0.01f, life * RandomRange(0.75f, 1.25f));
        p.gravity = gravity;
        p.additive = additive;
        g_particles->particles.push_back(p);
    }
}

void Particles::Clear()
{
    if (g_particles != nullptr)
        g_particles->particles.clear();
}

void Particles::Update(f32 deltaTime)
{
    PROFILE_SCOPE("Particles", ProfileCategory::PARTICLES);
    if (g_particles == nullptr)
        return;

    auto& particles = g_particles->particles;
    const f32 drag = std::max(0.0f, 1.0f - 1.5f * deltaTime);

    for (auto& p : particles)
    {
        p.age += deltaTime;
        p.velocity = p.velocity * drag;
        p.velocity.y += p.gravity * deltaTime;
        p.position = p.position + p.velocity * deltaTime;
    }

    particles.erase(std::remove_if(particles.begin(), particles.end(),
        [](const Particle& p) { return p.age >= p.life; }), particles.end());
}

void Particles::Render(const Mat4& viewMtx, const Mat4& viewProjMtx)
{
    if (g_particles == nullptr || g_particles->particles.empty())
        return;

    // Camera right and up are the first two rows of the view rotation.
    const f32* v = viewMtx.data;
    const Vec3 right(v[0], v[4], v[8]);
    const Vec3 up(v[1], v[5], v[9]);

    for (auto& list : g_particles->vertices)
        list.clear();

    for (const auto& p : g_particles->particles)
    {
        const f32 t = p.age / p.life;
        const Vec4 color = Lerp(p.color, p.colorEnd, t);
        const f32 half = p.size * (1.0f - 0.5f * t) * 0.5f;

        const Vec3 r = right * half;
        const Vec3 u = up * half;
        const ParticleVertex a{ p.position - r - u, 0, 0, color };
        const ParticleVertex b{ p.position + r - u, 1, 0, color };
        const ParticleVertex c{ p.position + r + u, 1, 1, color };
        const ParticleVertex d{ p.position - r + u, 0, 1, color };

        auto& out = g_particles->vertices[p.additive ? 1 : 0];
        out.push_back(a); out.push_back(b); out.push_back(c);
        out.push_back(a); out.push_back(c); out.push_back(d);
    }

    Graphics::UpdateBuffer(g_particles->uniforms, BufferData(&viewProjMtx, sizeof(Mat4)));

    // Dark (alpha) particles first so glowing ones sit on top of them.
    for (i32 i = 0; i < 2; ++i)
    {
        const auto& verts = g_particles->vertices[i];
        if (verts.empty())
            continue;

        Graphics::UpdateBuffer(g_particles->vertexBuffers[i], BufferData(verts.data(), static_cast<u32>(verts.size() * sizeof(ParticleVertex))));
        Graphics::SetPipeline(g_particles->pipelines[i]);
        Graphics::CommitResources(g_particles->pipelines[i], g_particles->resources);

        const u64 offset = 0;
        Graphics::SetVertexBuffers(0, 1, &g_particles->vertexBuffers[i], &offset);
        Graphics::Draw(DrawAttribs(static_cast<u32>(verts.size())));
    }
}
