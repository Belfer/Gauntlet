#include "Engine/Systems/Renderer.hpp"
#include "Engine/Data.hpp"
#include "Engine/Graphics.hpp"
#include "Engine/Components/Transform.hpp"
#include "Engine/Components/MeshFilter.hpp"
#include "Engine/Components/MeshRenderer.hpp"

// HIGH TODO: REMOVE THIS!!!
#include "Editor/SceneView.hpp"

using namespace Engine;

void Renderer::Initialize()
{
}

void Renderer::Update()
{
}

struct ModelInstance
{
    ModelInstance(const Mat4& matrix, Material& material)
        : matrix(matrix)
        , material(material)
    {}

    const Mat4& matrix;
    Material& material;
};

struct DrawList
{
    std::unordered_map<Resource<Model>, std::vector<ModelInstance>> drawCalls;
};

static std::unordered_map<Resource<Shader>, DrawList> s_drawLists;

void Renderer::Render()
{
    s_drawLists.clear();
    
    EntityManager::ForEach<Transform, MeshFilter, MeshRenderer>(
        [&](Entity entity, Transform& trx, const MeshFilter& mf, const MeshRenderer& mr)
        {
            const auto& materials = mr.GetMaterials();
            if (materials.size() == 0) return;

            const auto& materialRes = materials[0];
            if (!materialRes.IsLoaded()) return;
            auto& material = materialRes.GetData();

            const auto& shaderRes = material.GetShader();
            if (!shaderRes.IsLoaded()) return;
            auto& shader = shaderRes.GetData();

            const auto& modelRes = mf.GetMesh();            
            if (!modelRes.IsLoaded()) return;
            const auto& model = modelRes.GetData();

            auto& drawList = s_drawLists[shaderRes];
            auto& instances = drawList.drawCalls[modelRes];
            instances.emplace_back(ModelInstance(trx.GetMatrix(), material));
        });
    
    for (const auto& it : s_drawLists)
    {
        Graphics::BatchBegin();
        for (const auto& it2 : it.second.drawCalls)
        {
            for (const auto& i : it2.second)
            {
                Graphics::BatchInstance(i.matrix, i.material);
            }
            Graphics::BatchDraw(it2.first.GetData(), it2.second.size());
        }
        Graphics::BatchEnd();

        //Graphics::DrawSkybox(Data::GetInt("SkyboxShader", DataTarget::GAME), Data::GetInt("Skybox", DataTarget::GAME), Editor::SceneView::GetCameraView(), Editor::SceneView::GetCameraProj());

        Graphics::DrawBegin(it.first.GetData());
        Graphics::DrawSetMat4(0, Editor::SceneView::GetCameraViewProj());
        Graphics::DrawSetVec3(2, Editor::SceneView::GetCameraPos());
        //Graphics::DrawBindCubemap(3, 1, Data::GetInt("SkyboxIrrMap", DataTarget::GAME));
        //Graphics::DrawBindCubemap(4, 2, Data::GetInt("SkyboxPfMap", DataTarget::GAME));
        //Graphics::DrawBindTexture(5, 3, Data::GetInt("BrdfLut", DataTarget::GAME));
        Graphics::DrawEnd(Primitive::TRIANGLES);
    }
}

void Renderer::Clean()
{
}