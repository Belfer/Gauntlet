#include "Framework/Systems/Renderer.hpp"
#include "Framework/Components/Transform.hpp"
#include "Framework/Components/Camera.hpp"
#include "Framework/Components/MeshFilter.hpp"
#include "Framework/Components/MeshRenderer.hpp"

#include "Engine/Core/Data.hpp"
#include "Engine/Core/Profiler.hpp"

#include "Engine/Modules/Graphics.hpp"

// HIGH TODO: REMOVE THIS!!!
#ifdef EDITOR_BUILD
#include "Editor/SceneView.hpp"
#endif

struct DrawView
{
	Mat4 view;
	Mat4 proj;
	Mat4 viewProj;
};

// TODO: Move draw commands to the graphics lib and make it efficient
// This system should only use the fast pipeline of drawing aka. fill draw commands and dispatch
struct DrawCmd
{
	Mat4 matrix;

	GraphicsHandle vbuffers = INVALID_GRAPHICS_HANDLE;
	GraphicsHandle ibuffer = INVALID_GRAPHICS_HANDLE;
	u32 numIndices = 0;

	GraphicsHandle pipeline = INVALID_GRAPHICS_HANDLE;
	GraphicsHandle cbuffer = INVALID_GRAPHICS_HANDLE;
};

static List<DrawView> s_drawViewList;
static List<DrawCmd> s_drawCmdList;

void Renderer::Initialize()
{
}

void Renderer::Update()
{
	EntityManager::ForEach<Transform>(
		[&](Entity entity, Transform& trx)
		{
			trx.Update();
		});

	EntityManager::ForEach<Camera>(
		[&](Entity entity, Camera& cam)
		{
			cam.Update();
		});
}

void Renderer::Render()
{
	s_drawViewList.Clear();
	EntityManager::ForEach<Transform, Camera>(
		[&](Entity entity, const Transform& trx, const Camera& cam)
		{
			DrawView view;
			view.view = Mat4::LookAt(trx.GetPosition(), trx.GetPosition() + trx.GetRotation() * Vec3(0, 0, 1), Vec3(0, 1, 0));
			view.proj = cam.GetProjection();
			view.viewProj = view.proj * view.view;
			s_drawViewList.Add(view);
		});

	s_drawCmdList.Clear();
	EntityManager::ForEach<Transform, MeshFilter, MeshRenderer>(
		[&](Entity entity, const Transform& trx, const MeshFilter& mf, const MeshRenderer& mr)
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
			cmd.numIndices = static_cast<u32>(mesh.GetTriangles().Count());
			cmd.pipeline = material.GetPipeline();
			cmd.cbuffer = material.GetConstantBuffer();

			s_drawCmdList.Add(cmd);
		});

#ifdef EDITOR_BUILD
	const f32 clearColor[] = { 0.1f, 0.1f, 0.1f, 1.0f };

	GraphicsHandle renderTarget = Graphics::GetCurrentBackBufferRT();
	GraphicsHandle depthStencil = Graphics::GetDepthBuffer();
	Graphics::ClearRenderTarget(renderTarget, clearColor);
	Graphics::ClearDepthStencil(depthStencil, ClearFlags::DEPTH, 1.0f, 0);

	for (const auto& cmd : s_drawCmdList)
	{
		Mat4 viewProj = SceneView::GetCameraViewProj();

		Graphics::SetPipeline(cmd.pipeline);

		Mat4 data[] = { viewProj, cmd.matrix };

		BufferData vpData;
		vpData.dataSize = sizeof(Mat4) * 2;
		vpData.pData = data;
		Graphics::UpdateBuffer(cmd.cbuffer, vpData);

		const u64 offset = 0;
		GraphicsHandle pBuffs[] = { cmd.vbuffers };
		Graphics::SetVertexBuffers(0, 1, pBuffs, &offset);
		Graphics::SetIndexBuffer(cmd.ibuffer, 0);

		//Graphics::CommitShaderResources(srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

		DrawIndexedAttribs attribs;
		attribs.indexType = ValueType::UINT32;
		attribs.numIndices = cmd.numIndices;
		Graphics::DrawIndexed(attribs);
	}
#else
	for (const auto& view : s_drawViewList)
	{
		const f32 clearColor[] = { 0.1f, 0.1f, 0.1f, 1.0f };

		GraphicsHandle renderTarget = Graphics::GetCurrentBackBufferRT();
		GraphicsHandle depthStencil = Graphics::GetDepthBuffer();
		Graphics::ClearRenderTarget(renderTarget, clearColor);
		Graphics::ClearDepthStencil(depthStencil, ClearFlags::DEPTH, 1.0f, 0);

		for (const auto& cmd : s_drawCmdList)
		{
			Graphics::SetPipeline(cmd.pipeline);

			Mat4 data[] = { view.viewProj, cmd.matrix };
			//Mat4 data[] = { Mat4::Identity(), cmd.matrix};

			BufferData vpData;
			vpData.dataSize = sizeof(Mat4) * 2;
			vpData.pData = data;
			Graphics::UpdateBuffer(cmd.cbuffer, vpData);

			const u64 offset = 0;
			GraphicsHandle pBuffs[] = { cmd.vbuffers };
			Graphics::SetVertexBuffers(0, 1, pBuffs, &offset);
			Graphics::SetIndexBuffer(cmd.ibuffer, 0);

			//Graphics::CommitShaderResources(srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

			DrawIndexedAttribs attribs;
			attribs.indexType = ValueType::UINT32;
			attribs.numIndices = cmd.numIndices;
			Graphics::DrawIndexed(attribs);
		}
	}
#endif
}

void Renderer::Clean()
{
}