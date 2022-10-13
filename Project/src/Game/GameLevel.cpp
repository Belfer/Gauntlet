#include "Game/GameLevel.hpp"

#include "Engine/Log.hpp"
#include "Engine/Time.hpp"
#include "Engine/ResourceData.hpp"

#include <imgui.h>
#include <GLFW/glfw3.h>

static glm::mat4 GetMatrix()
{
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, glm::ballRand(2.0f) + glm::vec3(glm::circularRand(5.0f), 0.0f));
    model = glm::rotate(model, glm::linearRand(0.0f, glm::radians(360.0f)), glm::sphericalRand(1.0f));
    model = glm::scale(model, glm::vec3(1.0f));
    return model;
}

static void GenerateGameObjects(i32 drawCount, std::vector<Resource<MeshData>>& meshes, std::vector<GameObject>& objs, Pipeline& pipeline)
{
    objs.clear();
    objs.resize(drawCount);
    for (auto& obj : objs)
    {
        obj.mesh = meshes[glm::linearRand(0, (i32)meshes.size() - 1)];
        obj.matrix = GetMatrix();
    }

    //Graphics::ClearDrawCalls(pipeline);
    //for (const auto& obj : objs)
    //    Graphics::DrawStatic(pipeline, obj.mesh, obj.matrix);
    //Graphics::GenerateDrawCalls(pipeline);
}

void GameLevel::Start()
{
    // Setup render pipeline
    m_pipeline.dirLight.direction = glm::vec3(0.0f, -1.0f, 0.0f);
    m_pipeline.dirLight.color = glm::vec3(0.9f, 0.9f, 0.9f);
    m_pipeline.dirLight.intensity = 2.0f;

    m_pipeline.litShader = Resource<ShaderData>("/Shaders/Model.shader");

    m_pipeline.meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Shield00_mesh.obj"));
    m_pipeline.meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Sword00_mesh.obj"));
    m_pipeline.meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Bow00_mesh.obj"));
    m_pipeline.meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Axe00_mesh.obj"));
    m_pipeline.meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Mace00_mesh.obj"));
    m_pipeline.meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Staff00_mesh.obj"));

    Pipeline::Settings settings;
    settings.textureSize = 128;
    Graphics::LoadPipeline(m_pipeline, settings);

    GenerateGameObjects(m_drawCount, m_pipeline.meshes, m_gameObjects, m_pipeline);
}

void GameLevel::Clean()
{
    Graphics::UnloadPipeline(m_pipeline);
}

void GameLevel::Update(f32 dt)
{
    //Time timer;
    //timer.Start();

    m_frames++;
    m_timer += dt;
    if (m_timer >= 1.0f)
    {
        m_fps = m_frames / m_timer;
        m_frames = 0;
        m_timer -= 1.0f;
    }

    ImGui::Begin("Debug");
    ImGui::Text(fmt::format("Average FPS: {:.2f}", m_fps).c_str());
    if (ImGui::SliderInt("Draw count", &m_drawCount, 1, 10000))
        GenerateGameObjects(m_drawCount, m_pipeline.meshes, m_gameObjects, m_pipeline);
    ImGui::End();

    const auto& io = ImGui::GetIO();
    auto& camera = m_pipeline.camera;

    glm::vec3 turn = glm::vec3(0);
    turn.x += io.MouseDelta.y;
    turn.y -= io.MouseDelta.x;
    if (io.MouseDown[1]) camera.rotation += turn * 0.01f;
    camera.rotation.x = glm::clamp(camera.rotation.x, glm::radians(-89.0f), glm::radians(89.0f));
    glm::quat rot = glm::quat(camera.rotation);

    glm::vec3 move = glm::vec3(0);
    if (io.KeysDown[GLFW_KEY_W])
        move.z += 1;
    if (io.KeysDown[GLFW_KEY_S])
        move.z -= 1;
    if (io.KeysDown[GLFW_KEY_Q])
        move.y += 1;
    if (io.KeysDown[GLFW_KEY_E])
        move.y -= 1;
    if (io.KeysDown[GLFW_KEY_A])
        move.x += 1;
    if (io.KeysDown[GLFW_KEY_D])
        move.x -= 1;
    camera.position += rot * move * dt;

    camera.view = glm::lookAt(camera.position, camera.position + rot * glm::vec3(0, 0, 1), glm::vec3(0, 1, 0));
    f32 aspect = io.DisplaySize.y != 0 ? io.DisplaySize.x / io.DisplaySize.y : 1.0f;
    camera.projection = glm::perspective(70.0f, aspect, 0.1f, 1000.0f);

    //Log::Info("Pos: {}", glm::to_string(g_cameraPos));
    //Log::Info("Rot: {}", glm::to_string(g_cameraRot));

    //Log::Info("Update    {:.2f}ms", timer.Elapsed() * 1000);
}

void GameLevel::Render()
{
    //Time timer;
    //
    //timer.Start();
    for (const auto& obj : m_gameObjects)
        Graphics::DrawStatic(m_pipeline, obj.mesh, obj.matrix);
    //Log::Info("DrawStatic           {:.2f}ms", timer.Elapsed() * 1000);
    
    //timer.Start();
    Graphics::GenerateDrawCommands(m_pipeline);
    //Log::Info("GenerateDrawCalls    {:.2f}ms", timer.Elapsed() * 1000);

    //timer.Start();
    Graphics::DrawCommands(m_pipeline);
    //Log::Info("DrawCommands         {:.2f}ms", timer.Elapsed() * 1000);

    //timer.Start();
    Graphics::ClearDrawCommands(m_pipeline);
    //Log::Info("ClearDrawCommands    {:.2f}ms", timer.Elapsed() * 1000);

    //Log::Info("Render    {:.2f}ms", timer.Elapsed() * 1000);
}