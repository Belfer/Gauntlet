#pragma language slang
// The last pass of ForwardPipeline: ambient occlusion, bloom, tonemap, vignette, the gloom of the Deep, a colour
// tint (a blood moon's red), and an outline around the renderers in the outline mask.
#pragma property Source texture black
#pragma property Bloom texture black
#pragma property OutlineMask texture black
#pragma property Occlusion texture white
#pragma property OcclusionStrength float 0 range(0, 1)
#pragma property DebugView float 0 range(0, 2)
#pragma property Exposure float 1.3 range(0.2, 4)
#pragma property BloomIntensity float 0.9 range(0, 3)
#pragma property Vignette float 0.35 range(0, 1)
#pragma property OutlineColor color (1, 0.8, 0.45, 1)
#pragma property OutlineWidth float 3 range(0, 6)
#pragma property Gloom float 0 range(0, 1)
#pragma property GloomRadius float 0.3 range(0.05, 1)
#pragma property GloomFocus color (0.5, 0.5, 1.78, 0)
#pragma property Tint color (1, 1, 1, 0)

#include "Gauntlet.slang"
TEXEL_SIZE_UNIFORM(OutlineMask)

[shader("vertex")]
BlitVertex vertexMain(BlitInput i) { return Blit(i); }

// ACES filmic curve (Narkowicz fit): keeps highlights warm instead of washing out.
float3 Tonemap(float3 x)
{
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

float Outline(float2 uv)
{
    float2 px = OutlineWidth * TexelSize(OutlineMask);
    float inside = OutlineMask.Sample(uv).r;
    float around = 0.0;
    [ForceUnroll]
    for (int i = 0; i < 8; i++)
    {
        float a = float(i) * 0.7853982;
        around = max(around, OutlineMask.Sample(uv + float2(cos(a), sin(a)) * px).r);
    }
    return saturate(around - inside);
}

[shader("fragment")]
float4 pixelMain(BlitVertex v) : SV_Target
{
    // Ambient occlusion darkens corners and the feet of walls; what glows (torches, lava, spells)
    // is its own light and keeps it.
    float3 scene = Source.Sample(v.uv).rgb;
    float glow = smoothstep(0.9, 2.5, dot(scene, float3(0.299, 0.587, 0.114)));
    float ao = lerp(1.0, Occlusion.Sample(v.uv).r, OcclusionStrength * (1.0 - glow));
    float3 hdr = scene * ao + Bloom.Sample(v.uv).rgb * BloomIntensity;
    float3 color = pow(Tonemap(hdr * Exposure), float3(1.0 / 2.2));

    float2 d = v.uv - 0.5;
    color *= 1.0 - Vignette * smoothstep(0.2, 0.8, dot(d, d) * 2.0);

    // Gloom: darkness closes in around the hero (GloomFocus: their screen position, xy, and the
    // aspect ratio, z). Bright things, torches, lava and spells, still shine through it.
    float2 g = (v.uv - GloomFocus.xy) * float2(GloomFocus.z, 1.0);
    float near = 1.0 - smoothstep(GloomRadius * 0.45, GloomRadius * 1.5, length(g));
    float bright = smoothstep(0.28, 0.75, dot(color, float3(0.299, 0.587, 0.114)));
    float keep = max(near, bright * 0.85);
    color *= lerp(1.0, 0.06 + 0.94 * keep, Gloom);
    color = lerp(color, color * float3(0.82, 0.88, 1.12), Gloom * (1.0 - near) * 0.6);

    // Tint: the picture multiplied by Tint.rgb, as much as Tint.a, more towards the edges.
    float edge = smoothstep(0.05, 0.5, dot(d, d) * 2.0);
    color = lerp(color, color * Tint.rgb, Tint.a * (0.6 + 0.4 * edge));

    float pulse = 0.75 + 0.25 * sin(Time() * 5.0);
    color = lerp(color, OutlineColor.rgb, Outline(v.uv) * OutlineColor.a * pulse);

    // Debug views (ForwardPipeline.debugView): 1 the ambient occlusion, 2 the normals it rebuilt
    // from depth (both in Occlusion).
    if (DebugView > 0.5)
        color = Occlusion.Sample(v.uv).rgb;

    return float4(color, 1.0);
}
