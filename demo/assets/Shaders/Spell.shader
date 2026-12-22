// meta: {"format":2,"uuid":"2fbb9aa5-a601-4488-90dd-29d26f5cb9af","type":"Shader","version":1}
#pragma blend alpha
#pragma property CoreColor color (0.02, 0, 0.04, 1)
#pragma property RimColor color (0.65, 0.25, 1, 1)
// Energy orb: a dark core with a swirling rim (violet by default), drawn transparent.
#ifdef VERTEX
layout (location = 0) in vec3 Position;
layout (location = 1) in vec4 Color;
layout (location = 2) in vec3 Normal;
layout (location = 3) in vec3 Tangent;
layout (location = 4) in vec2 UV;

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
};

out vec3 Frag_Position;
out vec4 Frag_Color;
out vec3 Frag_Normal;
out vec3 Frag_Tangent;
out vec2 Frag_UV;
out vec3 Frag_View;

flat out ivec4 Frag_LightIndices;
out float Frag_Time;

void main()
{
    mat4 WorldMeshMtx = WorldMtx * MeshMtx;
    vec4 WorldPosition = WorldMeshMtx * vec4(Position, 1.0);

    Frag_Position = WorldPosition.xyz;
    Frag_Color = Color;
    Frag_Normal = (WorldMeshMtx * vec4(Normal, 0.0)).xyz;
    Frag_Tangent = Tangent;
    Frag_UV = UV;
    Frag_View = -vec3(ViewMtx[0].z, ViewMtx[1].z, ViewMtx[2].z);

    Frag_LightIndices = LightIndices;
    Frag_Time = FrameParams.x;

    gl_Position = ViewProjMtx * WorldPosition;
}
#endif

#ifdef PIXEL
layout (location = 0) out vec4 Out_Color;

in vec3 Frag_Position;
in vec3 Frag_Normal;
in vec3 Frag_View;
in float Frag_Time;

void main()
{
    vec3 N = normalize(Frag_Normal);
    float facing = abs(dot(N, Frag_View));
    float rim = pow(1.0 - facing, 2.0);

    // Bands of energy crawling over the surface.
    vec3 p = Frag_Position * 9.0;
    float swirl = sin(p.x + Frag_Time * 7.0) * sin(p.y - Frag_Time * 5.0) * sin(p.z + Frag_Time * 6.0);
    float bands = smoothstep(0.15, 0.9, swirl * 0.5 + 0.5);

    vec3 color = mix(CoreColor.rgb, RimColor.rgb, clamp(rim * 1.4 + bands * 0.35, 0.0, 1.0));
    float alpha = clamp(0.55 + 0.35 * rim + 0.2 * bands, 0.0, 0.95);
    Out_Color = vec4(DisplayToHdr(color), alpha);
}
#endif
