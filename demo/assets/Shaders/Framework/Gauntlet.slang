// The Gauntlet shader framework (Slang). Optional: a shader that includes it writes only a
// surface, what the material looks like at a point, and the framework does the rest: the
// engine's buffers and vertex, static and skinned transforms, the dungeon's torch lights and their
// shadows, ambient, fog, highlight and dissolve. Each has its platform paths here, so a shader
// built on it has none of its own. A shader that doesn't include it is raw: it declares what it
// uses and handles the platforms itself.
//
//   #pragma language slang
//   #pragma property Albedo texture white
//   #include "Gauntlet.slang"
//
//   struct MySurface : ISurface
//   {
//       static Surface evaluate(SurfaceInput i) { return MakeSurface(Albedo.Sample(i.uv)); }
//       static float3 finish(SurfaceInput i, Surface s, float3 lit) { return lit; }
//   };
//   [shader("vertex")] Interpolants vertexMain(StaticVertex v) { return TransformStatic(v); }
//   [shader("fragment")] float4 pixelMain(Interpolants v) : SV_Target { return ShadeLit<MySurface>(v); }
//
// Platform paths are #if blocks on the defines the cook sets per target:
//   GAUNTLET_PLATFORM_PS3HB  the PS3 homebrew backend (the RSX, Cg)
//   GAUNTLET_TIER_SM3        a Shader Model 3 class GPU: no integer operations, no indexing a
//                            pixel program's constants by a register, little constant space
//
// It reads the dissolve properties itself (set per renderer, e.g. when an enemy dies):
#pragma property Dissolve float 0 range(0, 1)
#pragma property DissolveEdge color (1, 0.45, 0.15, 1)

// ---------------------------------------------------------------------------------------------
// The engine's buffers: the same blocks and members as the GLSL shaders (std140 on GL).

cbuffer ConstantBuffer
{
    float4x4 ViewMtx;
    float4x4 ProjMtx;
    float4x4 ViewProjMtx;
    float4 FrameParams; // x: time (s), y: viewport width, z: viewport height
};

cbuffer ModelBuffer
{
    float4x4 WorldMtx;
    float4x4 MeshMtx;
    int4 LightIndices;     // up to 16 light indices, a byte each
    float4 ModelParams;    // x: receives shadows, y: light count
    float4 ModelHighlight; // rgb: colour, a: amount (hit flash, interactable glow)
};

static const int NUM_BONES = 100;
cbuffer Animation
{
    float4x4 BoneMtx[NUM_BONES];
};

struct Light
{
    uint type;
    float intensity;
    int shadowMapIndex;
    float shadowStrength; // fades a caster in and out as it joins or leaves the shadowed set
    float3 position;
    float constant;
    float3 direction;
    float linear_cutoff;
    float3 color;
    float quadratic_outerCutoff;
};

static const int NUM_LIGHTS = 32;     // MAX_LIGHTS in renderer.cpp
static const int SHADOW_CASTERS = 4;  // SHADOW_CASTERS in renderer.cpp

#ifdef GAUNTLET_TIER_SM3
// SM3 pixel programs can't index a constant array by a variable (the RSX keeps a pixel program's
// constants inside its code): the object's nearest lights come as their own block instead, the
// count in ModelParams.y; the slots past it have no intensity. Their flicker is already in their intensity (the renderer works it out
// once per light, not per pixel), and type holds each one's index in the light set.
static const int SM3_OBJECT_LIGHTS = 4;
cbuffer ObjectLightBuffer
{
    Light ObjectLights[SM3_OBJECT_LIGHTS];
};
#else
cbuffer LightBuffer
{
    Light Lights[NUM_LIGHTS];
};

// Torch shadows: per shadow-casting light, six cube faces in one depth atlas (row =
// shadowMapIndex, column = face). Depth is distance to light / far.
cbuffer ShadowBuffer
{
    float4x4 ShadowMtx[SHADOW_CASTERS * 6];
    float4 ShadowParams; // x: far distance, yz: atlas texel size, w: 1 soft (3x3 filter), 0 hard
};
Sampler2DShadow ShadowMap;
#endif

