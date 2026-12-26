#pragma language slang
#pragma blend additive
#pragma fallback lighting none
// Glowing particles, added to what's behind them: sparks, embers, magic. Unlit; Intensity above
// 1 makes them bloom.
#include "ParticleCommon.slang"

[shader("vertex")]
Interpolants vertexMain(StaticVertex v) { return TransformStatic(v); }

[shader("fragment")]
float4 pixelMain(Interpolants v) : SV_Target
{
    float4 c = ParticleColor(v);
    return float4(DisplayToHdr(c.rgb) * Intensity, c.a * (1.0 - ParticleFog(v)));
}
