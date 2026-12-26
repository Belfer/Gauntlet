#pragma language slang
#pragma blend alpha
#pragma fallback lighting none
// Particles that aren't lit, alpha blended: smoke, dust, dark wisps. Their colour is the texture
// times their own colour and Tint, brightened by Intensity.
#include "ParticleCommon.slang"

[shader("vertex")]
Interpolants vertexMain(StaticVertex v) { return TransformStatic(v); }

[shader("fragment")]
float4 pixelMain(Interpolants v) : SV_Target
{
    float4 c = ParticleColor(v);
    float3 color = lerp(DisplayToHdr(c.rgb) * Intensity, FOG_COLOR, ParticleFog(v));
    return float4(color, c.a);
}
