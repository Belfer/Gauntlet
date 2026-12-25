#pragma language slang
#pragma property Albedo texture white

// A textured surface under the dungeon's lights, on the shader framework (Gauntlet.slang): the
// vertex, lights, shadows, fog, dissolve and every platform path are the framework's.
#include "Gauntlet.slang"

struct SimpleLit : ISurface
{
    static Surface evaluate(SurfaceInput i)
    {
        return MakeSurface(Albedo.Sample(i.uv));
    }

    static float3 finish(SurfaceInput i, Surface s, float3 lit) { return lit; }
};

[shader("vertex")]
Interpolants vertexMain(StaticVertex v) { return TransformStatic(v); }

[shader("fragment")]
float4 pixelMain(Interpolants v) : SV_Target { return ShadeLit<SimpleLit>(v); }
