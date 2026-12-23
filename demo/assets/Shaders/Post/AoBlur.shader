// ForwardPipeline's ambient occlusion blur, one direction at a time: smooths the noise out of the
// occlusion (Source) without bleeding it across edges, by skipping samples at another depth
// (AoDepth, the prepass).
#pragma property Source texture white
#pragma property AoDepth texture black
#pragma property Direction color (1, 0, 0, 0)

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

void main()
{
    vec2 step = Direction.xy / vec2(textureSize(Source, 0));
    float depth = texture(AoDepth, Frag_UV).a;
    float sum = 0.0;
    float weight = 0.0;
    for (int i = -3; i <= 3; i++)
    {
        vec2 uv = Frag_UV + step * float(i);
        float d = texture(AoDepth, uv).a;
        float w = (1.0 - abs(float(i)) / 4.0) * max(0.0, 1.0 - abs(d - depth) / max(0.25, depth * 0.03));
        sum += texture(Source, uv).r * w;
        weight += w;
    }
    float ao = weight > 0.0 ? sum / weight : 1.0;
    Out_Color = vec4(ao, ao, ao, 1.0);
}
#endif
