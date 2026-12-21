#pragma property Albedo texture white

#ifdef VERTEX
layout (location = 0) in vec3 Position;
layout (location = 1) in vec4 Color;
layout (location = 2) in vec3 Normal;
layout (location = 3) in vec3 Tangent;
layout (location = 4) in vec2 UV;
layout (location = 5) in ivec4 Bones;
layout (location = 6) in vec4 Weights;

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
    vec4 ModelHighlight; // rgb: colour, a: amount (hit flash, interactable glow) // x: receives shadows
};

#define NUM_BONES 100
layout (std140) uniform Animation
{
    mat4 BoneMtx[NUM_BONES];
};

out vec3 Frag_Position;
out vec4 Frag_Color;
out vec3 Frag_Normal;
out vec3 Frag_Tangent;
out vec2 Frag_UV;
out vec3 Frag_View;

out float Frag_ViewDist;

flat out ivec4 Frag_LightIndices;
flat out vec4 Frag_FrameParams;
flat out float Frag_ReceiveShadows;
flat out float Frag_LightCount;
flat out vec4 Frag_Highlight;

void main()
{
    mat4 boneMtx = mat4(0);
    for (int i = 0; i < 4; i++)
    {
        if (Bones[i] == -1 || Bones[i] >= 100)
            continue;
        boneMtx += Weights[i] * BoneMtx[Bones[i]];
    }
    
    mat4 WorldBoneMeshMtx = WorldMtx * boneMtx * MeshMtx;
    vec4 WorldPosition = WorldBoneMeshMtx * vec4(Position, 1.0);
    
    Frag_Position = WorldPosition.xyz;
    Frag_Color = Color;
    Frag_Normal = (WorldBoneMeshMtx * vec4(Normal, 0.0)).xyz;
    Frag_Tangent = Tangent;
    Frag_UV = UV;
    Frag_View = -vec3(ViewMtx[0].z, ViewMtx[1].z, ViewMtx[2].z);

    Frag_ViewDist = length((ViewMtx * WorldPosition).xyz);
    Frag_LightIndices = LightIndices;
    Frag_FrameParams = FrameParams;
    Frag_ReceiveShadows = ModelParams.x;
    Frag_LightCount = ModelParams.y;
    Frag_Highlight = ModelHighlight;

    gl_Position = ViewProjMtx * WorldPosition;
}
#endif

#ifdef PIXEL
layout (location = 0) out vec4 Out_Color;

in vec3 Frag_Position;
in vec4 Frag_Color;
in vec3 Frag_Normal;
in vec3 Frag_Tangent;
in vec2 Frag_UV;
in vec3 Frag_View;
in float Frag_ViewDist;

flat in ivec4 Frag_LightIndices;
flat in vec4 Frag_FrameParams;
flat in float Frag_ReceiveShadows;
flat in float Frag_LightCount;
flat in vec4 Frag_Highlight;


#include "Include/Lighting.glsl"

#include "Include/Dissolve.glsl"

void main()
{
    float burn = DissolveEdgeAmount();
    vec3 N = normalize(Frag_Normal);

    vec4 albedo = texture(Albedo, Frag_UV);
    vec3 albedoLinear = ToLinear(albedo.rgb);

    vec3 ambient = albedoLinear * mix(AMBIENT_GROUND, AMBIENT_SKY, N.y * 0.5 + 0.5);
    vec3 color = ambient + ShadeLights(N, albedoLinear);

    // Faint cool rim so characters keep their silhouette in dark areas.
    float rim = pow(1.0 - max(dot(N, -Frag_View), 0.0), 3.0);
    color += rim * vec3(0.30, 0.40, 0.60) * 0.12;

    vec3 final = mix(FinalColor(color), DisplayToHdr(Frag_Highlight.rgb), Frag_Highlight.a);
    Out_Color = vec4(final + DissolveEdge.rgb * burn * 6.0, albedo.a);
}
#endif
