// meta: {"format":2,"uuid":"d36b1c91-d334-4f9e-8b69-c66f9e21c0a1","type":"Shader","version":1}
// Flat colour, used by ForwardPipeline to draw a mask of the renderers to outline.
#pragma property Color color (1, 1, 1, 1)

#ifdef VERTEX
layout (location = 0) in vec3 Position;
layout (location = 5) in ivec4 Bones;
layout (location = 6) in vec4 Weights;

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

// The animated pose, so the outline follows the character. Static meshes have no weights.
layout (std140) uniform Animation
{
    mat4 BoneMtx[100];
};

void main()
{
    mat4 skin = mat4(1.0);
    if (Weights.x + Weights.y + Weights.z + Weights.w > 0.01)
    {
        skin = mat4(0.0);
        for (int i = 0; i < 4; i++)
            if (Bones[i] >= 0 && Bones[i] < 100)
                skin += Weights[i] * BoneMtx[Bones[i]];
    }
    gl_Position = ViewProjMtx * WorldMtx * skin * MeshMtx * vec4(Position, 1.0);
}
#endif

#ifdef PIXEL
layout (location = 0) out vec4 Out_Color;

void main()
{
    Out_Color = Color;
}
#endif