// ---------------------------------------------------------------------------------------------
// Vertex input: the engine's mesh vertex.

struct StaticVertex
{
    [[vk::location(0)]] float3 position : POSITION;
    [[vk::location(1)]] float4 color : COLOR;
    [[vk::location(2)]] float3 normal : NORMAL;
    [[vk::location(3)]] float3 tangent : TANGENT;
    [[vk::location(4)]] float2 uv : TEXCOORD0;
};

struct SkinnedVertex
{
    [[vk::location(0)]] float3 position : POSITION;
    [[vk::location(1)]] float4 color : COLOR;
    [[vk::location(2)]] float3 normal : NORMAL;
    [[vk::location(3)]] float3 tangent : TANGENT;
    [[vk::location(4)]] float2 uv : TEXCOORD0;
#ifdef GAUNTLET_TIER_SM3
    [[vk::location(5)]] float4 bones : BLENDINDICES; // SM3 has no integer attributes
#else
    [[vk::location(5)]] int4 bones : BLENDINDICES;
#endif
    [[vk::location(6)]] float4 weights : BLENDWEIGHT;
};

// What the vertex stage hands the pixel stage. The object's own values come along unchanged
// (flat), so the pixel stage reads no per-object uniforms and the renderer can draw many objects in
// one instanced draw. SM3 has no flat or integer varyings (and no instancing): there the pixel
// stage reads them from ModelBuffer.
struct Interpolants
{
    float4 clip : SV_Position;
    float3 worldPos : POSITION1;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float4 color : COLOR;
    float viewDist : TEXCOORD1;
#ifndef GAUNTLET_TIER_SM3
    nointerpolation int4 lightIndices : TEXCOORD2;
    nointerpolation float4 modelParams : TEXCOORD3;
    nointerpolation float4 highlight : TEXCOORD4;
#endif
};

// The object's values in the pixel stage.
struct ObjectData
{
#ifndef GAUNTLET_TIER_SM3
    int4 lightIndices;
#endif
    float4 params;    // x: receives shadows, y: light count
    float4 highlight; // rgb: colour, a: amount
};

ObjectData GetObjectData(Interpolants v)
{
    ObjectData o;
#ifdef GAUNTLET_TIER_SM3
    o.params = ModelParams;
    o.highlight = ModelHighlight;
#else
    o.lightIndices = v.lightIndices;
    o.params = v.modelParams;
    o.highlight = v.highlight;
#endif
    return o;
}

// Normals are packed in signed bytes. The RSX has no signed byte type, so the backend reads them
// unsigned and the shader turns them back (the ps3hb backend's Snorm8).
float3 DecodeNormal(float3 n)
{
#ifdef GAUNTLET_PLATFORM_PS3HB
    float3 b = floor(n * 255.0 + 0.5);
    return max((b - step(127.5, b) * 256.0) / 127.0, -1.0);
#else
    return n;
#endif
}

Interpolants FinishVertex(float4x4 worldMesh, float3 position, float3 normal, float2 uv, float4 color)
{
    float4 world = mul(worldMesh, float4(position, 1.0));
    Interpolants o;
    o.clip = mul(ViewProjMtx, world);
    o.worldPos = world.xyz;
    o.normal = mul(worldMesh, float4(DecodeNormal(normal), 0.0)).xyz;
    o.uv = uv;
    o.color = color;
    o.viewDist = length(mul(ViewMtx, world).xyz);
#ifndef GAUNTLET_TIER_SM3
    o.lightIndices = LightIndices;
    o.modelParams = ModelParams;
    o.highlight = ModelHighlight;
#endif
    return o;
}

Interpolants TransformStatic(StaticVertex v)
{
    return FinishVertex(mul(WorldMtx, MeshMtx), v.position, v.normal, v.uv, v.color);
}

