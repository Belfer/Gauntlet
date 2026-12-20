// Molten rock in a pit: dark crust plates drift on a domain-warped flow, split along glowing
// seams and melt away in hot currents; bubbles swell and pop. Self-lit, so it needs no lights;
// the bright parts are well above 1 so the pipeline's bloom catches them.
// @property Hot color (1, 0.32, 0.05, 1)
// @property Core color (1, 0.78, 0.35, 1)
// @property Crust color (0.16, 0.05, 0.035, 1)
// @property Glow float 1.15 range(0, 10)
// @property FlowSpeed float 0.12 range(0, 1)
// @property Scale float 0.45 range(0.1, 3)
// @property Heave float 0.04 range(0, 0.3)
// @property Bubbles float 1 range(0, 3)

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

// Distance to the nearest cell edge of a drifting Voronoi pattern (x) and that cell's id (y).
vec2 Plates(vec2 p, float t)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 nearest = vec2(0.0);
    vec2 nearestCell = vec2(0.0);
    float best = 8.0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++)
        {
            vec2 cell = vec2(x, y);
            vec2 h = vec2(Hash(i + cell), Hash(i + cell + 17.0));
            vec2 o = cell + 0.5 + 0.38 * sin(t * 0.6 + 6.2831 * h) - f;
            float d = dot(o, o);
            if (d < best) { best = d; nearest = o; nearestCell = i + cell; }
        }
    float edge = 8.0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++)
        {
            vec2 cell = vec2(x, y);
            vec2 h = vec2(Hash(i + cell), Hash(i + cell + 17.0));
            vec2 o = cell + 0.5 + 0.38 * sin(t * 0.6 + 6.2831 * h) - f;
            if (dot(o - nearest, o - nearest) > 0.0001)
                edge = min(edge, dot(0.5 * (nearest + o), normalize(o - nearest)));
        }
    return vec2(edge, Hash(nearestCell + 3.1));
}

// Bubbles on a grid: each swells, then pops into a bright ring that fades. 0 where there is none.
float Bubble(vec2 p, float t)
{
    vec2 cell = floor(p);
    vec2 f = fract(p) - 0.5;
    float h = Hash(cell + 41.0);
    if (h > 0.55)
        return 0.0; // most cells have none
    float period = 2.5 + h * 4.0;
    float phase = fract(t / period + h * 7.0);
    vec2 centre = (vec2(Hash(cell + 5.0), Hash(cell + 9.0)) - 0.5) * 0.5;
    float r = length(f - centre);
    float grow = smoothstep(0.0, 0.8, phase);
    float dome = (1.0 - smoothstep(0.0, 0.22 * grow, r)) * step(phase, 0.85) * grow; // swelling
    float popT = clamp((phase - 0.85) / 0.15, 0.0, 1.0);
    float ring = (1.0 - smoothstep(0.0, 0.05, abs(r - 0.25 * popT - 0.05))) * step(0.85, phase) * (1.0 - popT); // pop
    return dome * 0.6 + ring * 1.4;
}

void main()
{
    vec2 p = Frag_World.xz * Scale;
    float t = Frag_Time * FlowSpeed;

    // Warp the domain with itself so the flow folds and swirls.
    vec2 q = vec2(Fbm(p + vec2(t, 0.0)), Fbm(p + vec2(5.2, 1.3) - vec2(0.0, t)));
    float n = Fbm(p + 2.2 * q + vec2(0.6 * t, -0.4 * t));

    // Crust plates riding the flow; their seams glow, and hot currents melt them away.
    vec2 plates = Plates(p * 1.6 + q * 1.2, Frag_Time * FlowSpeed * 4.0);
    float seam = 1.0 - smoothstep(0.0, 0.035 + 0.04 * n, plates.x);
    float molten = smoothstep(0.6, 0.8, n);
    float crust = (1.0 - molten) * (0.75 + 0.25 * plates.y);

    float cracks = pow(1.0 - abs(Noise(p * 3.0 + q * 4.0 + t) * 2.0 - 1.0), 10.0) * crust;
    float heat = clamp(molten + seam * crust * 0.8 + cracks * 0.25, 0.0, 1.0);
    heat += Bubble(p * 1.3 + q * 0.5, Frag_Time) * Bubbles;
    heat *= 0.88 + 0.12 * sin(Frag_Time * 2.0 + n * 12.0);

    // Crust is dark and dull; heat goes from deep orange to a yellow-white core.
    vec3 crustColor = DisplayToHdr(Crust.rgb) * (0.7 + 0.6 * plates.y);
    vec3 hot = mix(Hot.rgb, Core.rgb, smoothstep(0.85, 1.4, heat)) * Glow;
    vec3 color = mix(crustColor, hot, clamp(heat, 0.0, 1.0)) + Core.rgb * Glow * max(heat - 1.0, 0.0);
    Out_Color = vec4(color, 1.0);
}
#endif
