#pragma language slang
// Bloom, first step: keeps what is brighter than Threshold (in scene HDR, before exposure),
// downsampled with four bilinear taps.
#pragma property Source texture black
#pragma property Threshold float 0.75 range(0, 4)
#pragma property Knee float 0.4 range(0, 1)

#include "Gauntlet.slang"
TEXEL_SIZE_UNIFORM(Source)

[shader("vertex")]
BlitVertex vertexMain(BlitInput i) { return Blit(i); }

[shader("fragment")]
float4 pixelMain(BlitVertex v) : SV_Target
{
    float2 texel = TexelSize(Source);
    float3 c = Source.Sample(v.uv + texel * float2(-0.5, -0.5)).rgb
             + Source.Sample(v.uv + texel * float2( 0.5, -0.5)).rgb
             + Source.Sample(v.uv + texel * float2(-0.5,  0.5)).rgb
             + Source.Sample(v.uv + texel * float2( 0.5,  0.5)).rgb;
    c *= 0.25;

    // Soft knee: fades in around the threshold instead of cutting.
    float brightness = max(c.r, max(c.g, c.b));
    float soft = clamp(brightness - Threshold + Knee, 0.0, 2.0 * Knee);
    soft = soft * soft / (4.0 * Knee + 0.0001);
    float weight = max(soft, brightness - Threshold) / max(brightness, 0.0001);

    return float4(c * weight, 1.0);
}
