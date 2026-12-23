// meta: {"format":2,"uuid":"111ea3e8-54c8-4a24-b57b-2a0f929392c8","type":"Shader","version":1}
// The last pass of ForwardPipeline: ambient occlusion, bloom, tonemap, vignette, the gloom of the Deep, a colour
// tint (a blood moon's red), and an outline around the renderers in the outline mask.
#pragma property Source texture black
#pragma property Bloom texture black
#pragma property OutlineMask texture black
#pragma property Occlusion texture white
#pragma property OcclusionStrength float 0 range(0, 1)
#pragma property DebugView float 0 range(0, 2)
#pragma property Exposure float 1.3 range(0.2, 4)
#pragma property BloomIntensity float 0.9 range(0, 3)
#pragma property Vignette float 0.35 range(0, 1)
#pragma property OutlineColor color (1, 0.8, 0.45, 1)
#pragma property OutlineWidth float 3 range(0, 6)
#pragma property Gloom float 0 range(0, 1)
#pragma property GloomRadius float 0.3 range(0.05, 1)
#pragma property GloomFocus color (0.5, 0.5, 1.78, 0)
#pragma property Tint color (1, 1, 1, 0)

#ifdef VERTEX
out vec2 Frag_UV;

void main()
{
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    Frag_UV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
#endif

#ifdef PIXEL
layout (std140) uniform ConstantBuffer
{
    mat4 ViewMtx;
    mat4 ProjMtx;
    mat4 ViewProjMtx;
    vec4 FrameParams; // x: time (s), y: viewport width, z: viewport height
};

in vec2 Frag_UV;
layout (location = 0) out vec4 Out_Color;

// ACES filmic curve (Narkowicz fit): keeps highlights warm instead of washing out.
vec3 Tonemap(vec3 x)
{
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

float Outline()
{
    vec2 px = OutlineWidth / vec2(textureSize(OutlineMask, 0));
    float inside = texture(OutlineMask, Frag_UV).r;
    float around = 0.0;
    for (int i = 0; i < 8; i++)
    {
        float a = float(i) * 0.7853982;
        around = max(around, texture(OutlineMask, Frag_UV + vec2(cos(a), sin(a)) * px).r);
    }
    return clamp(around - inside, 0.0, 1.0);
}

void main()
{
    // Ambient occlusion darkens corners and the feet of walls; what glows (torches, lava, spells)
    // is its own light and keeps it.
    vec3 scene = texture(Source, Frag_UV).rgb;
    float glow = smoothstep(0.9, 2.5, dot(scene, vec3(0.299, 0.587, 0.114)));
    float ao = mix(1.0, texture(Occlusion, Frag_UV).r, OcclusionStrength * (1.0 - glow));
    vec3 hdr = scene * ao + texture(Bloom, Frag_UV).rgb * BloomIntensity;
    vec3 color = pow(Tonemap(hdr * Exposure), vec3(1.0 / 2.2));

    vec2 d = Frag_UV - 0.5;
    color *= 1.0 - Vignette * smoothstep(0.2, 0.8, dot(d, d) * 2.0);

    // Gloom: darkness closes in around the hero (GloomFocus: their screen position, xy, and the
    // aspect ratio, z). Bright things, torches, lava and spells, still shine through it.
    vec2 g = (Frag_UV - GloomFocus.xy) * vec2(GloomFocus.z, 1.0);
    float near = 1.0 - smoothstep(GloomRadius * 0.45, GloomRadius * 1.5, length(g));
    float bright = smoothstep(0.28, 0.75, dot(color, vec3(0.299, 0.587, 0.114)));
    float keep = max(near, bright * 0.85);
    color *= mix(1.0, 0.06 + 0.94 * keep, Gloom);
    color = mix(color, color * vec3(0.82, 0.88, 1.12), Gloom * (1.0 - near) * 0.6);

    // Tint: the picture multiplied by Tint.rgb, as much as Tint.a, more towards the edges.
    float edge = smoothstep(0.05, 0.5, dot(d, d) * 2.0);
    color = mix(color, color * Tint.rgb, Tint.a * (0.6 + 0.4 * edge));

    float pulse = 0.75 + 0.25 * sin(FrameParams.x * 5.0);
    color = mix(color, OutlineColor.rgb, Outline() * OutlineColor.a * pulse);

    // Debug views (ForwardPipeline.debugView): 1 the ambient occlusion, 2 the normals it rebuilt
    // from depth (both in Occlusion).
    if (DebugView > 0.5)
        color = texture(Occlusion, Frag_UV).rgb;

    Out_Color = vec4(color, 1.0);
}
#endif
