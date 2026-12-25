#pragma language slang
// Rock lining a lava pit: SimpleLit, scorched dark basalt glowing hot towards the lava below.
// The glow fades with height above LavaLevel (world y of the lava surface), breaks up along
// slowly crawling veins, and is well above 1 near the bottom so the pipeline's bloom catches it.
#pragma property Albedo texture white
#pragma property Hot color (1, 0.3, 0.05, 1)
#pragma property Glow float 2.6 range(0, 10)
#pragma property LavaLevel float -1.8 range(-10, 10)
#pragma property Reach float 0.16 range(0.02, 2)
#pragma fallback texture Albedo

#include "Gauntlet.slang"

struct LavaRock : ISurface
{
    static Surface evaluate(SurfaceInput i)
    {
        Surface s = MakeSurface(Albedo.Sample(i.uv));
        float t = Time();
        float above = max(i.worldPos.y - LavaLevel, 0.0);

        // Scorched basalt: dark all the way down, and darker and redder towards the heat.
        float scorch = 1.0 - smoothstep(0.0, Reach * 8.0, above);
        s.tint = lerp(float3(0.26, 0.2, 0.18), float3(0.16, 0.07, 0.05), scorch);

        // Heat rising off the lava: an even glow near the surface, then veins further up.
        float3 p = i.worldPos * float3(2.2, 1.4, 2.2) + float3(0.0, -t * 0.35, 0.0);
#ifdef GAUNTLET_TIER_SM3
        // Value noise is too much for the RSX on top of the lights: crossed sine waves instead.
        float wave = sin(p.x * 2.1 + sin(p.z * 1.7 + p.y)) * sin(p.z * 1.9 + sin(p.x * 1.3 - p.y));
        float veins = pow(1.0 - abs(wave), 6.0);
#else
        float veins = pow(1.0 - abs(ValueNoise(p) * 2.0 - 1.0), 6.0);
#endif
        float swell = 0.75 + 0.25 * sin(t * 1.7 + i.worldPos.x * 1.3 + i.worldPos.z * 0.9);
        float heat = exp(-above / Reach) * swell + veins * (1.0 - smoothstep(0.0, Reach * 4.0, above)) * 0.35;
        s.emission = DisplayToHdr(Hot.rgb) * Glow * heat;
        return s;
    }

    static float3 finish(SurfaceInput i, Surface s, float3 lit) { return lit; }
};

[shader("vertex")]
Interpolants vertexMain(StaticVertex v) { return TransformStatic(v); }

[shader("fragment")]
float4 pixelMain(Interpolants v) : SV_Target { return ShadeLit<LavaRock>(v); }
