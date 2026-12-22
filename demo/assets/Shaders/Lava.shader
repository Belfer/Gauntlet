// meta: {"format":2,"uuid":"7b2fafe3-33cb-497f-8c17-614645d5d766","type":"Shader","version":1}
// Molten rock in a pit: a bright, creamy flow of orange and yellow with soft, slowly drifting
// patches of cooler skin, flecks of darker crust, and bubbles that swell and pop. Self-lit, so
// it needs no lights; the hottest parts are above 1 so the pipeline's bloom catches them.
#pragma property Deep color (0.78, 0.2, 0.02, 1)
#pragma property Hot color (1, 0.45, 0.05, 1)
#pragma property Bright color (1, 0.72, 0.18, 1)
#pragma property Core color (1, 0.9, 0.55, 1)
#pragma property Glow float 0.8 range(0, 10)
#pragma property FlowSpeed float 0.1 range(0, 1)
#pragma property Scale float 0.32 range(0.1, 3)
#pragma property Heave float 0.04 range(0, 0.3)
#pragma property Bubbles float 1 range(0, 3)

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

// Bubbles on a grid: each swells into a bright dome, then pops into a ring that fades.
float Bubble(vec2 p, float t)
{
    vec2 cell = floor(p);
    vec2 f = fract(p) - 0.5;
    float h = Hash(cell + 41.0);
    if (h > 0.45)
        return 0.0; // most cells have none
    float period = 3.0 + h * 5.0;
    float phase = fract(t / period + h * 7.0);
    vec2 centre = (vec2(Hash(cell + 5.0), Hash(cell + 9.0)) - 0.5) * 0.5;
    float r = length(f - centre);
    float grow = smoothstep(0.0, 0.85, phase);
    float dome = (1.0 - smoothstep(0.0, 0.16 * grow, r)) * step(phase, 0.88) * grow;
    float popT = clamp((phase - 0.88) / 0.12, 0.0, 1.0);
    float ring = (1.0 - smoothstep(0.0, 0.04, abs(r - 0.22 * popT - 0.04))) * step(0.88, phase) * (1.0 - popT);
    return dome * 0.5 + ring;
}

void main()
{
    vec2 p = Frag_World.xz * Scale;
    float t = Frag_Time * FlowSpeed;

    // A slow, folding flow: the domain warped by itself.
    vec2 q = vec2(Fbm(p + vec2(t, 0.0)), Fbm(p + vec2(5.2, 1.3) - vec2(0.0, t)));
    vec2 r = vec2(Fbm(p + 1.8 * q + vec2(1.7, 9.2) + 0.15 * t), Fbm(p + 1.8 * q + vec2(8.3, 2.8) - 0.12 * t));
    float n = Fbm(p + 1.6 * r);

    // Cooler skin drifts over it in soft patches; fine mottling breaks the patches up.
    float mottle = Fbm(p * 4.0 + r * 2.0 - t * 0.6);
    float skin = smoothstep(0.34, 0.66, n) * (0.55 + 0.45 * mottle);
    // Small flecks of darker crust riding the skin.
    float fleck = smoothstep(0.72, 0.8, Noise(p * 14.0 + r * 6.0)) * skin;

    float heat = 1.0 - skin * 0.8 - fleck * 0.35 + (mottle - 0.5) * 0.3;
    heat += Bubble(p * 2.2 + q * 0.6, Frag_Time) * 0.45 * Bubbles;
    heat *= 0.95 + 0.05 * sin(Frag_Time * 1.6 + n * 9.0);

    vec3 deep = DisplayToHdr(Deep.rgb);
    vec3 hot = DisplayToHdr(Hot.rgb);
    vec3 bright = DisplayToHdr(Bright.rgb);
    vec3 core = DisplayToHdr(Core.rgb);
    vec3 color = mix(deep, hot, smoothstep(0.05, 0.5, heat));
    color = mix(color, bright, smoothstep(0.6, 0.95, heat));
    color = mix(color, core, smoothstep(0.9, 1.15, heat));
    color *= Glow * (0.7 + 0.6 * smoothstep(0.5, 1.1, heat));
    Out_Color = vec4(color, 1.0);
}
#endif
