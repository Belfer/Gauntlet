// meta: {"format":2,"uuid":"c0da8e50-29b9-4270-941e-74a4a67b3176","type":"Shader","version":1}
// Bloom, second step: a 9-tap Gaussian along Direction (run once across, once down).
#pragma property Source texture black
#pragma property Direction vector (1, 0, 0, 0)
#pragma property Spread float 1.5 range(0.5, 4)

#ifdef VERTEX
out vec2 Frag_UV;

void main()
{
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    Frag_UV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
#endif

#ifdef PIXEL
in vec2 Frag_UV;
layout (location = 0) out vec4 Out_Color;

const float WEIGHTS[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);

void main()
{
    vec2 step = Direction.xy * Spread / vec2(textureSize(Source, 0));
    vec3 c = texture(Source, Frag_UV).rgb * WEIGHTS[0];
    for (int i = 1; i < 5; i++)
    {
        c += texture(Source, Frag_UV + step * float(i)).rgb * WEIGHTS[i];
        c += texture(Source, Frag_UV - step * float(i)).rgb * WEIGHTS[i];
    }
    Out_Color = vec4(c, 1.0);
}
#endif
