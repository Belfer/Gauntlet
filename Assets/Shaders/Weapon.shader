#ifdef VERTEX

LAYOUT_IN(0, vec3 aPosition);
LAYOUT_IN(1, vec3 aNormal);
LAYOUT_IN(2, vec2 aUv);
LAYOUT_IN(3, vec4 aColor);

uniform mat4 uViewProjection;
uniform mat4 uModel;

VS_OUT(vec3 oPosition);
VS_OUT(vec3 oNormal);
VS_OUT(vec2 oUv);
VS_OUT(vec4 oColor);

vec4 vs_main()
{
	oPosition = aPosition;
    oNormal = aNormal;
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

float Edge(vec3 N, vec3 V)
{
    float edge = clamp(dot(N, V), 0.0, 1.0);
    edge = pow(1.0 - edge, 1.5);
    return edge;
}

vec4 ps_main()
{
    vec3 albedo = uMaterial.albedo * oColor.rgb;

    vec3 N = normalize(oNormal);
    vec3 V = normalize(uCamera.position - oPosition);

    float edge = Edge(N, V);
    vec3 A = mix(albedo, vec3(1.0, 1.0, 0.0), edge);
    return vec4(A, oColor.a);
}

PS_MAIN(ps_main, fragColor);
#endif