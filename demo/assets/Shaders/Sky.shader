#pragma language slang
// The night sky above the roofless levels: a gradient, a violet band low down, twinkling stars and
// the moon. ForwardPipeline draws it with RenderContext.drawSky after the opaque geometry, so it
// only fills what nothing else covered. Horizon matches the Background Color setting and the
// fog of the lit shaders, so distant walls melt into it.
#pragma property Horizon color (0.110, 0.100, 0.120, 1)
#pragma property Zenith color (0.020, 0.028, 0.070, 1)
#pragma property MoonDirection vector (-0.45, 0.55, 0.70, 0)

#include "Gauntlet.slang"

struct SkyVertex
{
    float4 clip : SV_Position;
    float3 dir : TEXCOORD0; // w is 1, so this interpolates linearly in screen space
};

[shader("vertex")]
SkyVertex vertexMain(BlitInput i)
{
    // The blit triangle, just in front of the far plane.
    float2 pos = BlitCorner(i) * 2.0 - 1.0;
    SkyVertex o;
    o.clip = float4(pos, 0.99999, 1.0);
    float4 far = mul(Inverse(ViewProjMtx), float4(pos, 1.0, 1.0));
    o.dir = far.xyz / far.w - CameraPosition();
    return o;
}

float Hash(float3 p)
{
    p = frac(p * 0.3183099 + 0.1);
    p *= 17.0;
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
}

[shader("fragment")]
float4 pixelMain(SkyVertex v) : SV_Target
{
    float3 dir = normalize(v.dir);
    float up = saturate(dir.y);

    float3 color = lerp(Horizon.rgb, Zenith.rgb, pow(up, 0.6));

    // A faint violet band low in the sky.
    color += float3(0.05, 0.02, 0.08) * exp(-abs(dir.y - 0.12) * 9.0);

    // Stars: one candidate per cell, soft dot, slow twinkle.
    float3 cell = floor(dir * 140.0);
    float h = Hash(cell);
    if (h > 0.985)
    {
        float3 center = (cell + 0.5 + (float3(Hash(cell + 1.7), Hash(cell + 3.1), Hash(cell + 5.3)) - 0.5) * 0.6) / 140.0;
        float d = length(dir - normalize(center)) * 140.0;
        float twinkle = 0.6 + 0.4 * sin(Time() * (1.0 + h * 3.0) + h * 40.0);
        color += float3(0.85, 0.85, 1.0) * smoothstep(0.35, 0.0, d) * twinkle * smoothstep(0.0, 0.25, up);
    }

    // Moon disc and glow.
    float m = dot(dir, normalize(MoonDirection.xyz));
    color += float3(0.90, 0.88, 0.80) * smoothstep(0.9988, 0.9993, m);
    color += float3(0.20, 0.22, 0.32) * pow(max(m, 0.0), 64.0) * 0.6;

    return float4(DisplayToHdr(color), 1.0);
}
