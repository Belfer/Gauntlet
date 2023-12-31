struct VertexData
{
    vec3 Position;
    vec4 Color;
    vec3 Normal;
    vec3 Tangent;
    vec2 Uv;
};

#ifdef VERTEX
layout (location = 0) in vec3 vPosition;
layout (location = 1) in vec4 vColor;
layout (location = 2) in vec3 vNormal;
layout (location = 3) in vec3 vTangent;
layout (location = 4) in vec2 vUv;

layout (std140) uniform Constants { mat4 viewProj; };

out VertexData io;

void main()
{
    gl_Position = viewProj * vec4(vPosition, 1.0);

    io.Position = vPosition;
    io.Color = vColor;
    io.Normal = vNormal;
    io.Tangent = vTangent;
    io.Uv = vUv;
}
#endif

#ifdef PIXEL
out vec4 FragColor;

in VertexData io;

void main()
{
    vec3 lightDir = normalize(vec3(2, -3, -1));
    float lDotN = max(0, dot(-lightDir, io.Normal));

    vec3 ambient = vec3(0.1, 0.1, 0.1);
    vec3 diffuse = vec3(0.9, 0.9, 0.9);

    vec3 col = ambient + diffuse * lDotN;
    
    FragColor = vec4(io.Normal, 1);
    //FragColor = vec4(io.Normal, 1);
}
#endif