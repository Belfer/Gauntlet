#pragma language slang
#pragma property Albedo texture white

// SimpleLit with a warm rim light, so pickups read against the dark.
#include "Gauntlet.slang"

struct GlowSimpleLit : ISurface
{
    static Surface evaluate(SurfaceInput i) { return MakeSurface(Albedo.Sample(i.uv)); }

    static float3 finish(SurfaceInput i, Surface s, float3 lit)
    {
        float rim = pow(1.0 - max(dot(i.normal, -i.view), 0.0), 3.0);
        return lit + rim * float3(1.0, 0.55, 0.15) * 0.6;
    }
};

[shader("vertex")]
Interpolants vertexMain(StaticVertex v) { return TransformStatic(v); }

[shader("fragment")]
float4 pixelMain(Interpolants v) : SV_Target { return ShadeLit<GlowSimpleLit>(v); }
