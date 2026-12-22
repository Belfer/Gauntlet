// meta: {"format":2,"uuid":"dfcb8429-1981-4058-9a8d-1f526c7481d1","type":"Shader","version":1}
// Rock lining a lava pit: SimpleLit, scorched dark basalt glowing hot towards the lava below.
// The glow fades with height above LavaLevel (world y of the lava surface), breaks up along
// slowly crawling veins, and is well above 1 near the bottom so the pipeline's bloom catches it.
#pragma property Albedo texture white
#pragma property Hot color (1, 0.3, 0.05, 1)
#pragma property Glow float 2.6 range(0, 10)
#pragma property LavaLevel float -1.8 range(-10, 10)
#pragma property Reach float 0.16 range(0.02, 2)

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
    vec4 ModelParams;
    vec4 ModelHighlight; // rgb: colour, a: amount (hit flash, interactable glow) // x: receives shadows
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
    mat4 WorldMeshMtx = WorldMtx * MeshMtx;
    vec4 WorldPosition = WorldMeshMtx * vec4(Position, 1.0);

    Frag_Position = WorldPosition.xyz;
    Frag_Color = Color;
    Frag_Normal = (WorldMeshMtx * vec4(Normal, 0.0)).xyz;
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

// Value noise for the glowing veins.
float Hash3(vec3 p)
{
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float ValueNoise(vec3 p)
{
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(Hash3(i), Hash3(i + vec3(1, 0, 0)), f.x),
                   mix(Hash3(i + vec3(0, 1, 0)), Hash3(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(Hash3(i + vec3(0, 0, 1)), Hash3(i + vec3(1, 0, 1)), f.x),
                   mix(Hash3(i + vec3(0, 1, 1)), Hash3(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}

void main()
{
    vec3 N = normalize(Frag_Normal);
    float t = Frag_FrameParams.x;
    float above = max(Frag_Position.y - LavaLevel, 0.0);

    vec4 albedo = texture(Albedo, Frag_UV);
    // Scorched basalt: dark all the way down, and darker and redder towards the heat.
    float scorch = 1.0 - smoothstep(0.0, Reach * 8.0, above);
    vec3 albedoLinear = ToLinear(albedo.rgb) * mix(vec3(0.26, 0.2, 0.18), vec3(0.16, 0.07, 0.05), scorch);

    vec3 ambient = albedoLinear * mix(AMBIENT_GROUND, AMBIENT_SKY, N.y * 0.5 + 0.5);
    vec3 color = ambient + ShadeLights(N, albedoLinear);

    // Heat rising off the lava: an even glow near the surface, then veins further up.
    vec3 p = Frag_Position * vec3(2.2, 1.4, 2.2) + vec3(0.0, -t * 0.35, 0.0);
    float veins = pow(1.0 - abs(ValueNoise(p) * 2.0 - 1.0), 6.0);
    float swell = 0.75 + 0.25 * sin(t * 1.7 + Frag_Position.x * 1.3 + Frag_Position.z * 0.9);
    float heat = exp(-above / Reach) * swell + veins * (1.0 - smoothstep(0.0, Reach * 4.0, above)) * 0.35;
    vec3 glow = DisplayToHdr(Hot.rgb) * Glow * heat;

    vec3 final = mix(FinalColor(color + glow), DisplayToHdr(Frag_Highlight.rgb), Frag_Highlight.a);
    Out_Color = vec4(final, albedo.a);
}
#endif
