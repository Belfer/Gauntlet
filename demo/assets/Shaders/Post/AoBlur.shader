// meta: {"format":2,"uuid":"8e9fc324-1c44-44a4-8954-aa34a6d85457","type":"Shader","version":1}
// ForwardPipeline's ambient occlusion blur, one direction at a time: smooths the noise out of the
// occlusion (Source) without bleeding it across edges, by skipping samples at another depth
// (SceneDepth, the scene's depth buffer).
#pragma property Source texture white
#pragma property SceneDepth texture white
#pragma property Direction color (1, 0, 0, 0)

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

float Distance(vec2 uv)
{
    return ProjMtx[3][2] / (texture(SceneDepth, uv).r * 2.0 - 1.0 + ProjMtx[2][2]);
}

void main()
{
    vec2 step = Direction.xy / vec2(textureSize(Source, 0));
    float depth = Distance(Frag_UV);
    float sum = 0.0;
    float weight = 0.0;
    for (int i = -3; i <= 3; i++)
    {
        vec2 uv = Frag_UV + step * float(i);
        float d = Distance(uv);
        float w = (1.0 - abs(float(i)) / 4.0) * max(0.0, 1.0 - abs(d - depth) / max(0.25, depth * 0.03));
        sum += texture(Source, uv).r * w;
        weight += w;
    }
    float ao = weight > 0.0 ? sum / weight : 1.0;
    Out_Color = vec4(ao, ao, ao, 1.0);
}
#endif
