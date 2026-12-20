// Molten rock: a domain-warped flow that crusts over and cracks open. Self-lit, so it
// needs no lights; the bright parts are well above 1 so the pipeline's bloom catches them.
// @property Hot color (1, 0.32, 0.05, 1)
// @property Crust color (0.16, 0.05, 0.035, 1)
// @property Glow float 1.6 range(0, 10)
// @property FlowSpeed float 0.12 range(0, 1)
// @property Scale float 0.45 range(0.1, 3)
// @property Heave float 0.04 range(0, 0.3)

#ifdef VERTEX
layout (location = 0) in vec3 Position;

layout (std140) uniform ConstantBuffer
{
    mat4 ViewMtx;
    mat4 ProjMtx;
    mat4 ViewProjMtx;
    vec4 FrameParams; // x: time (s), y: viewport width, z: viewport height
};

layout (std140) uniform ModelBuffer
{
    mat4 WorldMtx;
    mat4 MeshMtx;
    ivec4 LightIndices;
    vec4 ModelParams;
    vec4 ModelHighlight;
};

out vec3 Frag_World;
flat out float Frag_Time;

void main()
{
    vec4 world = WorldMtx * MeshMtx * vec4(Position, 1.0);
    // A slow swell across the surface.
    world.y += sin(world.x * 0.9 + FrameParams.x * 1.3) * sin(world.z * 0.7 - FrameParams.x) * Heave;

    Frag_World = world.xyz;
    Frag_Time = FrameParams.x;
    gl_Position = ViewProjMtx * world;
}
#endif

#ifdef PIXEL
in vec3 Frag_World;
flat in float Frag_Time;

layout (location = 0) out vec4 Out_Color;

float Hash(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float Noise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash(i), Hash(i + vec2(1, 0)), f.x),
               mix(Hash(i + vec2(0, 1)), Hash(i + vec2(1, 1)), f.x), f.y);
}

float Fbm(vec2 p)
{
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 4; i++)
    {
        v += Noise(p) * a;
        p = p * 2.03 + vec2(1.7, 9.2);
        a *= 0.5;
    }
    return v;
}

void main()
{
    vec2 p = Frag_World.xz * Scale;
    float t = Frag_Time * FlowSpeed;

    // Warp the domain with itself so the flow folds and swirls.
    vec2 q = vec2(Fbm(p + vec2(t, 0.0)), Fbm(p + vec2(5.2, 1.3) - vec2(0.0, t)));
    float n = Fbm(p + 2.2 * q + vec2(0.6 * t, -0.4 * t));

    float molten = smoothstep(0.5, 0.78, n);
    float cracks = pow(1.0 - abs(Noise(p * 3.0 + q * 4.0 + t) * 2.0 - 1.0), 8.0);
    float heat = clamp(molten + cracks * 0.45, 0.0, 1.0);
    heat *= heat;
    heat *= 0.85 + 0.15 * sin(Frag_Time * 2.0 + n * 12.0);

    vec3 crust = DisplayToHdr(Crust.rgb);
    vec3 color = mix(crust, Hot.rgb * Glow, heat);
    Out_Color = vec4(color, 1.0);
}
#endif
