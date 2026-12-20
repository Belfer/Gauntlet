// Rock lining a lava pit: SimpleLit, scorched dark basalt glowing hot towards the lava below.
// The glow fades with height above LavaLevel (world y of the lava surface), breaks up along
// slowly crawling veins, and is well above 1 near the bottom so the pipeline's bloom catches it.
// @property Albedo texture white
// @property Hot color (1, 0.3, 0.05, 1)
// @property Glow float 2.6 range(0, 10)
// @property LavaLevel float -1.8 range(-10, 10)
// @property Reach float 0.16 range(0.02, 2)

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
