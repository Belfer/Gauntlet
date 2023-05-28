#ifdef VERT_SHADER
#ifdef GL_ES
//precision mediump float;
//precision mediump int;
//precision lowp sampler2D;
//precision lowp samplerCube;
#else
#endif

layout (location = 0) in vec4 a_position;
layout (location = 1) in vec4 a_normal;
layout (location = 2) in vec4 a_tangent;
layout (location = 3) in vec4 a_bitangent;
layout (location = 4) in vec4 a_texcoord01;
layout (location = 5) in vec4 a_texcoord12;
layout (location = 6) in vec4 a_bones;
layout (location = 7) in vec4 a_weights;

layout (location = 8) in mat4 a_model;
layout (location = 12) in vec4 a_diffuse;
layout (location = 13) in vec4 a_pbr;
layout (location = 14) in ivec4 a_maps;
layout (location = 15) in ivec4 a_maps_pbr;

layout (location = 0) uniform mat4 u_viewProj;

out vec3 v_position;
out vec3 v_normal;
out vec2 v_texcoord0;
out vec4 v_albedo;
out flat ivec4 v_maps;

void main()
{
	gl_Position = u_viewProj * (a_model * vec4(a_position.xyz, 1.0));

	v_position = (a_model * vec4(a_position.xyz, 1.0)).xyz;
	v_normal = (a_model * vec4(a_normal.xyz, 0.0)).xyz;
	v_texcoord0 = a_texcoord01.xy;
	v_albedo = a_diffuse;
	v_maps = a_maps;
}
#endif

#ifdef FRAG_SHADER

#ifdef GL_ES
#extension GL_EXT_texture_query_lod : enable
precision mediump float;
precision lowp sampler2DArray;

#else
#extension GL_ARB_bindless_texture : enable
#endif

out vec4 frag_color;

in vec3 v_position;
in vec3 v_normal;
in vec2 v_texcoord0;
in vec4 v_albedo;
in flat ivec4 v_maps;

#ifdef GL_ES
layout (binding = 0) uniform sampler2DArray u_textures;

#else
layout (std430, binding = 0) buffer ub_textures
{
    uvec2 u_textures[];
};
#endif

layout (std430, binding = 1) buffer ub_lights
{
    mat4 u_lights[];
};

void main()
{
#ifdef GL_ES
	vec3 albedoMapTexcoord = vec3(v_texcoord0.x, v_texcoord0.y, v_maps.x);
	float albedoMapMipmapLevel = textureQueryLOD(u_textures, v_texcoord0).x;
	vec4 albedoMap = textureLod(u_textures, albedoMapTexcoord, albedoMapMipmapLevel);
#else
	sampler2D map = sampler2D(u_textures[v_maps.x]);
	vec4 albedoMap = texture(map, v_texcoord0);
#endif

	vec3 albedo = v_albedo.rgb * albedoMap.rgb;
	float alpha = v_albedo.a * albedoMap.a;

	vec3 N = normalize(v_normal);

	vec3 Ld = normalize(-u_lights[0][0].rgb);
	vec3 Lc = u_lights[0][1].rgb;

	vec3 A = Lc * 0.1;
	vec3 D = Lc * max(dot(N, Ld), 0.0);

	vec3 I = albedo * (A + D);
	frag_color = vec4(I, alpha);
}
#endif