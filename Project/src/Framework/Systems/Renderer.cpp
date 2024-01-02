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

	Handle vbuffers = INVALID_HANDLE;
	Handle ibuffer = INVALID_HANDLE;
	u32 numIndices = 0;

	Handle pipeline = INVALID_HANDLE;
	Handle cbuffer = INVALID_HANDLE;
};

static List<DrawCmd> s_drawCmdList;

void Renderer::Initialize()
{
}

void Renderer::Update()
{
}

void Renderer::Render()
{
	const f32 clearColor[] = { 0.1f, 0.1f, 0.1f, 1.0f };

	Handle renderTarget = Graphics::GetCurrentBackBufferRT();
	Handle depthStencil = Graphics::GetDepthBuffer();
	Graphics::ClearRenderTarget(renderTarget, clearColor);
	Graphics::ClearDepthStencil(depthStencil, ClearFlags::DEPTH, 1.0f, 0);
	
	s_drawCmdList.Clear();
	EntityManager::ForEach<Transform, MeshFilter, MeshRenderer>(
		[&](Entity entity, Transform& trx, const MeshFilter& mf, const MeshRenderer& mr)
		{
			if (!mf.GetMesh().IsLoaded() ||
				!mr.GetMaterial().IsLoaded())
				return;

			const auto& matrix = trx.GetMatrix();
			const auto& mesh = mf.GetMesh().GetData<Mesh>();
			const auto& material = mr.GetMaterial().GetData<Material>();

			DrawCmd cmd;
			cmd.matrix = matrix;
			cmd.vbuffers = mesh.GetVertexBuffers();
			cmd.ibuffer = mesh.GetIndexBuffer();
			cmd.numIndices = mesh.GetTriangles().Count();
			cmd.pipeline = material.GetPipeline();
			cmd.cbuffer = material.GetConstantBuffer();

			s_drawCmdList.Add(cmd);
		});

	for (const auto& cmd : s_drawCmdList)
	{
#ifdef EDITOR_BUILD
		Mat4 viewProj = SceneView::GetCameraViewProj();
#else
		Mat4 viewProj = Mat4::Identity();
#endif

		Graphics::SetPipeline(cmd.pipeline);

		Mat4 data[] = { viewProj, cmd.matrix };

		BufferData vpData;
		vpData.dataSize = sizeof(Mat4) * 2;
		vpData.pData = data;
		Graphics::UpdateBuffer(cmd.cbuffer, vpData);

		const u64 offset = 0;
		Handle pBuffs[] = { cmd.vbuffers };
		Graphics::SetVertexBuffers(0, 1, pBuffs, &offset);
		Graphics::SetIndexBuffer(cmd.ibuffer, 0);

		//Graphics::CommitShaderResources(srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

		DrawIndexedAttribs attribs;
		attribs.indexType = ValueType::UINT32;
		attribs.numIndices = cmd.numIndices;
		Graphics::DrawIndexed(attribs);
	}
}

void Renderer::Clean()
{
}