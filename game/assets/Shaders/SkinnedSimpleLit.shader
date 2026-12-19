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

uniform sampler2D Albedo;

struct Light
{
    uint type;
    float intensity;

    int shadowMapIndex;
    uint cascadeCount;

    vec3 position;
    float constant;
    
    vec3 direction;
    float linear_cutoff;
    
    vec3 color;
    float quadratic_outerCutoff;
};

#define NUM_LIGHTS 32 // Must match MAX_LIGHTS in renderer.cpp
layout (std140) uniform LightBuffer
{
    Light Lights[NUM_LIGHTS];
};

// Look: warm torch light over a cool, dark ambient, fading into fog.
const vec3  AMBIENT_SKY    = vec3(0.055, 0.065, 0.100); // light from above (cool)
const vec3  AMBIENT_GROUND = vec3(0.030, 0.020, 0.014); // bounce from the floor (warm)
const vec3  FOG_COLOR      = vec3(0.0116, 0.0100, 0.0137); // linear; matches the clear colour
const float FOG_DENSITY    = 0.030;
const float EXPOSURE       = 1.3;
const float VIGNETTE       = 0.35;

vec3 ToLinear(vec3 c) { return pow(c, vec3(2.2)); }
vec3 ToGamma(vec3 c)  { return pow(c, vec3(1.0 / 2.2)); }

// ACES filmic curve (Narkowicz fit): keeps highlights warm instead of washing out.
vec3 Tonemap(vec3 x)
{
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

// Gentle per-light flicker so torches feel alive.
float Flicker(int index)
{
    float t = Frag_FrameParams.x * 6.0 + float(index) * 17.31;
    return 0.92 + 0.05 * sin(t) + 0.03 * sin(t * 2.71 + 1.3);
}

vec3 ShadeLights(vec3 N, vec3 albedo)
{
    vec3 Lo = vec3(0.0);
    for (int i = 0; i < 4; i++)
    {
        int index = Frag_LightIndices[i];
        if (index < 0 || index >= NUM_LIGHTS)
            continue;

        Light light = Lights[index];

        vec3 toLight = light.position - Frag_Position;
        float dist = length(toLight);
        vec3 L = toLight / max(dist, 0.0001);

        // Slightly wrapped diffuse keeps the low-poly shapes readable.
        float NdotL = clamp((dot(N, L) + 0.15) / 1.15, 0.0, 1.0);
        float attenuation = 1.0 / (light.constant + light.linear_cutoff * dist + light.quadratic_outerCutoff * dist * dist);

        Lo += albedo * NdotL * light.color * light.intensity * attenuation * Flicker(index);
    }
    return Lo;
}

vec3 FinalColor(vec3 hdr)
{
    // Distance fog
    float fog = 1.0 - exp(-FOG_DENSITY * Frag_ViewDist);
    hdr = mix(hdr, FOG_COLOR, fog);

    vec3 color = ToGamma(Tonemap(hdr * EXPOSURE));

    // Vignette
    vec2 uv = gl_FragCoord.xy / max(Frag_FrameParams.yz, vec2(1.0));
    vec2 d = uv - 0.5;
    color *= 1.0 - VIGNETTE * smoothstep(0.2, 0.8, dot(d, d) * 2.0);

    return color;
}

void main()
{
    vec3 N = normalize(Frag_Normal);

    vec4 albedo = texture(Albedo, Frag_UV);
    vec3 albedoLinear = ToLinear(albedo.rgb);

    vec3 ambient = albedoLinear * mix(AMBIENT_GROUND, AMBIENT_SKY, N.y * 0.5 + 0.5);
    vec3 color = ambient + ShadeLights(N, albedoLinear);

    // Faint cool rim so characters keep their silhouette in dark areas.
    float rim = pow(1.0 - max(dot(N, -Frag_View), 0.0), 3.0);
    color += rim * vec3(0.30, 0.40, 0.60) * 0.12;

    Out_Color = vec4(FinalColor(color), albedo.a);
}
#endif
