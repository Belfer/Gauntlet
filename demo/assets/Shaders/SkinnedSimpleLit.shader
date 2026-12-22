// @property Albedo texture white
// @property Dissolve float 0 range(0, 1)
// @property DissolveEdge color (1, 0.45, 0.15, 1)
// @property Metal float 0 range(0, 1)
// @property MetalTint color (0.9, 0.92, 1, 1)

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


struct Light
{
    uint type;
    float intensity;

    int shadowMapIndex;
    float shadowStrength; // fades a caster in and out as it joins or leaves the shadowed set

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

// Torch shadows: per shadow-casting light, six cube faces in one depth atlas
// (row = shadowMapIndex, column = face). Depth is distance to light / far.
#define SHADOW_CASTERS 4 // Must match SHADOW_CASTERS in renderer.cpp
layout (std140) uniform ShadowBuffer
{
    mat4 ShadowMtx[SHADOW_CASTERS * 6];
    vec4 ShadowParams; // x: far distance, yz: atlas texel size
};
uniform sampler2DShadow ShadowMap;

float ShadowFactor(int slot, vec3 lightPos, vec3 N)
{
    if (slot < 0 || slot >= SHADOW_CASTERS || Frag_ReceiveShadows < 0.5)
        return 1.0;

    float far = ShadowParams.x;
    vec3 toFrag = Frag_Position - lightPos;
    float dist = length(toFrag);
    if (dist >= far)
        return 1.0;

    // Push the lookup off the surface to avoid self-shadowing (acne).
    vec3 p = Frag_Position + N * (0.03 + 0.004 * dist);
    vec3 d = p - lightPos;
    vec3 a = abs(d);
    int face = (a.x >= a.y && a.x >= a.z) ? (d.x > 0.0 ? 0 : 1)
             : (a.y >= a.z)               ? (d.y > 0.0 ? 2 : 3)
                                          : (d.z > 0.0 ? 4 : 5);

    vec4 clip = ShadowMtx[slot * 6 + face] * vec4(p, 1.0);
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5;

    vec2 tile = vec2(1.0 / 6.0, 1.0 / float(SHADOW_CASTERS));
    vec2 texel = ShadowParams.yz;
    vec2 cell = vec2(float(face), float(slot));
    vec2 lo = cell * tile + texel * 1.5;
    vec2 hi = (cell + 1.0) * tile - texel * 1.5;
    vec2 base = (cell + uv) * tile;
    float ref = length(d) / far - 0.002;

    // 3x3 bilinear PCF for soft edges, kept inside this face's tile.
    float lit = 0.0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++)
            lit += texture(ShadowMap, vec3(clamp(base + vec2(x, y) * texel, lo, hi), ref));
    return lit / 9.0;
}

// Look: warm torch light over a cool, dark ambient, fading into fog.
const vec3  AMBIENT_SKY    = vec3(0.055, 0.065, 0.100); // light from above (cool)
const vec3  AMBIENT_GROUND = vec3(0.030, 0.020, 0.014); // bounce from the floor (warm)
const vec3  FOG_COLOR      = vec3(0.0116, 0.0100, 0.0137); // linear; matches the clear colour
const float FOG_DENSITY    = 0.030;

vec3 ToLinear(vec3 c) { return pow(c, vec3(2.2)); }


// Gentle per-light flicker so torches feel alive.
float Flicker(int index)
{
    float t = Frag_FrameParams.x * 6.0 + float(index) * 17.31;
    return 0.92 + 0.05 * sin(t) + 0.03 * sin(t * 2.71 + 1.3);
}

#define LIGHT_RANGE 11.0 // metres; a light adds nothing beyond this

vec3 ShadeLights(vec3 N, vec3 albedo)
{
    vec3 Lo = vec3(0.0);
    // Every active light is shaded per pixel, so lighting stays continuous across
    // neighbouring objects (a per-object light list leaves seams between tiles).
    int count = min(int(Frag_LightCount + 0.5), NUM_LIGHTS);
    for (int index = 0; index < count; index++)
    {
        Light light = Lights[index];

        vec3 toLight = light.position - Frag_Position;
        float dist = length(toLight);
        vec3 L = toLight / max(dist, 0.0001);

        // Slightly wrapped diffuse keeps the low-poly shapes readable.
        float NdotL = clamp((dot(N, L) + 0.15) / 1.15, 0.0, 1.0);
        float attenuation = 1.0 / (light.constant + light.linear_cutoff * dist + light.quadratic_outerCutoff * dist * dist);
        // Ease every light to exactly zero at LIGHT_RANGE: the inverse-square tails of
        // many torches would otherwise add up into a flat wash over the whole level.
        float window = clamp(1.0 - pow(dist / LIGHT_RANGE, 4.0), 0.0, 1.0);
        if (window <= 0.0)
            continue;
        attenuation *= window * window;

        float shadow = mix(1.0, ShadowFactor(light.shadowMapIndex, light.position, N), light.shadowStrength);

        Lo += albedo * NdotL * light.color * light.intensity * attenuation * Flicker(index) * shadow;
    }
    return Lo;
}

// Distance fog. The render pipeline tonemaps, so this stays linear HDR.
vec3 FinalColor(vec3 hdr)
{
    float fog = 1.0 - exp(-FOG_DENSITY * Frag_ViewDist);
    return mix(hdr, FOG_COLOR, fog);
}

// Dissolve, set per renderer (e.g. when an enemy dies): burns away along value noise,
// with a hot edge the pipeline's bloom picks up.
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

float DissolveEdgeAmount()
{
    if (Dissolve <= 0.0)
        return 0.0;
    float n = ValueNoise(Frag_Position * 5.0) * 0.7 + ValueNoise(Frag_Position * 13.0) * 0.3;
    if (n < Dissolve * 1.05)
        discard;
    return 1.0 - smoothstep(0.0, 0.08, n - Dissolve * 1.05);
}

// Metal, set per renderer: a chrome look (a polished-metal figure) that mirrors a bright
// sky band and a dark floor, brighter where the character is lit. Kept subtle at full strength.
vec3 MetalSheen(vec3 N, vec3 lit, vec3 albedoLinear)
{
    vec3 R = reflect(Frag_View, N);
    float sky = smoothstep(-0.3, 0.7, R.y);
    float band = exp(-pow((R.y - 0.15) * 7.0, 2.0));
    vec3 env = mix(vec3(0.04, 0.035, 0.03), vec3(0.75, 0.8, 0.9), sky) + band * vec3(1.2, 1.1, 0.95);
    float albedoLum = max(dot(albedoLinear, vec3(0.3, 0.59, 0.11)), 0.02);
    float light = clamp(dot(lit, vec3(0.3, 0.59, 0.11)) / albedoLum, 0.0, 2.0);
    return env * ToLinear(MetalTint.rgb) * (0.3 + light * 0.9);
}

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

    if (Metal > 0.0)
    {
        color = mix(color, MetalSheen(N, color, albedoLinear), Metal * 0.7);
        color += rim * ToLinear(MetalTint.rgb) * Metal * 0.5;
    }

    vec3 final = mix(FinalColor(color), DisplayToHdr(Frag_Highlight.rgb), Frag_Highlight.a);
    Out_Color = vec4(final + DissolveEdge.rgb * burn * 6.0, albedo.a);
}
#endif
