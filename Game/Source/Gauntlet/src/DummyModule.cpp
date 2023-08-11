#include "DummyModule.hpp"

#include "Engine/Log.hpp"
#include "Engine/Script.hpp"

#include "Engine/Window.hpp"
#include "Engine/Graphics.hpp"

using namespace Engine;
using namespace Gauntlet;

class TestCpp
{
public:
	static void Test()
	{
		Log::Info("Test");
	}
};

void DummyModule::Initialize()
{
	// Setup
	PipelineInfo pi;
	
	pi.numRenderTargets = 1;
	pi.rtFormats[0] = Graphics::GetColorBufferFormat();
	pi.dsFormat = Graphics::GetDepthBufferFormat();

	pi.geomTopology = GeomTopology::TRIANGLES;
	pi.faceCull = FaceCull::CCW;
	pi.enableDepth = true;

	ShaderInfo si;

	Shader2 vs;
	si.shaderType = ShaderType::VERTEX;
	si.source = nullptr;
	Graphics::CreateShader2(si, vs);

	Shader2 ps;
	si.shaderType = ShaderType::PIXEL;
	si.source = nullptr;
	Graphics::CreateShader2(si, ps);

	LayoutElement layoutElems[] =
	{
		LayoutElement { 0, 0, 3, ValueType::FLOAT32, false },
		LayoutElement { 1, 0, 4, ValueType::FLOAT32, false }
	};

	pi.layoutElements = layoutElems;
	pi.numElements = 2;

	pi.vs = vs;
	pi.ps = ps;

	Pipeline pipeline;
	Graphics::CreatePipeline(pi, pipeline);

	BufferInfo bi;
	bi.bytesSize = sizeof(Mat4);
	bi.usage = UsageFlags::DYNAMIC;
	bi.bindFlags = BindFlags::UNIFORM_BUFFER;
	bi.cpuAccessFlags = CpuAccessFlags::WRITE;

	Buffer buffer;
	Graphics::CreateBuffer(bi, buffer);

	//pipeline.GetStaticVariableByName(ShaderType::VERTEX, "Constants").Set(buffer);
	
	//ShaderResourceBinding srb;
	//pipeline.CreateShaderResourceBinding(&srb, true);

	struct Vertex { Vec3 pos; Vec4 color; };
	Vertex cubeVerts[8] =
	{
		{Vec3(-1,-1,-1), Vec4(1,0,0,1)},
		{Vec3(-1,+1,-1), Vec4(0,1,0,1)},
		{Vec3(+1,+1,-1), Vec4(0,0,1,1)},
		{Vec3(+1,-1,-1), Vec4(1,1,1,1)},

		{Vec3(-1,-1,+1), Vec4(1,1,0,1)},
		{Vec3(-1,+1,+1), Vec4(0,1,1,1)},
		{Vec3(+1,+1,+1), Vec4(1,0,1,1)},
		{Vec3(+1,-1,+1), Vec4(0.2f,0.2f,0.2f,1)},
	};

	BufferInfo vBuffInfo;
	vBuffInfo.bytesSize = sizeof(cubeVerts);
	vBuffInfo.usage = UsageFlags::STATIC;
	vBuffInfo.bindFlags = BindFlags::VERTEX_BUFFER;

	BufferData vdata;
	vdata.pData = cubeVerts;
	vdata.dataSize = sizeof(cubeVerts);

	Buffer cubeVertexBuffer;
	Graphics::CreateBuffer(vBuffInfo, vdata, cubeVertexBuffer);

	u32 cubeIndices[] =
	{
		2,0,1, 2,3,0,
		4,6,5, 4,7,6,
		0,7,4, 0,3,7,
		1,0,4, 1,4,5,
		1,5,2, 5,6,2,
		3,6,7, 3,2,6
	};

	BufferInfo iBuffInfo;
	iBuffInfo.bytesSize = sizeof(cubeIndices);
	iBuffInfo.usage = UsageFlags::STATIC;
	iBuffInfo.bindFlags = BindFlags::INDEX_BUFFER;
	
	BufferData idata;
	idata.pData = cubeIndices;
	idata.dataSize = sizeof(cubeIndices);

	Buffer cubeIndexBuffer;
	Graphics::CreateBuffer(iBuffInfo, idata, cubeIndexBuffer);

	// Draw
	const f32 clearColor[] = { 0.350f, 0.350f, 0.350f, 1.0f };

	Texture2 rt = Graphics::GetCurrentBackBufferRT(); 
	Texture2 dt = Graphics::GetDepthBuffer();
	Graphics::ClearRenderTarget(rt, clearColor);
	Graphics::ClearDepthStencil(dt, ClearFlags::DEPTH, 1.0f, 0);

	MapHelper<float4x4> CBConstants(m_pImmediateContext, m_VSConstants, MAP_WRITE, MAP_FLAG_DISCARD);
	*CBConstants = m_WorldViewProjMatrix.Transpose();

	const u64 offset = 0;
	Buffer pBuffs[] = { cubeVertexBuffer };
	Graphics::SetVertexBuffers(0, 1, pBuffs, &offset);// , RESOURCE_STATE_TRANSITION_MODE_TRANSITION, SET_VERTEX_BUFFERS_FLAG_RESET);
	Graphics::SetIndexBuffer(cubeIndexBuffer, 0);// , RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

	Graphics::SetPipeline(pipeline);

	//Graphics::CommitShaderResources(srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

	DrawIndexedAttribs attribs;
	attribs.indexType = ValueType::UINT32;
	attribs.numIndices = 36;
	Graphics::DrawIndexed(attribs);

	Log::Info("Client Initialized");
}

void DummyModule::BindApi()
{
	Script::BeginModule("testcpp");
	{
		Script::BeginClass("TestCpp");
		{
			Script::BindFunction<decltype(&TestCpp::Test), &TestCpp::Test>(true, "test()");
		}
		Script::EndClass();
	}
	Script::EndModule();
}

void DummyModule::Reload()
{
}

void DummyModule::Shutdown()
{
}