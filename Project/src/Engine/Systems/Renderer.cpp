#include "Engine/Systems/Renderer.hpp"
#include "Engine/Graphics.hpp"
#include "Engine/Components/Transform.hpp"
#include "Engine/Components/MeshFilter.hpp"
#include "Engine/Components/MeshRenderer.hpp"

using namespace Engine;

void Renderer::Initialize()
{
}

void Renderer::Update()
{
}

struct ModelInstance
{
    Mat4 matrix = Mat4::Identity();
    Vec4 diffuse = Vec4(1, 1, 1, 1);
    Vec4 pbr = Vec4(1, 1, 0.5f, 0);
    Vec4i maps = Vec4i(0, 0, 0, 0);
    Vec4i pbrMaps = Vec4i(0, 0, 0, 0);
};

static std::unordered_map<int, std::vector<ModelInstance>> s_drawCalls;

void Renderer::Render()
{
    s_drawCalls.clear();

    EntityManager::ForEach<Transform, MeshFilter, MeshRenderer>(
        [&](Entity entity, const Transform& trx, const MeshFilter& mf, const MeshRenderer& mr)
        {
            auto& instances = s_drawCalls[mf.GetMesh()];
            ModelInstance instance;
            instance.matrix = Mat4::TRS(trx.GetPosition(), trx.GetRotation(), trx.GetScale());
            instance.diffuse = Vec4(1, 1, 1, 1);
            instance.pbr = Vec4(1, 1, 0.5f, 0);

            const auto& m = mr.GetMaterials();
            instance.maps = Vec4i(m[0], m[1], 0, 0);
            instance.pbrMaps = Vec4i(m[2], m[3], 0, 0);
            instances.emplace_back(instance);
        });

    Graphics::BatchBegin();
    for (const auto& it : s_drawCalls)
    {
        for (const auto& i : it.second)
        {
            Graphics::BatchInstance(i.matrix, i.diffuse, i.pbr, i.maps, i.pbrMaps);
        }
        Graphics::BatchDraw(it.first, it.second.size());
    }
    Graphics::BatchEnd();

    //Graphics.drawBegin(World.modelShader)
    //Graphics.drawSetMat4(0, World.camViewProj)
    //Graphics.drawSetVec3(2, World.camPos)
    //Graphics.drawBindCubemap(3, 1, World.skyboxIrrMap)
    //Graphics.drawBindCubemap(4, 2, World.skyboxPfMap)
    //Graphics.drawBindTexture(5, 3, World.brdfLut)
    //Graphics.drawEnd(Primitive.triangles)
}

void Renderer::Clean()
{
}