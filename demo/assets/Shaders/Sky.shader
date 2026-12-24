// meta: {"format":2,"uuid":"91a1c1b5-f495-4dc3-98f1-25dd4b444aa1","type":"Shader","version":1}
// The night sky above the roofless levels: a gradient, a violet band low down, twinkling stars and
// the moon. ForwardPipeline draws it with RenderContext.drawSky after the opaque geometry, so it
// only fills what nothing else covered. Horizon matches the Background Color setting and the
// fog of the lit shaders, so distant walls melt into it.
#pragma property Horizon color (0.110, 0.100, 0.120, 1)
#pragma property Zenith color (0.020, 0.028, 0.070, 1)
#pragma property MoonDirection vector (-0.45, 0.55, 0.70, 0)

layout (std140) uniform ConstantBuffer
{
    mat4 ViewMtx;
    mat4 ProjMtx;
    mat4 ViewProjMtx;
    vec4 FrameParams; // x: time (s), y: viewport width, z: viewport height
};

#ifdef VERTEX
out vec3 Frag_Dir; // w is 1, so this interpolates linearly in screen space

void main()
{
    // One triangle that covers the screen, just in front of the far plane.
    vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    gl_Position = vec4(pos, 0.99999, 1.0);

    vec4 far = inverse(ViewProjMtx) * vec4(pos, 1.0, 1.0);
    vec3 camera = inverse(ViewMtx)[3].xyz;
    Frag_Dir = far.xyz / far.w - camera;
}
#endif

#ifdef PIXEL
in vec3 Frag_Dir;

layout (location = 0) out vec4 Out_Color;

float Hash(vec3 p)
{
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

void main()
{
    vec3 dir = normalize(Frag_Dir);
    float up = clamp(dir.y, 0.0, 1.0);

    vec3 color = mix(Horizon.rgb, Zenith.rgb, pow(up, 0.6));

    // A faint violet band low in the sky.
    color += vec3(0.05, 0.02, 0.08) * exp(-abs(dir.y - 0.12) * 9.0);

    // Stars: one candidate per cell, soft dot, slow twinkle.
    vec3 cell = floor(dir * 140.0);
    float h = Hash(cell);
    if (h > 0.985)
    {
        vec3 center = (cell + 0.5 + (vec3(Hash(cell + 1.7), Hash(cell + 3.1), Hash(cell + 5.3)) - 0.5) * 0.6) / 140.0;
        float d = length(dir - normalize(center)) * 140.0;
        float twinkle = 0.6 + 0.4 * sin(FrameParams.x * (1.0 + h * 3.0) + h * 40.0);
        color += vec3(0.85, 0.85, 1.0) * smoothstep(0.35, 0.0, d) * twinkle * smoothstep(0.0, 0.25, up);
    }

    // Moon disc and glow.
    float m = dot(dir, normalize(MoonDirection.xyz));
    color += vec3(0.90, 0.88, 0.80) * smoothstep(0.9988, 0.9993, m);
    color += vec3(0.20, 0.22, 0.32) * pow(max(m, 0.0), 64.0) * 0.6;

    Out_Color = vec4(DisplayToHdr(color), 1.0);
}
#endif