// The vertex's pose: its bones' matrices blended by its weights.
float4x4 SkinMatrix(SkinnedVertex v)
{
#ifdef GAUNTLET_TIER_SM3
    // An array of matrices can't be indexed by a register here, only an array of rows: so the
    // bones are blended row by row (unrolled, so the bone components are picked by constants).
    float4 r0 = 0, r1 = 0, r2 = 0, r3 = 0;
    [ForceUnroll]
    for (int i = 0; i < 4; i++)
    {
        if (v.bones[i] >= 0.0 && v.bones[i] < float(NUM_BONES))
        {
            int b = int(v.bones[i]);
            r0 += v.weights[i] * BoneMtx[b][0];
            r1 += v.weights[i] * BoneMtx[b][1];
            r2 += v.weights[i] * BoneMtx[b][2];
            r3 += v.weights[i] * BoneMtx[b][3];
        }
    }
    return float4x4(r0, r1, r2, r3);
#else
    float4x4 skin = float4x4(0.0);
    for (int i = 0; i < 4; i++)
    {
        if (v.bones[i] >= 0 && v.bones[i] < NUM_BONES)
            skin += v.weights[i] * BoneMtx[v.bones[i]];
    }
    return skin;
#endif
}

Interpolants TransformSkinned(SkinnedVertex v)
{
    return FinishVertex(mul(mul(WorldMtx, SkinMatrix(v)), MeshMtx), v.position, v.normal, v.uv, v.color);
}

// The camera's forward direction and position, in world space.
float3 CameraForward() { return -float3(ViewMtx[2].x, ViewMtx[2].y, ViewMtx[2].z); }
float3 CameraPosition() { float3 t = float3(ViewMtx[0].w, ViewMtx[1].w, ViewMtx[2].w); return -mul(t, (float3x3)ViewMtx); }

// Seconds since the game started.
float Time() { return FrameParams.x; }

// A 4x4 matrix's inverse (Slang has none built in). Not cheap: for a few vertices, not pixels.
float4x4 Inverse(float4x4 m)
{
    float a00 = m[0][0], a01 = m[0][1], a02 = m[0][2], a03 = m[0][3];
    float a10 = m[1][0], a11 = m[1][1], a12 = m[1][2], a13 = m[1][3];
    float a20 = m[2][0], a21 = m[2][1], a22 = m[2][2], a23 = m[2][3];
    float a30 = m[3][0], a31 = m[3][1], a32 = m[3][2], a33 = m[3][3];
    float b00 = a00 * a11 - a01 * a10, b01 = a00 * a12 - a02 * a10, b02 = a00 * a13 - a03 * a10;
    float b03 = a01 * a12 - a02 * a11, b04 = a01 * a13 - a03 * a11, b05 = a02 * a13 - a03 * a12;
    float b06 = a20 * a31 - a21 * a30, b07 = a20 * a32 - a22 * a30, b08 = a20 * a33 - a23 * a30;
    float b09 = a21 * a32 - a22 * a31, b10 = a21 * a33 - a23 * a31, b11 = a22 * a33 - a23 * a32;
    float det = b00 * b11 - b01 * b10 + b02 * b09 + b03 * b08 - b04 * b07 + b05 * b06;
    return float4x4(
        a11 * b11 - a12 * b10 + a13 * b09, a02 * b10 - a01 * b11 - a03 * b09, a31 * b05 - a32 * b04 + a33 * b03, a22 * b04 - a21 * b05 - a23 * b03,
        a12 * b08 - a10 * b11 - a13 * b07, a00 * b11 - a02 * b08 + a03 * b07, a32 * b02 - a30 * b05 - a33 * b01, a20 * b05 - a22 * b02 + a23 * b01,
        a10 * b10 - a11 * b08 + a13 * b06, a01 * b08 - a00 * b10 - a03 * b06, a30 * b04 - a31 * b02 + a33 * b00, a21 * b02 - a20 * b04 - a23 * b00,
        a11 * b07 - a10 * b09 - a12 * b06, a00 * b09 - a01 * b07 + a02 * b06, a31 * b01 - a30 * b03 - a32 * b00, a20 * b03 - a21 * b01 + a22 * b00) / det;
}

// ---------------------------------------------------------------------------------------------
// Blits: a pass over the whole target (post effects, the sky). The renderer draws three vertices
// with no buffer; each gets a corner of one triangle that covers the target, (0,0), (2,0), (0,2),
// which is also its uv.
//
//   [shader("vertex")] BlitVertex vertexMain(BlitInput i) { return Blit(i); }
//   [shader("fragment")] float4 pixelMain(BlitVertex v) : SV_Target { ... v.uv ... }

