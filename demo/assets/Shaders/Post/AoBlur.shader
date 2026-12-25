#pragma language slang
// ForwardPipeline's ambient occlusion blur, one direction at a time: smooths the noise out of the
// occlusion (Source) without bleeding it across edges, by skipping samples at another depth
// (SceneDepth, the scene's depth buffer).
#pragma property Source texture white
#pragma property SceneDepth texture white
#pragma property Direction color (1, 0, 0, 0)

#include "Gauntlet.slang"
TEXEL_SIZE_UNIFORM(Source)

[shader("vertex")]
BlitVertex vertexMain(BlitInput i) { return Blit(i); }

float Distance(float2 uv) { return DepthToDistance(SceneDepth.Sample(uv).r); }

[shader("fragment")]
float4 pixelMain(BlitVertex v) : SV_Target
{
    float2 step = Direction.xy * TexelSize(Source);
    float depth = Distance(v.uv);
    float sum = 0.0;
    float weight = 0.0;
    [ForceUnroll]
    for (int i = -3; i <= 3; i++)
    {
        float2 uv = v.uv + step * float(i);
        float d = Distance(uv);
        float w = (1.0 - abs(float(i)) / 4.0) * max(0.0, 1.0 - abs(d - depth) / max(0.25, depth * 0.03));
        sum += Source.Sample(uv).r * w;
        weight += w;
    }
    float ao = weight > 0.0 ? sum / weight : 1.0;
    return float4(ao, ao, ao, 1.0);
}
