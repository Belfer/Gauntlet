// meta: {"format":2,"uuid":"1d78a8a6-4bfe-4dcb-823e-1de3421ed979","type":"Shader","version":1}
// ForwardPipeline's ambient occlusion: how much of the hemisphere above each pixel is shut in by
// the geometry around it, from the scene's depth buffer (SceneDepth, RenderContext.depth). White
// is open, darker is tucked into a corner, under a ledge or at the foot of a wall.
#pragma property SceneDepth texture white
#pragma property Radius float 0.9 range(0.1, 3)
#pragma property Power float 1.6 range(0.5, 4)
#pragma property Bias float 0.06 range(0, 0.5)
#pragma property ShowNormals float 0 range(0, 1)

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
    vec4 FrameParams;
};

in vec2 Frag_UV;
layout (location = 0) out vec4 Out_Color;

#define SAMPLES 12

// The distance from the camera stored at uv; 0 for the sky (nothing drawn there).
float Distance(vec2 uv)
{
    float d = texture(SceneDepth, uv).r;
    if (d >= 0.99999)
        return 0.0;
    return ProjMtx[3][2] / (d * 2.0 - 1.0 + ProjMtx[2][2]);
}

// A point in view space from a screen position and its distance.
vec3 ViewPosition(vec2 uv, float depth)
{
    vec2 ndc = uv * 2.0 - 1.0;
    return vec3(ndc.x / ProjMtx[0][0], ndc.y / ProjMtx[1][1], -1.0) * depth;
}

// The neighbour on whichever side is nearer in depth, so edges don't bend the normal.
vec3 Neighbour(vec2 uv, vec2 offset, vec3 pos)
{
    float da = Distance(uv + offset);
    float db = Distance(uv - offset);
    vec3 a = da > 0.0 ? ViewPosition(uv + offset, da) - pos : vec3(1e5);
    vec3 b = db > 0.0 ? pos - ViewPosition(uv - offset, db) : vec3(1e5);
    return abs(a.z) < abs(b.z) ? a : b;
}

void main()
{
    float depth = Distance(Frag_UV);
    if (depth <= 0.0)
    {
        Out_Color = vec4(1.0);
        return;
    }
    vec3 pos = ViewPosition(Frag_UV, depth);
    vec2 texel = 1.0 / vec2(textureSize(SceneDepth, 0));
    vec3 n = normalize(cross(Neighbour(Frag_UV, vec2(texel.x, 0.0), pos), Neighbour(Frag_UV, vec2(0.0, texel.y), pos)));
    if (ShowNormals > 0.5)
    {
        Out_Color = vec4(n * 0.5 + 0.5, 1.0);
        return;
    }

    // A different turn of the kernel at each pixel (interleaved gradient noise); the blur after
    // this smooths the pattern out.
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float angle = noise * 6.2831853;
    vec3 seed = vec3(cos(angle), sin(angle), 0.0);
    vec3 t = normalize(seed - n * dot(seed, n));
    vec3 b = cross(n, t);

    float occluded = 0.0;
    for (int i = 0; i < SAMPLES; i++)
    {
        // Points in the hemisphere around the normal, more of them close in.
        float f = (float(i) + 0.5) / float(SAMPLES);
        float a = float(i) * 2.3999632;            // golden angle
        float r = sqrt(f);
        vec3 h = vec3(cos(a) * r, sin(a) * r, sqrt(max(0.0, 1.0 - f)));
        float scale = mix(0.15, 1.0, f * f);
        vec3 p = pos + (t * h.x + b * h.y + n * h.z) * Radius * scale;

        vec2 uv = vec2(p.x * ProjMtx[0][0], p.y * ProjMtx[1][1]) / -p.z * 0.5 + 0.5;
        float scene = Distance(uv);
        if (scene <= 0.0)
            continue;
        // Geometry in front of the sample point shuts it in, unless it is far in front (a pillar
        // between the camera and the floor does not darken the floor behind it).
        float inFront = step(scene, -p.z - Bias);
        float near = smoothstep(0.0, 1.0, Radius / abs(depth - scene));
        occluded += inFront * near;
    }
    float ao = pow(clamp(1.0 - occluded / float(SAMPLES), 0.0, 1.0), Power);
    Out_Color = vec4(ao, ao, ao, 1.0);
}
#endif