struct BlitInput
{
#ifdef GAUNTLET_TIER_SM3
    [[vk::location(0)]] float2 corner : POSITION; // SM3 has no vertex id: the backend sends the corner
#else
    uint id : SV_VulkanVertexID; // gl_VertexIndex as it is, without the base vertex taken off
#endif
};

struct BlitVertex
{
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
};

float2 BlitCorner(BlitInput i)
{
#ifdef GAUNTLET_TIER_SM3
    return i.corner;
#else
    return float2(float((i.id << 1) & 2), float(i.id & 2));
#endif
}

BlitVertex Blit(BlitInput i)
{
    BlitVertex o;
    o.uv = BlitCorner(i);
    o.clip = float4(o.uv * 2.0 - 1.0, 0.0, 1.0);
    return o;
}

// A texture's texel size, 1 / its size in pixels. SM3 can't ask a texture its size: there the
// backend fills a uniform named after the texture, which TEXEL_SIZE_UNIFORM declares.
//
//   #pragma property Source texture black
//   TEXEL_SIZE_UNIFORM(Source)
//   ... TexelSize(Source) ...
#ifdef GAUNTLET_TIER_SM3
#define TEXEL_SIZE_UNIFORM(t) cbuffer t##_TexelSizeBuffer { float4 t##_TexelSize; } // xy: 1 / size, zw: size
#define TexelSize(t) (t##_TexelSize.xy)
#else
#define TEXEL_SIZE_UNIFORM(t)
float2 TexelSizeOf(Sampler2D t)
{
    uint w, h;
    t.GetDimensions(w, h);
    return 1.0 / float2(float(w), float(h));
}
#define TexelSize(t) TexelSizeOf(t)
#endif

// The distance from the camera of a depth buffer value (the scene's depth, RenderContext.depth).
float DepthToDistance(float depth)
{
    return ProjMtx[2][3] / (depth * 2.0 - 1.0 + ProjMtx[2][2]);
}

// ---------------------------------------------------------------------------------------------
// Surfaces: what a shader built on the framework writes.

struct Surface
{
    float3 albedo;   // display colour, as textures store it
    float alpha;
    float3 tint;     // multiplies the albedo once it is linear (1: none)
    float3 emission; // linear HDR, added after lighting
};

// A surface of this colour (display colour and alpha, as a texture stores them): no tint, no
// emission.
Surface MakeSurface(float4 albedo)
{
    Surface s;
    s.albedo = albedo.rgb;
    s.alpha = albedo.a;
    s.tint = 1.0;
    s.emission = 0.0;
    return s;
}

struct SurfaceInput
{
    float3 worldPos;
    float3 normal;  // normalized, world space
    float3 view;    // the camera's forward direction
    float2 uv;
    float4 color;   // vertex colour
};

interface ISurface
{
    // The material at this point.
    static Surface evaluate(SurfaceInput i);
    // A last touch on the lit colour (linear HDR) before fog: rims, sheens. Most return it as is.
    static float3 finish(SurfaceInput i, Surface s, float3 lit);
};

// ---------------------------------------------------------------------------------------------
// The dungeon's look: warm torches over a cool ambient, fading into fog.

static const float3 AMBIENT_SKY = float3(0.055, 0.065, 0.100);    // light from above (cool)
static const float3 AMBIENT_GROUND = float3(0.030, 0.020, 0.014); // bounce from the floor (warm)
static const float3 FOG_COLOR = float3(0.0116, 0.0100, 0.0137);   // linear; matches the clear colour
static const float FOG_DENSITY = 0.030;
static const float LIGHT_RANGE = 11.0; // metres; a light adds nothing beyond this

float3 ToLinear(float3 c)
{
#ifdef GAUNTLET_TIER_SM3
    return c * c; // close to pow 2.2, and much cheaper on the RSX
#else
    return pow(c, float3(2.2));
#endif
}

