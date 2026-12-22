// meta: {"format":2,"uuid":"479c7208-dd47-485d-939a-bebfad1e7945","type":"Shader","version":1}
// Flat colour, used by ForwardPipeline to draw a mask of the renderers to outline.
#pragma property Color color (1, 1, 1, 1)

#ifdef VERTEX
layout (location = 0) in vec3 Position;

layout (std140) uniform ConstantBuffer
{
    mat4 ViewMtx;
    mat4 ProjMtx;
    mat4 ViewProjMtx;
    vec4 FrameParams;
};

layout (std140) uniform ModelBuffer
{
    mat4 WorldMtx;
    mat4 MeshMtx;
    ivec4 LightIndices;
    vec4 ModelParams;
    vec4 ModelHighlight;
};

void main()
{
    gl_Position = ViewProjMtx * WorldMtx * MeshMtx * vec4(Position, 1.0);
}
#endif

#ifdef PIXEL
layout (location = 0) out vec4 Out_Color;

void main()
{
    Out_Color = Color;
}
#endif
