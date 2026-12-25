#pragma language slang
// Bloom, second step: a 9-tap Gaussian along Direction (run once across, once down).
#pragma property Source texture black
#pragma property Direction vector (1, 0, 0, 0)
#pragma property Spread float 1.5 range(0.5, 4)

#include "Gauntlet.slang"
TEXEL_SIZE_UNIFORM(Source)

[shader("vertex")]
BlitVertex vertexMain(BlitInput i) { return Blit(i); }

static const float WEIGHTS[5] = { 0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216 };

[shader("fragment")]
float4 pixelMain(BlitVertex v) : SV_Target
{
    float2 step = Direction.xy * Spread * TexelSize(Source);
    float3 c = Source.Sample(v.uv).rgb * WEIGHTS[0];
    [ForceUnroll]
    for (int i = 1; i < 5; i++)
    {
        c += Source.Sample(v.uv + step * float(i)).rgb * WEIGHTS[i];
        c += Source.Sample(v.uv - step * float(i)).rgb * WEIGHTS[i];
    }
    return float4(c, 1.0);
}
