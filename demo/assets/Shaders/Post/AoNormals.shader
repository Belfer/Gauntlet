// ForwardPipeline's ambient occlusion prepass, drawn over every opaque renderer: the view-space
// normal (rgb) and how far from the camera (a, in metres; 0 where nothing was drawn).
#ifdef VERTEX
layout (location = 0) in vec3 Position;
layout (location = 2) in vec3 Normal;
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

// The animated pose, so characters occlude where they stand. Static meshes have no weights.
layout (std140) uniform Animation
{
    mat4 BoneMtx[100];
};

out vec3 Frag_Normal;
out float Frag_Depth;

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
    mat4 toView = ViewMtx * WorldMtx * skin * MeshMtx;
    vec4 view = toView * vec4(Position, 1.0);
    Frag_Normal = (toView * vec4(Normal, 0.0)).xyz;
    Frag_Depth = -view.z;
    gl_Position = ProjMtx * view;
}
#endif

#ifdef PIXEL
in vec3 Frag_Normal;
in float Frag_Depth;
layout (location = 0) out vec4 Out_Color;

void main()
{
    Out_Color = vec4(normalize(Frag_Normal), Frag_Depth);
}
#endif
