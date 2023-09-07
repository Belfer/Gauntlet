#include "Framework/Systems/Renderer.hpp"
#include "Framework/Components/Transform.hpp"
#include "Framework/Components/MeshFilter.hpp"
#include "Framework/Components/MeshRenderer.hpp"

#include "Engine/Data.hpp"
#include "Engine/Graphics.hpp"

using namespace Engine;

// HIGH TODO: REMOVE THIS!!!
#ifdef EDITOR_BUILD
#include "Editor/SceneView.hpp"
using namespace Editor;
#endif

const char* s_vsSrc =
"layout (location = 0) in vec3 aPos;\n"
"layout (location = 1) in vec4 aCol;\n"
"layout (std140) uniform Constants { mat4 viewProj; };\n"
"out vec4 oCol;\n"
"void main()\n"
"{\n"
"   gl_Position = viewProj * vec4(aPos, 1.0);\n"
"   oCol = aCol;\n"
"}\0";

const char* s_psSrc =
"in vec4 oCol;\n"
"out vec4 FragColor;\n"
"void main()\n"
"{\n"
"   FragColor = oCol;\n"
"}\n\0";

static Pipeline s_pipeline;
static BufferHandle s_cbuffer;

static Mat4 s_view;
static Mat4 s_proj;

//static BufferHandle s_cubeVertexBuffer;
//static BufferHandle s_cubeIndexBuffer;

void Renderer::Initialize()
{
	// Setup
	PipelineInfo pipelineInfo;

	pipelineInfo.numRenderTargets = 1;
	pipelineInfo.rtFormats[0] = Graphics::GetColorBufferFormat();
	pipelineInfo.dsFormat = Graphics::GetDepthBufferFormat();

	pipelineInfo.geomTopology = GeomTopology::TRIANGLES;
	pipelineInfo.faceCull = FaceCull::CCW;
	pipelineInfo.enableDepth = true;

	ShaderInfo shaderInfo;

	ShaderHandle vShader;
	shaderInfo.shaderType = ShaderType::VERTEX;
	shaderInfo.source = s_vsSrc;
	Graphics::CreateShader(shaderInfo, vShader);

	ShaderHandle pShader;
	shaderInfo.shaderType = ShaderType::PIXEL;
	shaderInfo.source = s_psSrc;
	Graphics::CreateShader(shaderInfo, pShader);

	LayoutElement layoutElems[] =
	{
		LayoutElement { 0, 0, 3, ValueType::FLOAT32, false },
		LayoutElement { 1, 0, 4, ValueType::FLOAT32, false }
	};

	pipelineInfo.layoutElements = layoutElems;
	pipelineInfo.numElements = 2;

	pipelineInfo.vs = vShader;
	pipelineInfo.ps = pShader;

	Graphics::CreatePipeline(pipelineInfo, s_pipeline);

	BufferInfo cbInfo;
	cbInfo.strideBytes = sizeof(Mat4);
	cbInfo.usage = UsageFlags::DYNAMIC;
	cbInfo.bindFlags = BindFlags::UNIFORM_BUFFER;
	cbInfo.cpuAccessFlags = CpuAccessFlags::WRITE;

	Graphics::CreateBuffer(cbInfo, s_cbuffer);

	Graphics::SetStaticVariable(s_pipeline, ShaderType::VERTEX, "Constants", s_cbuffer);

	//ShaderResourceBinding srb;
	//s_pipeline.CreateShaderResourceBinding(&srb, true);

	//struct Vertex { Vec3 pos; Vec4 color; };
	//Vertex cubeVerts[8] =
	//{
	//	{ Vec3(-1.0f, -1.0f, -1.0f), Vec4(1.0f, 0.0f, 0.0f, 1.0f) },
	//	{ Vec3(-1.0f, +1.0f, -1.0f), Vec4(0.0f, 1.0f, 0.0f, 1.0f) },
	//	{ Vec3(+1.0f, +1.0f, -1.0f), Vec4(0.0f, 0.0f, 1.0f, 1.0f) },
	//	{ Vec3(+1.0f, -1.0f, -1.0f), Vec4(1.0f, 1.0f, 1.0f, 1.0f) },
	//
	//	{ Vec3(-1.0f, -1.0f, +1.0f), Vec4(1.0f, 1.0f, 0.0f, 1.0f) },
	//	{ Vec3(-1.0f, +1.0f, +1.0f), Vec4(0.0f, 1.0f, 1.0f, 1.0f) },
	//	{ Vec3(+1.0f, +1.0f, +1.0f), Vec4(1.0f, 0.0f, 1.0f, 1.0f) },
	//	{ Vec3(+1.0f, -1.0f, +1.0f), Vec4(0.2f, 0.2f, 0.2f, 1.0f) },
	//};
	//
	//BufferInfo vbInfo;
	//vbInfo.strideBytes = sizeof(Vertex);
	//vbInfo.usage = UsageFlags::IMMUTABLE;
	//vbInfo.bindFlags = BindFlags::VERTEX_BUFFER;
	//
	//BufferData vbData;
	//vbData.pData = cubeVerts;
	//vbData.dataSize = sizeof(cubeVerts);
	//
	//Graphics::CreateBuffer(vbInfo, vbData, s_cubeVertexBuffer);
	//
	//u32 cubeIndices[] =
	//{
	//	2,0,1, 2,3,0,
	//	4,6,5, 4,7,6,
	//	0,7,4, 0,3,7,
	//	1,0,4, 1,4,5,
	//	1,5,2, 5,6,2,
	//	3,6,7, 3,2,6
	//};
	//
	//BufferInfo ibInfo;
	//ibInfo.usage = UsageFlags::IMMUTABLE;
	//ibInfo.bindFlags = BindFlags::INDEX_BUFFER;
	//
	//BufferData ibData;
	//ibData.pData = cubeIndices;
	//ibData.dataSize = sizeof(cubeIndices);
	//
	//Graphics::CreateBuffer(ibInfo, ibData, s_cubeIndexBuffer);
}

