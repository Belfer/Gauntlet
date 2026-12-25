#pragma language slang
// ForwardPipeline's ambient occlusion: how much of the hemisphere above each pixel is shut in by
// the geometry around it, from the scene's depth buffer (SceneDepth, RenderContext.depth). White
// is open, darker is tucked into a corner, under a ledge or at the foot of a wall.
#pragma property SceneDepth texture white
#pragma property Radius float 0.9 range(0.1, 3)
#pragma property Power float 1.6 range(0.5, 4)
#pragma property Bias float 0.06 range(0, 0.5)
#pragma property ShowNormals float 0 range(0, 1)

#include "Gauntlet.slang"
TEXEL_SIZE_UNIFORM(SceneDepth)

#ifdef GAUNTLET_TIER_SM3
static const int SAMPLES = 4; // the RSX runs out of registers with more
#else
static const int SAMPLES = 12;
#endif

[shader("vertex")]
BlitVertex vertexMain(BlitInput i) { return Blit(i); }

// The distance from the camera stored at uv; 0 for the sky (nothing drawn there).
float Distance(float2 uv)
{
    float d = SceneDepth.Sample(uv).r;
    return d >= 0.99999 ? 0.0 : DepthToDistance(d);
}

// A point in view space from a screen position and its distance.
float3 ViewPosition(float2 uv, float depth)
{
    float2 ndc = uv * 2.0 - 1.0;
    return float3(ndc.x / ProjMtx[0][0], ndc.y / ProjMtx[1][1], -1.0) * depth;
}

// The neighbour on whichever side is nearer in depth, so edges don't bend the normal.
float3 Neighbour(float2 uv, float2 offset, float3 pos)
{
    float da = Distance(uv + offset);
    float db = Distance(uv - offset);
    float3 a = da > 0.0 ? ViewPosition(uv + offset, da) - pos : float3(1e5);
    float3 b = db > 0.0 ? pos - ViewPosition(uv - offset, db) : float3(1e5);
    return abs(a.z) < abs(b.z) ? a : b;
}

[shader("fragment")]
float4 pixelMain(BlitVertex v) : SV_Target
{
    float depth = Distance(v.uv);
    if (depth <= 0.0)
        return float4(1.0);
    float3 pos = ViewPosition(v.uv, depth);
    float2 texel = TexelSize(SceneDepth);
    float3 n = normalize(cross(Neighbour(v.uv, float2(texel.x, 0.0), pos), Neighbour(v.uv, float2(0.0, texel.y), pos)));
    if (ShowNormals > 0.5)
        return float4(n * 0.5 + 0.5, 1.0);

    // A different turn of the kernel at each pixel (interleaved gradient noise); the blur after
    // this smooths the pattern out.
    float noise = frac(52.9829189 * frac(dot(v.clip.xy, float2(0.06711056, 0.00583715))));
    float angle = noise * 6.2831853;
    float3 seed = float3(cos(angle), sin(angle), 0.0);
    float3 t = normalize(seed - n * dot(seed, n));
    float3 b = cross(n, t);

    float occluded = 0.0;
    [ForceUnroll]
    for (int i = 0; i < SAMPLES; i++)
    {
        // Points in the hemisphere around the normal, more of them close in.
        float f = (float(i) + 0.5) / float(SAMPLES);
        float a = float(i) * 2.3999632;            // golden angle
        float r = sqrt(f);
        float3 h = float3(cos(a) * r, sin(a) * r, sqrt(max(0.0, 1.0 - f)));
        float scale = lerp(0.15, 1.0, f * f);
        float3 p = pos + (t * h.x + b * h.y + n * h.z) * Radius * scale;

        float2 uv = float2(p.x * ProjMtx[0][0], p.y * ProjMtx[1][1]) / -p.z * 0.5 + 0.5;
        float scene = Distance(uv);
        // Geometry in front of the sample point shuts it in, unless it is far in front (a pillar
        // between the camera and the floor does not darken the floor behind it). Nothing there
        // (the sky) shuts nothing in.
        float inFront = step(scene, -p.z - Bias) * step(0.00001, scene);
        float near = smoothstep(0.0, 1.0, Radius / abs(depth - scene));
        occluded += inFront * near;
    }
    float ao = pow(saturate(1.0 - occluded / float(SAMPLES)), Power);
    return float4(ao, ao, ao, 1.0);
}
