#ifdef VERT_SHADER
layout (location = 0) in vec3 iPosition;
layout (location = 1) in vec3 iNormal;
layout (location = 2) in vec3 iTangent;
layout (location = 3) in vec2 iTexCoord;
layout (location = 4) in mat4 iModelMatrix;
layout (location = 8) in uint iMaterial;
layout (location = 12) in uint iDrawId;

layout (location = 0) out vec3 ioPosition;
layout (location = 1) out vec3 ioNormal;
layout (location = 2) out vec2 ioTexCoord;
layout (location = 3) flat out uint ioMaterial;
layout (location = 4) flat out uint ioDrawId;

layout (location = 0) uniform mat4 uView;
layout (location = 1) uniform mat4 uProjection;

void main()
{
    ioPosition = iPosition;
    ioNormal = iNormal;
    ioTexCoord = iTexCoord;
    ioMaterial = iMaterial;
    ioDrawId = iDrawId;
    gl_Position = uProjection * uView * iModelMatrix * vec4(iPosition, 1.0);
}
#endif

#ifdef FRAG_SHADER
precision mediump float;

layout (location = 0) in vec3 ioPosition;
layout (location = 1) in vec3 ioNormal;
layout (location = 2) in vec2 ioTexCoord;
layout (location = 3) flat in uint ioMaterial;
layout (location = 4) flat in uint ioDrawId;

layout (location = 0) out vec4 oFragColor;

layout (binding = 0) uniform mediump sampler2DArray uTextureArray;

void main()
{
    oFragColor = texture(uTextureArray, vec3(ioTexCoord.x, ioTexCoord.y, ioMaterial));
}
#endif