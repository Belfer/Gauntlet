// The dungeon's lighting, shared by the lit shaders: torch lights with cube shadows, a cool
// ambient and distance fog. Include it in the PIXEL part, after these inputs:
//   in vec3 Frag_Position; in float Frag_ViewDist;
//   flat in vec4 Frag_FrameParams; flat in float Frag_ReceiveShadows; flat in float Frag_LightCount;
//   flat in ivec4 Frag_LightIndices; (the lights that reach the object, from ModelBuffer)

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
    vec4 ShadowParams; // x: far distance, yz: atlas texel size, w: 1 soft (3x3 filter), 0 hard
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

    // Hard shadows (the low setting): one bilinear tap.
    if (ShadowParams.w < 0.5)
        return texture(ShadowMap, vec3(clamp(base, lo, hi), ref));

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
    // The lights whose range reaches this object (the renderer finds them, up to 16, packed four
    // to an int). All of them, not the nearest few, so neighbouring objects never show seams.
    int count = min(int(Frag_LightCount + 0.5), 16);
    for (int i = 0; i < count; i++)
    {
        int index = (Frag_LightIndices[i >> 2] >> ((i & 3) * 8)) & 255;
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