void Renderer::Update()
{
}

struct DrawCmd
{
	Mat4 matrix;
	Mesh mesh;
	Material material;
};

void Renderer::Render()
{
	std::vector<DrawCmd> drawList;
	EntityManager::ForEach<Transform, MeshFilter, MeshRenderer>(
		[&](Entity entity, Transform& trx, const MeshFilter& mf, const MeshRenderer& mr)
		{
			DrawCmd cmd;
			cmd.matrix = trx.GetMatrix();
			cmd.mesh = mf.GetMesh().GetData<Mesh>();
			//cmd.material = mr.GetMaterial().GetData<Material>();
			drawList.emplace_back(cmd);
		});

	const f32 clearColor[] = { 0.350f, 0.350f, 0.350f, 1.0f };

	TextureHandle renderTarget = Graphics::GetCurrentBackBufferRT();
	TextureHandle depthStencil = Graphics::GetDepthBuffer();
	Graphics::ClearRenderTarget(renderTarget, clearColor);
	Graphics::ClearDepthStencil(depthStencil, ClearFlags::DEPTH, 1.0f, 0);

	for (auto& draw : drawList)
	{
#ifdef EDITOR_BUILD
		Mat4 viewProj = SceneView::GetCameraViewProj() * draw.matrix;
#else
		Mat4 viewProj = draw.matrix;
#endif

		Graphics::SetPipeline(s_pipeline);

		BufferData vpData;
		vpData.dataSize = sizeof(Mat4);
		vpData.pData = viewProj.data;
		Graphics::UpdateBuffer(s_cbuffer, vpData);

		//const u64 offset = 0;
		//BufferHandle pBuffs[] = { s_cubeVertexBuffer };
		//Graphics::SetVertexBuffers(0, 1, pBuffs, &offset);
		//Graphics::SetIndexBuffer(s_cubeIndexBuffer, 0);
		
		//Graphics::CommitShaderResources(srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

		//DrawIndexedAttribs attribs;
		//attribs.indexType = ValueType::UINT32;
		//attribs.numIndices = 36;
		//Graphics::DrawIndexed(attribs);

		draw.mesh.Draw();
	}
}

void Renderer::Clean()
{
}