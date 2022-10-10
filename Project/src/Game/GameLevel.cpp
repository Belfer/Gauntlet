#include "Game/GameLevel.hpp"

#include "Engine/Log.hpp"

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

static void GenerateCommands(i32 drawCount, std::vector<Resource<MeshData>>& meshes, std::vector<DrawCommand>& cmds)
{
    cmds.clear();

    std::size_t batchCount = meshes.size();
    std::size_t batchSize = drawCount / meshes.size();

    for (std::size_t i = 0; i < batchCount; ++i)
    {
        DrawCommand cmd;
        cmd.mesh = meshes[i];
        cmd.models.resize(batchSize);

        for (std::size_t j = 0; j < batchSize; ++j)
        {
            cmd.models[j].matrix = GetMatrix();
            cmd.models[j].diffuse.x = i; // For testing
        }

        cmds.emplace_back(cmd);
    }
}

void GameLevel::Start()
{
    // Setup render pipeline
    m_pipeline.shader = Graphics::LoadShader(Resource<ShaderData>("/Shaders/Debug.shader"));

    m_meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Shield00_mesh.obj"));
    m_meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Sword00_mesh.obj"));
    m_meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Bow00_mesh.obj"));
    m_meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Axe00_mesh.obj"));
    m_meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Mace00_mesh.obj"));
    m_meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Staff00_mesh.obj"));
    m_pipeline.buffer = Graphics::LoadBuffer(m_meshes);

    std::vector<Resource<TextureData>> textures;
    m_pipeline.texture = Graphics::LoadTexture(textures);

    GenerateCommands(m_drawCount, m_meshes, m_cmds);
}

void GameLevel::Clean()
{
}

void GameLevel::Update(f32 dt)
{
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
        GenerateCommands(m_drawCount, m_meshes, m_cmds);
    ImGui::End();

    for (const auto& cmd : m_cmds)
        Graphics::Queue(cmd);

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
    camera.projection = glm::perspective(70.0f, io.DisplaySize.x / io.DisplaySize.y, 0.1f, 1000.0f);

    //Log::Info("Pos: {}", glm::to_string(g_cameraPos));
    //Log::Info("Rot: {}", glm::to_string(g_cameraRot));
}

void GameLevel::Render()
{
    Graphics::Draw(m_pipeline);
}