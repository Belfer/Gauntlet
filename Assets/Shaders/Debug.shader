#ifdef VERT_SHADER
#ifdef GL_ES
    #extension GL_EXT_separate_shader_objects : enable
#else
    #extension GL_ARB_separate_shader_objects : enable
#endif

layout (location = 0) in vec3 position;
layout (location = 1) in vec3 normal;
layout (location = 2) in vec2 texcoord;
layout (location = 3) in uint drawid;
layout (location = 4) in mat4 modelMatrix;

layout (location = 0) out vec3 _position;
layout (location = 1) out vec3 _normal;
layout (location = 2) out vec2 _texcoord;
layout (location = 3) flat out uint _drawid;

void main()
{
    _position = position;
    _normal = normal;
    _texcoord = texcoord;
    _drawid = drawid;
    gl_Position = modelMatrix * vec4(position, 1.0);
}
#endif

#ifdef FRAG_SHADER
#ifdef GL_ES
    #extension GL_EXT_separate_shader_objects : enable
    #extension GL_EXT_shading_language_420pack : enable
#else
    #extension GL_ARB_separate_shader_objects : enable
    #extension GL_ARB_shading_language_420pack : enable
#endif

precision mediump float;

layout (location = 0) in vec3 _position;
layout (location = 1) in vec3 _normal;
layout (location = 2) in vec2 _texcoord;
layout (location = 3) flat in uint _drawid;

layout (location = 0) out vec4 fragColor;

layout (binding = 0) uniform mediump sampler2DArray textureArray;

void main()
{
    fragColor = texture(textureArray, vec3(_texcoord.x, _texcoord.y, float(_drawid) / float(MAX_SAMPLERS)));
}
#endif