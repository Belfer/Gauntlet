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

// ---------------------------------
#include "Engine/Core/File.hpp"
#include "Engine/Modules/Graphics.serial.hpp"
#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>
// ---------------------------------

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


void Material::CreatePipeline()
{
    const auto& shader = m_shader.GetData<Shader>();
    const char* shaderSrc = shader.GetSource().c_str();

    // Setup
    PipelineInfo pipelineInfo;

    pipelineInfo.numRenderTargets = 1;
    pipelineInfo.renderTargetFormats[0] = Graphics::GetColorBufferFormat();
    pipelineInfo.depthStencilFormat = Graphics::GetDepthBufferFormat();

    pipelineInfo.geomTopology = GeomTopology::TRIANGLES;
    pipelineInfo.faceCull = FaceCull::CCW;
    pipelineInfo.depthEnabled = true;

    ShaderInfo shaderInfo;

    GraphicsHandle vShader;
    shaderInfo.shaderType = ShaderType::VERTEX;
    shaderInfo.source = shaderSrc;
    vShader = Graphics::CreateShader(shaderInfo);

    GraphicsHandle pShader;
    shaderInfo.shaderType = ShaderType::PIXEL;
    shaderInfo.source = shaderSrc;
    pShader = Graphics::CreateShader(shaderInfo);

    LayoutElement layoutElems[] =
    {
        LayoutElement { 0, 0, 3, ValueType::FLOAT32, false },
        LayoutElement { 1, 0, 4, ValueType::FLOAT32, false },
        LayoutElement { 2, 0, 3, ValueType::FLOAT32, false },
        LayoutElement { 3, 0, 3, ValueType::FLOAT32, false },
        LayoutElement { 4, 0, 2, ValueType::FLOAT32, false }
    };

    pipelineInfo.layoutElements = layoutElems;
    pipelineInfo.numElements = 5;

    pipelineInfo.vertShader = vShader;
    pipelineInfo.pixelShader = pShader;

    m_pipeline = Graphics::CreatePipeline(pipelineInfo);

    BufferInfo cbInfo;
    cbInfo.strideBytes = sizeof(Mat4);
    cbInfo.usage = UsageFlags::DYNAMIC;
    cbInfo.bindFlags = BindFlags::UNIFORM_BUFFER;
    cbInfo.cpuAccessFlags = CpuAccessFlags::WRITE;

    m_cbuffer = Graphics::CreateBuffer(cbInfo);

    Graphics::SetStaticVariable(m_pipeline, ShaderType::VERTEX, "Constants", m_cbuffer);

    //ShaderResourceBinding srb;
    //s_pipeline.CreateShaderResourceBinding(&srb, true);
}

void Mesh::Submit()
{
    List<Vertex> vertices;
    vertices.Resize(m_vertices.Count());

    for (SizeType i = 0; i < vertices.Count(); i++)
    {
        auto& v = vertices[i];
        v.position = m_vertices[i];
        v.color = m_colors[i];
        v.normal = m_normals[i];
        v.tangent = m_tangents[i];
        v.uv = m_uvs[i];
    }

    BufferInfo vbInfo;
    vbInfo.strideBytes = sizeof(Vertex);
    vbInfo.usage = UsageFlags::IMMUTABLE;
    vbInfo.bindFlags = BindFlags::VERTEX_BUFFER;

    BufferData vbData;
    vbData.pData = vertices.Data();
    vbData.dataSize = static_cast<u32>(vertices.Count() * sizeof(Vertex));

    vbuffers = Graphics::CreateBuffer(vbInfo, vbData);

    BufferInfo ibInfo;
    ibInfo.usage = UsageFlags::IMMUTABLE;
    ibInfo.bindFlags = BindFlags::INDEX_BUFFER;

    BufferData ibData;
    ibData.pData = m_triangles.Data();
    ibData.dataSize = static_cast<u32>(m_triangles.Count() * sizeof(i32));

    ibuffer = Graphics::CreateBuffer(ibInfo, ibData);
}

template<>
bool ResourceData<Shader>::Load(const String& filename, Shader& data)
{
    std::ifstream is(File::GetPath(filename));
    if (is.fail())
        return false;

    std::stringstream ss;
    ss << is.rdbuf();

    data.SetSource(ss.str());

    return true;
}

template<>
bool ResourceData<Shader>::Save(const String& filename, const Shader& data)
{
    return false;
}

template<>
bool ResourceData<Texture>::Load(const String& filename, Texture& data)
{
    std::ifstream is(File::GetPath(filename), std::ios::binary);
    cereal::PortableBinaryInputArchive archive(is);
    archive(data);

    return true;
}

template<>
bool ResourceData<Texture>::Save(const String& filename, const Texture& data)
{
    // TODO: Use astc compression: https://developer.nvidia.com/astc-texture-compression-for-game-assets
    // Possibly using this lib: https://github.com/ARM-software/astc-encoder

    std::ofstream os(File::GetPath(filename), std::ios::binary);
    cereal::PortableBinaryOutputArchive archive(os);
    archive(data);

    return true;
}

template<>
bool ResourceData<Material>::Load(const String& filename, Material& data)
{
    data.m_shader = Resource::Create<Shader>("[assets]/Environment/Shaders/Simple.shader");
    data.CreatePipeline();

    return true;
}

template<>
bool ResourceData<Material>::Save(const String& filename, const Material& data)
{
    return false;
}

template<>
bool ResourceData<Mesh>::Load(const String& filename, Mesh& data)
{
    std::ifstream is(File::GetPath(filename), std::ios::binary);
    cereal::PortableBinaryInputArchive archive(is);
    archive(data);

    data.Submit();

    return true;
}

template<>
bool ResourceData<Mesh>::Save(const String& filename, const Mesh& data)
{
    // TODO: Use some sort of compression (research needs to be done)

    std::ofstream os(File::GetPath(filename), std::ios::binary);
    cereal::PortableBinaryOutputArchive archive(os);
    archive(data);

    return true;
}