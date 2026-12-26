#pragma language slang
#pragma blend alpha
// Particles lit by the dungeon's lights and their shadows, alpha blended: smoke and dust that a
// torch catches. The quad faces the camera, so it's lit as a surface turned to the viewer.
#include "ParticleCommon.slang"

struct ParticleSurface : ISurface
{
    static Surface evaluate(SurfaceInput i)
    {
        float4 c = Albedo.Sample(i.uv) * i.color * Tint;
        c.a *= ParticleMask(i.uv);
        return MakeSurface(c);
    }

    // Intensity scales the lit colour (1: as lit).
    static float3 finish(SurfaceInput i, Surface s, float3 lit) { return lit * Intensity; }
};

[shader("vertex")]
Interpolants vertexMain(StaticVertex v) { return TransformStatic(v); }

[shader("fragment")]
float4 pixelMain(Interpolants v) : SV_Target { return ShadeLit<ParticleSurface>(v); }
