#pragma language slang
#pragma blend alpha
#pragma property ShieldColor color (0.35, 0.75, 1, 1)
#pragma property Fade float 1 range(0, 1)
#pragma property Pulse float 0 range(0, 1)
#pragma fallback color ShieldColor
#pragma fallback lighting none
#pragma fallback opacity Fade 0.35
// Force-field bubble: clear in the middle, bright at the rim, with energy bands crawling over it.
// Fade scales the whole bubble (raise and drop); Pulse flashes it when it stops a hit.
#include "Gauntlet.slang"

[shader("vertex")]
Interpolants vertexMain(StaticVertex v) { return TransformStatic(v); }

[shader("fragment")]
float4 pixelMain(Interpolants v) : SV_Target
{
    float3 N = normalize(v.normal);
    float facing = abs(dot(N, CameraForward()));
    float rim = pow(1.0 - facing, 3.0);
    float t = Time();

    // Wavy bands drifting up the bubble.
    float3 p = v.worldPos * 5.0;
    float wave = sin(p.y * 1.4 - t * 3.0 + sin(p.x + t) * 1.5 + sin(p.z - t * 1.3) * 1.5);
    float bands = smoothstep(0.55, 1.0, wave * 0.5 + 0.5);

    float glow = rim * 1.3 + bands * 0.3 + Pulse * (0.25 + rim * 0.6);
    float3 color = ShieldColor.rgb * (0.6 + glow * 1.5);
    float alpha = clamp(0.03 + glow * 0.6, 0.0, 0.85) * Fade;
    return float4(DisplayToHdr(color), alpha);
}
