#include "GauntletGame.hpp"
#include "DummyModule.hpp"
#include "Engine/Module.hpp"

#include "Engine/Window.hpp"
#include "Engine/Graphics.hpp"

#include "Framework/GameObject.hpp"

using namespace Engine;
using namespace Gauntlet;

void GauntletGame::Setup()
{
	Module::Register(&DummyModule::Initialize, &DummyModule::BindApi, &DummyModule::Reload, &DummyModule::Shutdown);
}

void GauntletGame::Config()
{
}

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
static Buffer s_cbuffer;

static Mat4 s_view;
static Mat4 s_proj;

static Buffer s_cubeVertexBuffer;
static Buffer s_cubeIndexBuffer;

void GauntletGame::Init()
{
	// Setup
	PipelineInfo pipelineInfo;

	pipelineInfo.numRenderTargets = 1;
	pipelineInfo.rtFormats[0] = Graphics2::GetColorBufferFormat();
	pipelineInfo.dsFormat = Graphics2::GetDepthBufferFormat();

	pipelineInfo.geomTopology = GeomTopology::TRIANGLES;
	pipelineInfo.faceCull = FaceCull::CCW;
	pipelineInfo.enableDepth = true;

	ShaderInfo shaderInfo;

	Shader2 vShader;
	shaderInfo.shaderType = ShaderType::VERTEX;
	shaderInfo.source = s_vsSrc;
	Graphics2::CreateShader(shaderInfo, vShader);

	Shader2 pShader;
	shaderInfo.shaderType = ShaderType::PIXEL;
	shaderInfo.source = s_psSrc;
	Graphics2::CreateShader(shaderInfo, pShader);

	LayoutElement layoutElems[] =
	{
		LayoutElement { 0, 0, 3, ValueType::FLOAT32, false },
		LayoutElement { 1, 0, 4, ValueType::FLOAT32, false }
	};

	pipelineInfo.layoutElements = layoutElems;
	pipelineInfo.numElements = 2;

	pipelineInfo.vs = vShader;
	pipelineInfo.ps = pShader;

	Graphics2::CreatePipeline(pipelineInfo, s_pipeline);

	BufferInfo cbInfo;
	cbInfo.strideBytes = sizeof(Mat4);
	cbInfo.usage = UsageFlags::DYNAMIC;
	cbInfo.bindFlags = BindFlags::UNIFORM_BUFFER;
	cbInfo.cpuAccessFlags = CpuAccessFlags::WRITE;

	Graphics2::CreateBuffer(cbInfo, s_cbuffer);

	Graphics2::SetStaticVariable(s_pipeline, ShaderType::VERTEX, "Constants", s_cbuffer);

	//ShaderResourceBinding srb;
	//s_pipeline.CreateShaderResourceBinding(&srb, true);

	struct Vertex { Vec3 pos; Vec4 color; };
	Vertex cubeVerts[8] =
	{
		{ Vec3(-1.0f, -1.0f, -1.0f), Vec4(1.0f, 0.0f, 0.0f, 1.0f) },
		{ Vec3(-1.0f, +1.0f, -1.0f), Vec4(0.0f, 1.0f, 0.0f, 1.0f) },
		{ Vec3(+1.0f, +1.0f, -1.0f), Vec4(0.0f, 0.0f, 1.0f, 1.0f) },
		{ Vec3(+1.0f, -1.0f, -1.0f), Vec4(1.0f, 1.0f, 1.0f, 1.0f) },

		{ Vec3(-1.0f, -1.0f, +1.0f), Vec4(1.0f, 1.0f, 0.0f, 1.0f) },
		{ Vec3(-1.0f, +1.0f, +1.0f), Vec4(0.0f, 1.0f, 1.0f, 1.0f) },
		{ Vec3(+1.0f, +1.0f, +1.0f), Vec4(1.0f, 0.0f, 1.0f, 1.0f) },
		{ Vec3(+1.0f, -1.0f, +1.0f), Vec4(0.2f, 0.2f, 0.2f, 1.0f) },
	};

	BufferInfo vbInfo;
	vbInfo.strideBytes = sizeof(Vertex);
	vbInfo.usage = UsageFlags::IMMUTABLE;
	vbInfo.bindFlags = BindFlags::VERTEX_BUFFER;

	BufferData vbData;
	vbData.pData = cubeVerts;
	vbData.dataSize = sizeof(cubeVerts);

	Graphics2::CreateBuffer(vbInfo, vbData, s_cubeVertexBuffer);

	u32 cubeIndices[] =
	{
		2,0,1, 2,3,0,
		4,6,5, 4,7,6,
		0,7,4, 0,3,7,
		1,0,4, 1,4,5,
		1,5,2, 5,6,2,
		3,6,7, 3,2,6
	};

	BufferInfo ibInfo;
	ibInfo.usage = UsageFlags::IMMUTABLE;
	ibInfo.bindFlags = BindFlags::INDEX_BUFFER;

	BufferData ibData;
	ibData.pData = cubeIndices;
	ibData.dataSize = sizeof(cubeIndices);

	Graphics2::CreateBuffer(ibInfo, ibData, s_cubeIndexBuffer);
}

void GauntletGame::Update()
{
	i32 w, h;
	Window::GetSize(&w, &h);
	s_proj = Mat4::Perspective(60, w != 0 ? (f32)w/h : 1, 0.1f, 1000.f);
	s_view = Mat4::LookAt(Vec3(0, 0, -5), Vec3(0, 0, 0), Vec3::Up());
}

void GauntletGame::Render()
{
	const f32 clearColor[] = { 0.350f, 0.350f, 0.350f, 1.0f };

	Texture2 renderTarget = Graphics2::GetCurrentBackBufferRT();
	Texture2 depthStencil = Graphics2::GetDepthBuffer();
	Graphics2::ClearRenderTarget(renderTarget, clearColor);
	Graphics2::ClearDepthStencil(depthStencil, ClearFlags::DEPTH, 1.0f, 0);

	Graphics2::SetPipeline(s_pipeline);

	//MapHelper<float4x4> CBConstants(m_pImmediateContext, m_VSConstants, MAP_WRITE, MAP_FLAG_DISCARD);
	//*CBConstants = m_WorldViewProjMatrix.Transpose();
	auto viewProj = s_proj * s_view;
	BufferData vpData;
	vpData.dataSize = sizeof(Mat4);
	vpData.pData = viewProj.data;
	Graphics2::UpdateBuffer(s_cbuffer, vpData);

	const u64 offset = 0;
	Buffer pBuffs[] = { s_cubeVertexBuffer };
	Graphics2::SetVertexBuffers(0, 1, pBuffs, &offset);
	Graphics2::SetIndexBuffer(s_cubeIndexBuffer, 0);

	//Graphics2::CommitShaderResources(srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

	DrawIndexedAttribs attribs;
	attribs.indexType = ValueType::UINT32;
	attribs.numIndices = 36;
	Graphics2::DrawIndexed(attribs);
}