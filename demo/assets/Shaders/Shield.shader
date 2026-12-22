// meta: {"format":2,"uuid":"9476e674-01b6-493f-aede-43b2d294065a","type":"Shader","version":1}
#pragma blend alpha
#pragma property ShieldColor color (0.35, 0.75, 1, 1)
#pragma property Fade float 1 range(0, 1)
#pragma property Pulse float 0 range(0, 1)
// Force-field bubble: clear in the middle, bright at the rim, with energy bands crawling over it.
// Fade scales the whole bubble (raise and drop); Pulse flashes it when it stops a hit.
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
    float rim = pow(1.0 - facing, 3.0);

    // Wavy bands drifting up the bubble.
    vec3 p = Frag_Position * 5.0;
    float wave = sin(p.y * 1.4 - Frag_Time * 3.0 + sin(p.x + Frag_Time) * 1.5 + sin(p.z - Frag_Time * 1.3) * 1.5);
    float bands = smoothstep(0.55, 1.0, wave * 0.5 + 0.5);

    float glow = rim * 1.3 + bands * 0.3 + Pulse * (0.25 + rim * 0.6);
    vec3 color = ShieldColor.rgb * (0.6 + glow * 1.5);
    float alpha = clamp(0.03 + glow * 0.6, 0.0, 0.85) * Fade;
    Out_Color = vec4(DisplayToHdr(color), alpha);
}
#endif
