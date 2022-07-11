#ifdef VERTEX

LAYOUT_IN(0, vec3 aPosition);
LAYOUT_IN(1, vec3 aNormal);
LAYOUT_IN(2, vec2 aUv);
LAYOUT_IN(3, vec4 aColor);

uniform mat4 uViewProjection;
uniform mat4 uModel;
uniform mat4 uInvTransModel;

VS_OUT(vec3 oPosition);
VS_OUT(vec3 oNormal);
VS_OUT(vec2 oUv);
VS_OUT(vec4 oColor);

vec4 vs_main()
{
	oPosition = vec3(uModel * vec4(aPosition, 1.0));
    oNormal = vec3(uInvTransModel * vec4(aNormal, 0.0));
    oUv = aUv;
    oColor = aColor;

    return uViewProjection * uModel * vec4(aPosition, 1.0);
}

VS_MAIN(vs_main);
#endif

#ifdef PIXEL
LAYOUT_OUT(0, vec4 fragColor);

PS_IN(vec3 oPosition);
PS_IN(vec3 oNormal);
PS_IN(vec2 oUv);
PS_IN(vec4 oColor);

uniform struct Material
{
    vec3 albedo;
    float metallic;
    float roughness;
    float ao;

    sampler2D albedoTex;
    int albedoTexEnable;
};

uniform struct Camera
{
    vec3 position;
};

uniform struct DirectionalLight
{
    vec3 direction;
    vec3 color;
    float intensity;
};

uniform Material uMaterial;
uniform Camera uCamera;
uniform DirectionalLight uDirectionalLight;

// Based on: // https://learnopengl.com/code_viewer_gh.php?code=src/6.pbr/1.2.lighting_textured/1.2.pbr.fs
const float PI = 3.14159265359;

float DistributionGGX(vec3 N, vec3 H, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;

    float nom   = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;

    return nom / denom;
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = (roughness + 1.0);
    float k = (r * r) / 8.0;

    float nom   = NdotV;
    float denom = NdotV * (1.0 - k) + k;

    return nom / denom;
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    float ggx2 = GeometrySchlickGGX(NdotV, roughness);
    float ggx1 = GeometrySchlickGGX(NdotL, roughness);

    return ggx1 * ggx2;
}

vec3 FresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 Irradiance(vec3 albedo, float metallic, float roughness, float ao, vec3 F0, vec3 N, vec3 V, vec3 L, vec3 R)
{
    // Calculate light radiance
    vec3 H = normalize(V + L);

    // Cook-Torrance BRDF
    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 numerator = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001; // + 0.0001 to prevent divide by zero
    vec3 specular = numerator / denominator;

    // kS is equal to Fresnel
    vec3 kS = F;
    
    // For energy conservation, the diffuse and specular light can't
    // be above 1.0 (unless the surface emits light); to preserve this
    // relationship the diffuse component (kD) should equal 1.0 - kS.
    vec3 kD = vec3(1.0) - kS;
    
    // Multiply kD by the inverse metalness such that only non-metals 
    // have diffuse lighting, or a linear blend if partly metal (pure metals
    // have no diffuse light).
    kD *= 1.0 - metallic;

    // Scale light by NdotL
    float NdotL = max(dot(N, L), 0.0);

    // Outgoing radiance (irradiance)
    return (kD * albedo / PI + specular) * R * NdotL;  // Note that we already multiplied the BRDF by the Fresnel (kS) so we won't multiply by kS again
}

vec4 ps_main()
{
    vec3 albedo = oColor.rgb * uMaterial.albedo * mix(vec3(1), texture2D(uMaterial.albedoTex, oUv.st).rgb, float(uMaterial.albedoTexEnable));
    float metallic = uMaterial.metallic;
    float roughness = uMaterial.roughness;
    float ao = uMaterial.ao;

    // Calculate reflectance at normal incidence; if dia-electric (like plastic) use F0 
    // of 0.04 and if it's a metal, use the albedo color as F0 (metallic workflow)  
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    vec3 N = normalize(oNormal);
    vec3 V = normalize(uCamera.position - oPosition);
    vec3 A = oColor.rgb;

    // Reflectance equation
    vec3 Lo = vec3(0.0);

    // Directional light irradiance
    vec3 Ld = -uDirectionalLight.direction;
    vec3 Rd = uDirectionalLight.color * uDirectionalLight.intensity;
    Lo += Irradiance(albedo, metallic, roughness, ao, F0, N, V, Ld, Rd);

    // Ambient lighting
    vec3 ambient = vec3(0.03) * albedo * ao;

    // Final irradiance
    vec3 I = ambient + Lo;

    // HDR tonemapping
    I = I / (I + vec3(1.0));

    // Gamma correct
    I = pow(I, vec3(1.0 / 2.2));

    // Final color
    return vec4(I, oColor.a);
}

PS_MAIN(ps_main, fragColor);
#endif