#pragma language slang
#pragma blend alpha
#pragma property CoreColor color (0.02, 0, 0.04, 1)
#pragma property RimColor color (0.65, 0.25, 1, 1)
#pragma fallback color RimColor
#pragma fallback lighting none
#pragma fallback opacity 0.8
// Energy orb: a dark core with a swirling rim (violet by default), drawn transparent.
#include "Gauntlet.slang"

[shader("vertex")]
Interpolants vertexMain(StaticVertex v) { return TransformStatic(v); }

[shader("fragment")]
float4 pixelMain(Interpolants v) : SV_Target
{
    float3 N = normalize(v.normal);
    float facing = abs(dot(N, CameraForward()));
    float rim = pow(1.0 - facing, 2.0);
    float t = Time();

    // Bands of energy crawling over the surface.
    float3 p = v.worldPos * 9.0;
    float swirl = sin(p.x + t * 7.0) * sin(p.y - t * 5.0) * sin(p.z + t * 6.0);
    float bands = smoothstep(0.15, 0.9, swirl * 0.5 + 0.5);

    float3 color = lerp(CoreColor.rgb, RimColor.rgb, saturate(rim * 1.4 + bands * 0.35));
    float alpha = clamp(0.55 + 0.35 * rim + 0.2 * bands, 0.0, 0.95);
    return float4(DisplayToHdr(color), alpha);
}
