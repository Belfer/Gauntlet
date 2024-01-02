#include "Framework/Systems/Renderer.hpp"
#include "Framework/Components/Transform.hpp"
#include "Framework/Components/MeshFilter.hpp"
#include "Framework/Components/MeshRenderer.hpp"

#include "Engine/Data.hpp"
#include "Engine/Graphics.hpp"
#include "Engine/Profiler.hpp"

// HIGH TODO: REMOVE THIS!!!
#ifdef EDITOR_BUILD
#include "Editor/SceneView.hpp"
#endif

static Mat4 s_view;
static Mat4 s_proj;

// TODO: Move draw commands to the graphics lib and make it efficient
// This system should only use the fast pipeline of drawing aka. fill draw commands and dispatch
struct DrawCmd
{
	Mat4 matrix;
	const Mesh* mesh;
	const Material* material;
};

static List<DrawCmd> s_drawList;

void Renderer::Initialize()
{
}

void Renderer::Update()
{
}

void Renderer::Render()
{
	const f32 clearColor[] = { 0.1f, 0.1f, 0.1f, 1.0f };

	TextureHandle renderTarget = Graphics::GetCurrentBackBufferRT();
	TextureHandle depthStencil = Graphics::GetDepthBuffer();
	Graphics::ClearRenderTarget(renderTarget, clearColor);
	Graphics::ClearDepthStencil(depthStencil, ClearFlags::DEPTH, 1.0f, 0);
	
	s_drawList.Clear();
	EntityManager::ForEach<Transform, MeshFilter, MeshRenderer>(
		[&](Entity entity, Transform& trx, const MeshFilter& mf, const MeshRenderer& mr)
		{
			if (!mf.GetMesh().IsLoaded() ||
				!mr.GetMaterial().IsLoaded())
				return;

			const auto& matrix = trx.GetMatrix();
			const auto& mesh = mf.GetMesh().GetData<Mesh>();
			const auto& material = mr.GetMaterial().GetData<Material>();
			s_drawList.Add(DrawCmd { matrix, &mesh, &material });
		});

	for (const auto& draw : s_drawList)
	{
#ifdef EDITOR_BUILD
		Mat4 viewProj = SceneView::GetCameraViewProj();
#else
		Mat4 viewProj = Mat4::Identity();
#endif

		draw.material->Bind(viewProj, draw.matrix);
		draw.mesh->Draw();
	}
}

void Renderer::Clean()
{
}