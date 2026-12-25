#pragma language slang
// Flat colour, used by ForwardPipeline to draw a mask of the renderers to outline.
#pragma property Color color (1, 1, 1, 1)

#include "Gauntlet.slang"

[shader("vertex")]
float4 vertexMain(SkinnedVertex v) : SV_Position
{
    // The animated pose, so the outline follows the character. Static meshes have no weights.
    float4x4 skin = float4x4(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1);
    if (v.weights.x + v.weights.y + v.weights.z + v.weights.w > 0.01)
        skin = SkinMatrix(v);
    return mul(ViewProjMtx, mul(mul(mul(WorldMtx, skin), MeshMtx), float4(v.position, 1.0)));
}

[shader("fragment")]
float4 pixelMain() : SV_Target { return Color; }
