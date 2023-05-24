#ifdef vert
//precision mediump float;
//precision mediump int;
//precision lowp sampler2D;
//precision lowp samplerCube;

layout (location = 0) in vec4 a_position;
layout (location = 1) in vec4 a_normal;
layout (location = 2) in vec4 a_tangent;
layout (location = 3) in vec4 a_bitangent;
layout (location = 4) in vec4 a_texcoord01;
layout (location = 5) in vec4 a_texcoord12;
layout (location = 6) in vec4 a_bones;
layout (location = 7) in vec4 a_weights;

layout (location = 8) in mat4 a_model;
layout (location = 12) in mat4 a_extra;

layout (location = 0) uniform mat4 u_view;
layout (location = 1) uniform mat4 u_proj;

out vec3 v_position;
out vec3 v_normal;
out vec4 v_albedo;

void main()
{
	gl_Position = u_proj * u_view * a_model * vec4(a_position.xyz, 1.0);

	v_position = (a_model * vec4(a_position.xyz, 1.0)).xyz;
	v_normal = (a_model * vec4(a_normal.xyz, 0.0)).xyz;
	v_albedo = a_extra[0];
}
#endif

#ifdef frag
precision mediump float;
//precision lowp int;
//precision lowp sampler2D;
//precision lowp samplerCube;

out vec4 frag_color;

layout (location = 2) uniform vec3 u_lightCol;
layout (location = 3) uniform vec3 u_lightDir;

in vec3 v_position;
in vec3 v_normal;
in vec4 v_albedo;

void main()
{
	vec3 albedo = v_albedo.rgb;
	float alpha = v_albedo.a;
	vec3 n = normalize(v_normal);
	vec3 lc = u_lightCol;
	vec3 ld = normalize(-u_lightDir);

	vec3 a = lc * 0.1;
	vec3 d = lc * max(dot(n, ld), 0.0);

	vec3 c = albedo * (a + d);
	frag_color = vec4(c, alpha);
}
#endif