#pragma language slang
#pragma property Albedo texture white
#pragma property Metal float 0 range(0, 1)
#pragma property MetalTint color (0.9, 0.92, 1, 1)

// A skinned, textured surface with a cool rim and an optional chrome sheen (Metal, set per
// renderer), on the shader framework (Gauntlet.slang): skinning and its platform paths are the
// framework's.
#include "Gauntlet.slang"

struct SkinnedSimpleLit : ISurface
{
    static Surface evaluate(SurfaceInput i)
    {
        return MakeSurface(Albedo.Sample(i.uv));
    }

    // A chrome look (a polished-metal figure) that mirrors a bright sky band and a dark floor,
    // brighter where the character is lit. Kept subtle at full strength.
    static float3 sheen(SurfaceInput i, float3 lit, float3 albedo)
    {
        float3 R = reflect(i.view, i.normal);
        float sky = smoothstep(-0.3, 0.7, R.y);
        float band = exp(-pow((R.y - 0.15) * 7.0, 2.0));
        float3 env = lerp(float3(0.04, 0.035, 0.03), float3(0.75, 0.8, 0.9), sky) + band * float3(1.2, 1.1, 0.95);
        float albedoLum = max(dot(albedo, float3(0.3, 0.59, 0.11)), 0.02);
        float light = clamp(dot(lit, float3(0.3, 0.59, 0.11)) / albedoLum, 0.0, 2.0);
        return env * ToLinear(MetalTint.rgb) * (0.3 + light * 0.9);
    }

    static float3 finish(SurfaceInput i, Surface s, float3 lit)
    {
        // A faint cool rim so characters keep their silhouette in dark areas.
        float rim = pow(1.0 - max(dot(i.normal, -i.view), 0.0), 3.0);
        float3 color = lit + rim * float3(0.30, 0.40, 0.60) * 0.12;
        if (Metal > 0.0)
        {
            color = lerp(color, sheen(i, color, ToLinear(s.albedo)), Metal * 0.7);
            color += rim * ToLinear(MetalTint.rgb) * Metal * 0.5;
        }
        return color;
    }
};

[shader("vertex")]
Interpolants vertexMain(SkinnedVertex v) { return TransformSkinned(v); }

[shader("fragment")]
float4 pixelMain(Interpolants v) : SV_Target { return ShadeLit<SkinnedSimpleLit>(v); }
