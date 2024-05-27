#include "GauntletGame.hpp"
#include "DummyModule.hpp"
#include "Engine/Core/Module.hpp"
#include "Engine/Core/File.hpp"
#include "Engine/Modules/Graphics.hpp"

#include "Framework/Systems/Renderer.hpp"

static GraphicsHandle g_vshader = INVALID_GRAPHICS_HANDLE;
static GraphicsHandle g_pshader = INVALID_GRAPHICS_HANDLE;
static GraphicsHandle g_pipeline = INVALID_GRAPHICS_HANDLE;
static GraphicsHandle g_vbuffer = INVALID_GRAPHICS_HANDLE;

void GauntletGame::Setup()
{
	Module::Register(&DummyModule::Initialize, &DummyModule::BindApi, &DummyModule::Reload, &DummyModule::Shutdown);
}

void GauntletGame::Configure()
{
}

void GauntletGame::Initialize()
{
	SystemManager::AddSystem<Renderer>();

	//String ssrc = File::ReadTextFile("[assets]/Shaders/test.shader");
	//
	//// Create vertex shader
	//{
	//	ShaderInfo shaderInfo;
	//	shaderInfo.shaderType = ShaderType::VERTEX;
	//	shaderInfo.source = ssrc.c_str();
	//	g_vshader = Graphics::CreateShader(shaderInfo);
	//}
	//
	//// Create pixel shader
	//{
	//	ShaderInfo shaderInfo;
	//	shaderInfo.shaderType = ShaderType::PIXEL;
	//	shaderInfo.source = ssrc.c_str();
	//	g_pshader = Graphics::CreateShader(shaderInfo);
	//}
	//
	//// Create pipeline
	//{
	//	PipelineInfo pipelineInfo;
	//	
	//	pipelineInfo.numRenderTargets = 1;
	//	pipelineInfo.renderTargetFormats[0] = Graphics::GetColorBufferFormat();
	//	pipelineInfo.depthStencilFormat = Graphics::GetDepthBufferFormat();
	//
	//	pipelineInfo.geomTopology = GeomTopology::TRIANGLES;
	//	pipelineInfo.faceCull = FaceCull::CCW;
	//	pipelineInfo.depthEnabled = true;
	//
	//	pipelineInfo.vertShader = g_vshader;
	//	pipelineInfo.pixelShader = g_pshader;
	//
	//	//PipelineConstant constants[] =
	//	//{
	//	//	PipelineConstant{ ShaderType::VERTEX, sizeof(float) * 0, sizeof(float) * 4 }
	//	//};
	//	//pipelineInfo.constants = constants;
	//	pipelineInfo.numConstants = 0;
	//
	//	SamplerInfo samplerLinearClamp
	//	{
	//		//FILTER_TYPE_LINEAR, FILTER_TYPE_LINEAR, FILTER_TYPE_LINEAR,
	//		//TEXTURE_ADDRESS_CLAMP, TEXTURE_ADDRESS_CLAMP, TEXTURE_ADDRESS_CLAMP
	//	};
	//	
	//	ImmutableSampler immutableSamplers[] =
	//	{
	//		ImmutableSampler { ShaderType::PIXEL, "sTexture", samplerLinearClamp }
	//	};
	//	pipelineInfo.immutableSamplers = immutableSamplers;
	//	pipelineInfo.numImmutableSamplers = 0;
	//
	//	//LayoutElement layoutElems[] =
	//	//{
	//	//	LayoutElement { 0, 0, 2, ValueType::FLOAT32, false },
	//	//	LayoutElement { 1, 0, 2, ValueType::FLOAT32, false },
	//	//	LayoutElement { 2, 0, 4, ValueType::UINT8, true }
	//	//};
	//	//pipelineInfo.layoutElements = layoutElems;
	//	pipelineInfo.numElements = 0;
	//
	//	g_pipeline = Graphics::CreatePipeline(pipelineInfo);
	//}
}

void GauntletGame::Update()
{
}
 
void GauntletGame::Render()
{
	//f32 clear[] = { 1, 0, 1, 1 };
	//Graphics::ClearRenderTarget(0, clear);
	//
	//Graphics::SetPipeline(g_pipeline);
	//
	//DrawAttribs attribs;
	//Graphics::Draw(attribs);
}