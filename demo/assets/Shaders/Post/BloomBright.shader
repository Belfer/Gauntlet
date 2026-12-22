// meta: {"format":2,"uuid":"730db5ab-8370-4dd9-a428-1312ec72719a","type":"Shader","version":1}
// Bloom, first step: keeps what is brighter than Threshold (in scene HDR, before exposure),
// downsampled with four bilinear taps.
#pragma property Source texture black
#pragma property Threshold float 0.75 range(0, 4)
#pragma property Knee float 0.4 range(0, 1)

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
    vec2 texel = 1.0 / vec2(textureSize(Source, 0));
    vec3 c = texture(Source, Frag_UV + texel * vec2(-0.5, -0.5)).rgb
           + texture(Source, Frag_UV + texel * vec2( 0.5, -0.5)).rgb
           + texture(Source, Frag_UV + texel * vec2(-0.5,  0.5)).rgb
           + texture(Source, Frag_UV + texel * vec2( 0.5,  0.5)).rgb;
    c *= 0.25;

    // Soft knee: fades in around the threshold instead of cutting.
    float brightness = max(c.r, max(c.g, c.b));
    float soft = clamp(brightness - Threshold + Knee, 0.0, 2.0 * Knee);
    soft = soft * soft / (4.0 * Knee + 0.0001);
    float weight = max(soft, brightness - Threshold) / max(brightness, 0.0001);

    Out_Color = vec4(c * weight, 1.0);
}
#endif
