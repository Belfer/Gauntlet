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
	pi.rtFormats[0] = Window::GetColorBufferFormat();
	pi.dsFormat = Window::GetDepthBufferFormat();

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

	pi.vs = vs;
	pi.ps = ps;

	Pipeline pipeline;
	Graphics::CreatePipeline(pi, pipeline);

	// Draw
	const f32 clearColor[] = { 0.350f, 0.350f, 0.350f, 1.0f };

	Texture2 rt = Window::GetCurrentBackBufferRT();
	Texture2 dt = Window::GetDepthBuffer();
	Graphics::ClearRenderTarget(rt, clearColor);
	Graphics::ClearDepthStencil(dt, ClearFlags::DEPTH, 1.0f, 0);

	Graphics::SetPipeline(pipeline);

	DrawAttribs attribs;
	attribs.numVertices = 3;
	Graphics::Draw(attribs);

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