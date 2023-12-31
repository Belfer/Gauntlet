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
	Mesh mesh;
	Material material;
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
	const f32 clearColor[] = { 0.350f, 0.350f, 0.350f, 1.0f };

	TextureHandle renderTarget = Graphics::GetCurrentBackBufferRT();
	TextureHandle depthStencil = Graphics::GetDepthBuffer();
	Graphics::ClearRenderTarget(renderTarget, clearColor);
	Graphics::ClearDepthStencil(depthStencil, ClearFlags::DEPTH, 1.0f, 0);
	
	s_drawList.Clear();
	EntityManager::ForEach<Transform, MeshFilter, MeshRenderer>(
		[&](Entity entity, Transform& trx, const MeshFilter& mf, const MeshRenderer& mr)
		{
			const auto& matrix = trx.GetMatrix();
			const auto& mesh = mf.GetMesh().GetData<Mesh>();
			const auto& material = mr.GetMaterial().GetData<Material>();
			s_drawList.Add(DrawCmd { matrix, mesh, material });
		});

	for (const auto& draw : s_drawList)
	{
#ifdef EDITOR_BUILD
		Mat4 viewProj = SceneView::GetCameraViewProj() * draw.matrix;
#else
		Mat4 viewProj = draw.matrix;
#endif

		draw.material.Bind(viewProj);
		draw.mesh.Draw();
	}
}

void Renderer::Clean()
{
}