// A display colour (a highlight) to the HDR value that tonemaps back to it (DISPLAY_TO_HDR_GLSL).
float3 DisplayToHdr(float3 c)
{
    float3 y = min(pow(max(c, float3(0.0)), float3(2.2)), float3(0.98));
    float3 a = 2.43 * y - 2.51;
    float3 b = 0.59 * y - 0.03;
    float3 k = 0.14 * y;
    return (-b - sqrt(b * b - 4.0 * a * k)) / (2.0 * a) / 1.3;
}

// Gentle per-light flicker so torches feel alive.
float Flicker(float index)
{
    float t = FrameParams.x * 6.0 + index * 17.31;
    return 0.92 + 0.05 * sin(t) + 0.03 * sin(t * 2.71 + 1.3);
}

#ifndef GAUNTLET_TIER_SM3
float ShadowFactor(ObjectData obj, int slot, float3 lightPos, float3 worldPos, float3 N)
{
    if (slot < 0 || slot >= SHADOW_CASTERS || obj.params.x < 0.5)
        return 1.0;

    float far = ShadowParams.x;
    float dist = length(worldPos - lightPos);
    if (dist >= far)
        return 1.0;

    // Push the lookup off the surface to avoid self-shadowing (acne).
    float3 p = worldPos + N * (0.03 + 0.004 * dist);
    float3 d = p - lightPos;
    float3 a = abs(d);
    int face = (a.x >= a.y && a.x >= a.z) ? (d.x > 0.0 ? 0 : 1)
             : (a.y >= a.z)               ? (d.y > 0.0 ? 2 : 3)
                                          : (d.z > 0.0 ? 4 : 5);

    float4 clip = mul(ShadowMtx[slot * 6 + face], float4(p, 1.0));
    float2 uv = clip.xy / clip.w * 0.5 + 0.5;

    float2 tile = float2(1.0 / 6.0, 1.0 / float(SHADOW_CASTERS));
    float2 texel = ShadowParams.yz;
    float2 cell = float2(float(face), float(slot));
    float2 lo = cell * tile + texel * 1.5;
    float2 hi = (cell + 1.0) * tile - texel * 1.5;
    float2 base = (cell + uv) * tile;
    float ref = length(d) / far - 0.002;

    // Hard shadows (the low setting): one bilinear tap.
    if (ShadowParams.w < 0.5)
        return ShadowMap.SampleCmp(clamp(base, lo, hi), ref);

    // 3x3 bilinear PCF for soft edges, kept inside this face's tile.
    float lit = 0.0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++)
            lit += ShadowMap.SampleCmp(clamp(base + float2(x, y) * texel, lo, hi), ref);
    return lit / 9.0;
}

static const int MAX_LIGHTS_PER_OBJECT = 16;
int LightIndex(ObjectData obj, int i) { return (obj.lightIndices[i >> 2] >> ((i & 3) * 8)) & 255; }
#endif

// One light on a point. Slightly wrapped diffuse keeps the low-poly shapes readable, and every
// light eases to exactly zero at LIGHT_RANGE: the inverse-square tails of many torches would
// otherwise add up into a flat wash over the whole level.
float3 ShadeLight(Light light, float flicker, float3 worldPos, float3 N, float3 albedo, float shadow)
{
    float3 toLight = light.position - worldPos;
    float dist = length(toLight);
    float3 L = toLight / max(dist, 0.0001);

    float NdotL = saturate((dot(N, L) + 0.15) / 1.15);
    float attenuation = 1.0 / (light.constant + light.linear_cutoff * dist + light.quadratic_outerCutoff * dist * dist);
    float q = dist * dist / (LIGHT_RANGE * LIGHT_RANGE);
    float window = saturate(1.0 - q * q); // 1 - (dist / range)^4
    attenuation *= window * window;
    return albedo * NdotL * light.color * light.intensity * attenuation * flicker * shadow;
}

