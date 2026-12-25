#pragma language slang
// Molten rock in a pit: a bright, creamy flow of orange and yellow with soft, slowly drifting
// patches of cooler skin, flecks of darker crust, and bubbles that swell and pop. Self-lit, so
// it needs no lights; the hottest parts are above 1 so the pipeline's bloom catches them.
#pragma property Deep color (0.78, 0.2, 0.02, 1)
#pragma property Hot color (1, 0.45, 0.05, 1)
#pragma property Bright color (1, 0.72, 0.18, 1)
#pragma property Core color (1, 0.9, 0.55, 1)
#pragma property Glow float 0.8 range(0, 10)
#pragma property FlowSpeed float 0.1 range(0, 1)
#pragma property Scale float 0.32 range(0.1, 3)
#pragma property Heave float 0.04 range(0, 0.3)
#pragma property Bubbles float 1 range(0, 3)
#pragma fallback color Hot
#pragma fallback lighting none

#include "Gauntlet.slang"

struct LavaVertex
{
    float4 clip : SV_Position;
    float3 world : POSITION1;
};

[shader("vertex")]
LavaVertex vertexMain(StaticVertex v)
{
    float4 world = mul(mul(WorldMtx, MeshMtx), float4(v.position, 1.0));
    // A slow swell across the surface.
    world.y += sin(world.x * 0.9 + Time() * 1.3) * sin(world.z * 0.7 - Time()) * Heave;

    LavaVertex o;
    o.world = world.xyz;
    o.clip = mul(ViewProjMtx, world);
    return o;
}

float Hash(float2 p)
{
    p = frac(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return frac(p.x * p.y);
}

float Noise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), f.x),
                lerp(Hash(i + float2(0, 1)), Hash(i + float2(1, 1)), f.x), f.y);
}

// Shader Model 3 (the RSX) gets a lighter flow: fewer octaves and one level of warping.
#ifdef GAUNTLET_TIER_SM3
static const int OCTAVES = 2;
#else
static const int OCTAVES = 4;
#endif

float Fbm(float2 p)
{
    float v = 0.0;
    float a = 0.5;
    [ForceUnroll]
    for (int i = 0; i < OCTAVES; i++)
    {
        v += Noise(p) * a;
        p = p * 2.03 + float2(1.7, 9.2);
        a *= 0.5;
    }
    return v;
}

// Bubbles on a grid: each swells into a bright dome, then pops into a ring that fades.
float Bubble(float2 p, float t)
{
    float2 cell = floor(p);
    float2 f = frac(p) - 0.5;
    float h = Hash(cell + 41.0);
    float period = 3.0 + h * 5.0;
    float phase = frac(t / period + h * 7.0);
    float2 centre = (float2(Hash(cell + 5.0), Hash(cell + 9.0)) - 0.5) * 0.5;
    float r = length(f - centre);
    float grow = smoothstep(0.0, 0.85, phase);
    float dome = (1.0 - smoothstep(0.0, 0.16 * grow, r)) * step(phase, 0.88) * grow;
    float popT = saturate((phase - 0.88) / 0.12);
    float ring = (1.0 - smoothstep(0.0, 0.04, abs(r - 0.22 * popT - 0.04))) * step(0.88, phase) * (1.0 - popT);
    return (dome * 0.5 + ring) * step(h, 0.45); // most cells have none
}

[shader("fragment")]
float4 pixelMain(LavaVertex v) : SV_Target
{
    float2 p = v.world.xz * Scale;
    float time = Time();
    float t = time * FlowSpeed;

    // A slow, folding flow: the domain warped by itself.
#ifdef GAUNTLET_TIER_SM3
    float2 q = float2(Noise(p + float2(t, 0.0)), Noise(p + float2(5.2, 1.3) - float2(0.0, t)));
    float2 r = q;
    float n = Fbm(p + 1.6 * r);
    float mottle = Noise(p * 4.0 + r * 2.0 - t * 0.6);
#else
    float2 q = float2(Fbm(p + float2(t, 0.0)), Fbm(p + float2(5.2, 1.3) - float2(0.0, t)));
    float2 r = float2(Fbm(p + 1.8 * q + float2(1.7, 9.2) + 0.15 * t), Fbm(p + 1.8 * q + float2(8.3, 2.8) - 0.12 * t));
    float n = Fbm(p + 1.6 * r);
    float mottle = Fbm(p * 4.0 + r * 2.0 - t * 0.6);
#endif

    // Cooler skin drifts over it in soft patches; fine mottling breaks the patches up.
    float skin = smoothstep(0.34, 0.66, n) * (0.55 + 0.45 * mottle);
    // Small flecks of darker crust riding the skin.
    float fleck = smoothstep(0.72, 0.8, Noise(p * 14.0 + r * 6.0)) * skin;

    float heat = 1.0 - skin * 0.8 - fleck * 0.35 + (mottle - 0.5) * 0.3;
#ifndef GAUNTLET_TIER_SM3
    heat += Bubble(p * 2.2 + q * 0.6, time) * 0.45 * Bubbles; // no bubbles on SM3
#endif
    heat *= 0.95 + 0.05 * sin(time * 1.6 + n * 9.0);

    float3 color = lerp(DisplayToHdr(Deep.rgb), DisplayToHdr(Hot.rgb), smoothstep(0.05, 0.5, heat));
    color = lerp(color, DisplayToHdr(Bright.rgb), smoothstep(0.6, 0.95, heat));
    color = lerp(color, DisplayToHdr(Core.rgb), smoothstep(0.9, 1.15, heat));
    color *= Glow * (0.7 + 0.6 * smoothstep(0.5, 1.1, heat));
    return float4(color, 1.0);
}
