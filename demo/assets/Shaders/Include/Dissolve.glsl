// Burns a surface away along value noise as Dissolve goes from 0 to 1 (set per renderer, e.g.
// when an enemy dies), with a hot DissolveEdge the pipeline's bloom picks up. Include it in the
// PIXEL part, after "in vec3 Frag_Position;"; it declares its two properties itself.
#pragma property Dissolve float 0 range(0, 1)
#pragma property DissolveEdge color (1, 0.45, 0.15, 1)

float Hash3(vec3 p)
{
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float ValueNoise(vec3 p)
{
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(Hash3(i), Hash3(i + vec3(1, 0, 0)), f.x),
                   mix(Hash3(i + vec3(0, 1, 0)), Hash3(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(Hash3(i + vec3(0, 0, 1)), Hash3(i + vec3(1, 0, 1)), f.x),
                   mix(Hash3(i + vec3(0, 1, 1)), Hash3(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}

float DissolveEdgeAmount()
{
    if (Dissolve <= 0.0)
        return 0.0;
    float n = ValueNoise(Frag_Position * 5.0) * 0.7 + ValueNoise(Frag_Position * 13.0) * 0.3;
    if (n < Dissolve * 1.05)
        discard;
    return 1.0 - smoothstep(0.0, 0.08, n - Dissolve * 1.05);
}
