#include "GauntletGame.hpp"
#include "DummyModule.hpp"
#include "Engine/Module.hpp"

#include "Engine/Window.hpp"
#include "Engine/Graphics.hpp"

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
"out vec4 oCol;\n"
"void main()\n"
"{\n"
"   gl_Position = vec4(vec3(aPos.x, aPos.y, aPos.z) * 0.5, 1.0);\n"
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

	//BufferInfo cbInfo;
	//cbInfo.bytesSize = sizeof(Mat4);
	//cbInfo.usage = UsageFlags::DYNAMIC;
	//cbInfo.bindFlags = BindFlags::UNIFORM_BUFFER;
	//cbInfo.cpuAccessFlags = CpuAccessFlags::WRITE;
	//Buffer cbuffer;
	//Graphics2::CreateBuffer(cbInfo, cbuffer);
	//s_pipeline.GetStaticVariableByName(ShaderType::VERTEX, "Constants").Set(cbuffer);
	//ShaderResourceBinding srb;
	//s_pipeline.CreateShaderResourceBinding(&srb, true);

	struct Vertex { Vec3 pos; Vec4 color; };
	Vertex cubeVerts[8] =
	{
		{ Vec3(-1.0f, -1.0f, -1.0f), Vec4(1.0f, 0.0f, 0.0f, 1.0f)},
		{ Vec3(-1.0f, +1.0f, -1.0f), Vec4(0.0f, 1.0f, 0.0f, 1.0f)},
		{ Vec3(+1.0f, +1.0f, -1.0f), Vec4(0.0f, 0.0f, 1.0f, 1.0f)},
		{ Vec3(+1.0f, -1.0f, -1.0f), Vec4(1.0f, 1.0f, 1.0f, 1.0f)},

		{ Vec3(-1.0f, -1.0f, +1.0f), Vec4(1.0f, 1.0f, 0.0f, 1.0f)},
		{ Vec3(-1.0f, +1.0f, +1.0f), Vec4(0.0f, 1.0f, 1.0f, 1.0f)},
		{ Vec3(+1.0f, +1.0f, +1.0f), Vec4(1.0f, 0.0f, 1.0f, 1.0f)},
		{ Vec3(+1.0f, -1.0f, +1.0f), Vec4(0.2f, 0.2f, 0.2f, 1.0f)},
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