float3 ShadeLights(ObjectData obj, float3 worldPos, float3 N, float3 albedo)
{
    float3 Lo = 0.0;
#ifdef GAUNTLET_TIER_SM3
    // The object's own few lights, unrolled, all of them: an empty slot adds nothing, and the
    // RSX's compiler is slow with branches. No torch shadows here yet: picking the cube face's
    // matrix is a variable index too.
    [ForceUnroll]
    for (int i = 0; i < SM3_OBJECT_LIGHTS; i++)
        Lo += ShadeLight(ObjectLights[i], 1.0, worldPos, N, albedo, 1.0);
#else
    // The lights whose range reaches this object (the renderer finds them, up to 16, packed four
    // to an int). All of them, not the nearest few, so neighbouring objects never show seams.
    int count = min(int(obj.params.y + 0.5), MAX_LIGHTS_PER_OBJECT);
    for (int i = 0; i < count; i++)
    {
        int index = LightIndex(obj, i);
        Light light = Lights[index];
        // Beyond its range a light adds nothing: skip its shadow lookups too.
        if (length(light.position - worldPos) < LIGHT_RANGE)
        {
            float shadow = lerp(1.0, ShadowFactor(obj, light.shadowMapIndex, light.position, worldPos, N), light.shadowStrength);
            Lo += ShadeLight(light, Flicker(float(index)), worldPos, N, albedo, shadow);
        }
    }
#endif
    return Lo;
}

// ---------------------------------------------------------------------------------------------
// Dissolve: burns the surface away along value noise as Dissolve goes from 0 to 1, with a hot
// DissolveEdge the pipeline's bloom picks up.

float Hash3(float3 p)
{
    p = frac(p * 0.3183099 + 0.1);
    p *= 17.0;
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float ValueNoise(float3 p)
{
    float3 i = floor(p);
    float3 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(lerp(Hash3(i), Hash3(i + float3(1, 0, 0)), f.x),
                     lerp(Hash3(i + float3(0, 1, 0)), Hash3(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(Hash3(i + float3(0, 0, 1)), Hash3(i + float3(1, 0, 1)), f.x),
                     lerp(Hash3(i + float3(0, 1, 1)), Hash3(i + float3(1, 1, 1)), f.x), f.y), f.z);
}

float DissolveEdgeAmount(float3 worldPos)
{
#ifdef GAUNTLET_TIER_SM3
    // The noise costs some 200 instructions on the RSX: there, the surface just fades out of
    // existence along a cheap pattern until it has a noise texture to read.
    if (Dissolve <= 0.0)
        return 0.0;
    float n = frac(sin(dot(floor(worldPos * 8.0), float3(12.9898, 78.233, 37.719))) * 43758.5453);
    if (n < Dissolve * 1.05)
        discard;
    return 1.0 - smoothstep(0.0, 0.08, n - Dissolve * 1.05);
#else
    if (Dissolve <= 0.0)
        return 0.0;
    float n = ValueNoise(worldPos * 5.0) * 0.7 + ValueNoise(worldPos * 13.0) * 0.3;
    if (n < Dissolve * 1.05)
        discard;
    return 1.0 - smoothstep(0.0, 0.08, n - Dissolve * 1.05);
#endif
}

// ---------------------------------------------------------------------------------------------
// The lit pixel: a surface under the dungeon's lights.

float4 ShadeLit<S : ISurface>(Interpolants v)
{
    float burn = DissolveEdgeAmount(v.worldPos);
    ObjectData obj = GetObjectData(v);

    SurfaceInput i;
    i.worldPos = v.worldPos;
    i.normal = normalize(v.normal);
    i.view = CameraForward();
    i.uv = v.uv;
    i.color = v.color;

    Surface s = S.evaluate(i);
    float3 albedo = ToLinear(s.albedo) * s.tint;
    float3 N = i.normal;

    float3 color = albedo * lerp(AMBIENT_GROUND, AMBIENT_SKY, N.y * 0.5 + 0.5);
    color += ShadeLights(obj, i.worldPos, N, albedo);
    color = S.finish(i, s, color) + s.emission;

    float fog = 1.0 - exp(-FOG_DENSITY * v.viewDist);
    color = lerp(color, FOG_COLOR, fog);
    color = lerp(color, DisplayToHdr(obj.highlight.rgb), obj.highlight.a);
    return float4(color + DissolveEdge.rgb * burn * 6.0, s.alpha);
}
