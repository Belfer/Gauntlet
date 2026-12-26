// What the stock particle shaders share (ParticleUnlit, ParticleAdditive, ParticleLit). A particle
// quad reaches the shader as mesh vertices: its colour (start colour times the colour over its
// life) in the vertex colour, its flipbook frame in the UVs and a normal facing the camera. A
// shader of your own can read them the same way; whether it's lit is up to it.
#pragma property Albedo texture white
#pragma property Tint color (1, 1, 1, 1)
#pragma property Intensity float 1 range(0, 16)
#pragma property Softness float 1 range(0, 1)
#pragma cull none
#pragma fallback texture Albedo
#pragma fallback color Tint
#pragma fallback vertexcolor on
#include "Gauntlet.slang"

// Softness fades the quad to a round dot towards its edges (0: the texture's own alpha alone).
// For a flipbook, leave it at 0 and let the frames' alpha shape them.
float ParticleMask(float2 uv)
{
    float d = length(uv * 2.0 - 1.0);
    float m = saturate(1.0 - d);
    return lerp(1.0, m * m * (3.0 - 2.0 * m), Softness);
}

// The particle's colour as a texture stores it (display colour, alpha).
float4 ParticleColor(Interpolants v)
{
    float4 c = Albedo.Sample(v.uv) * v.color * Tint;
    c.a *= ParticleMask(v.uv);
    return c;
}

float ParticleFog(Interpolants v) { return 1.0 - exp(-FOG_DENSITY * v.viewDist); }
