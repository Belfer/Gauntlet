#include "Game/Levels/LevelMenu.hpp"

#include <Framework/Application.hpp>
#include <Framework/AudioLoader.hpp>
#include <Framework/TextureLoader.hpp>
#include <Framework/ShaderLoader.hpp>
#include <Framework/ModelLoader.hpp>
#include <Framework/Physics3DManager.hpp>
#include <Framework/Scripts/Transform3DScript.hpp>
#include <Framework/Scripts/ModelScript.hpp>
#include <Framework/Scripts/Body3DScript.hpp>

#include "Game/Scripts/HudScript.hpp"
#include "Game/Scripts/MenuScript.hpp"
#include "Game/SpawnUtils.hpp"

using namespace Metro;

void LevelMenu::Load(Application& app)
{
    auto& camera = app.GetCamera();
    camera.SetClearColor(vec4(0.2f, 0.1f, 0.1f, 1.f));
    camera.SetForwardVector(vec3(1, 0, 0));
    camera.SetUpVector(vec3(0, 0, 1));
    camera.SetProjectionMode(ProjectionMode::PERSPECTIVE);
    camera.SetFov(60.0f);
    
    auto& dirLight = app.GetDirectionalLight();
    dirLight.color = vec3(0.9f, 0.6f, 0.6f);
    dirLight.direction = Math::FromAngles(vec3(180.f, -30.f, 0.f)) * vec3(0.f, 0.f, 1.f);
    dirLight.intensity = 1.5f;

    std::vector<std::string> resources;
    {
        resources.emplace_back("/Audio/GameSong.wav");

        resources.emplace_back("/Shaders/Model.shader");
        resources.emplace_back("/Shaders/Weapon.shader");

        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Arrow00_mesh.obj");
        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Arrow00_diff.png");

        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Axe00_mesh.obj");
        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Axe00_diff.png");

        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Bow00_mesh.obj");
        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Bow00_diff.png");

        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Knife00_mesh.obj");
        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Knife00_diff.png");

        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Mace00_mesh.obj");
        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Mace00_diff.png");

        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Shield00_mesh.obj");
        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Shield00_diff.png");

        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Staff00_mesh.obj");
        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Staff00_diff.png");

        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Sword00_mesh.obj");
        resources.emplace_back("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Sword00_diff.png");
    }

    auto& resourceManager = app.GetResourceManager();
    resourceManager.LoadResources(resources);

    // Setup scene
    auto& gameObjectManager = app.GetGameObjectManager();

    GameObject menu = gameObjectManager.CreateGameObject();
    {
        menu.AddScript<MenuScript>();
        //menu.AddScript<FreeLookScript>();
    }

    GameObject weapon1 = gameObjectManager.CreateGameObject();
    {
        auto& trx = weapon1.AddScript<Transform3DScript>();
        trx.SetRotation(Math::FromAngles(vec3(100.f, 10.f, -10.f)));
        trx.SetPosition(vec3(-0.076455f, -0.157205f, 0.059039f));

        auto& modelScript = weapon1.AddScript<ModelScript>();
        Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 0.25f;
        model.shaderHandle = ResourceDatabase::MakeHandle<ShaderResource>("/Shaders/Model.shader");
        model.modelHandle = ResourceDatabase::MakeHandle<ModelResource>("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Arrow00_mesh.obj");
        model.albedoTexHandle = ResourceDatabase::MakeHandle<TextureResource>("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Arrow00_diff.png");
        modelScript.AddModel("Model", model);
    }

    GameObject weapon2 = gameObjectManager.CreateGameObject();
    {
        auto& trx = weapon2.AddScript<Transform3DScript>();
        trx.SetRotation(Math::FromAngles(vec3(85.f, 5.f, 180.f)));
        trx.SetPosition(vec3(-0.064436f, 0.305513f, -0.167113f));

        auto& modelScript = weapon2.AddScript<ModelScript>();
        Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 0.25f;
        model.shaderHandle = ResourceDatabase::MakeHandle<ShaderResource>("/Shaders/Model.shader");
        model.modelHandle = ResourceDatabase::MakeHandle<ModelResource>("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Axe00_mesh.obj");
        model.albedoTexHandle = ResourceDatabase::MakeHandle<TextureResource>("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Axe00_diff.png");
        modelScript.AddModel("Model", model);
    }

    GameObject weapon3 = gameObjectManager.CreateGameObject();
    {
        auto& trx = weapon3.AddScript<Transform3DScript>();
        trx.SetRotation(Math::FromAngles(vec3(90.f, -5.f, 5.f)));
        trx.SetPosition(vec3(-0.022517f, -0.292857f, -0.047641f));

        auto& modelScript = weapon3.AddScript<ModelScript>();
        Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 0.25f;
        model.shaderHandle = ResourceDatabase::MakeHandle<ShaderResource>("/Shaders/Model.shader");
        model.modelHandle = ResourceDatabase::MakeHandle<ModelResource>("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Bow00_mesh.obj");
        model.albedoTexHandle = ResourceDatabase::MakeHandle<TextureResource>("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Bow00_diff.png");
        modelScript.AddModel("Model", model);
    }

    GameObject weapon4 = gameObjectManager.CreateGameObject();
    {
        auto& trx = weapon4.AddScript<Transform3DScript>();
        trx.SetRotation(Math::FromAngles(vec3(85.f, 10.f, 0.f)));
        trx.SetPosition(vec3(-0.099535f, -0.227145f, -0.239325f));

        auto& modelScript = weapon4.AddScript<ModelScript>();
        Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 0.25f;
        model.shaderHandle = ResourceDatabase::MakeHandle<ShaderResource>("/Shaders/Model.shader");
        model.modelHandle = ResourceDatabase::MakeHandle<ModelResource>("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Knife00_mesh.obj");
        model.albedoTexHandle = ResourceDatabase::MakeHandle<TextureResource>("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Knife00_diff.png");
        modelScript.AddModel("Model", model);
    }

    GameObject weapon5 = gameObjectManager.CreateGameObject();
    {
        auto& trx = weapon5.AddScript<Transform3DScript>();
        trx.SetRotation(Math::FromAngles(vec3(85.f, 5.f, 0.f)));
        trx.SetPosition(vec3(-0.300083f, 0.068188f, -0.087259f));

        auto& modelScript = weapon5.AddScript<ModelScript>();
        Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 0.25f;
        model.shaderHandle = ResourceDatabase::MakeHandle<ShaderResource>("/Shaders/Model.shader");
        model.modelHandle = ResourceDatabase::MakeHandle<ModelResource>("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Mace00_mesh.obj");
        model.albedoTexHandle = ResourceDatabase::MakeHandle<TextureResource>("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Mace00_diff.png");
        modelScript.AddModel("Model", model);
    }

    GameObject weapon6 = gameObjectManager.CreateGameObject();
    {
        auto& trx = weapon6.AddScript<Transform3DScript>();
        trx.SetRotation(Math::FromAngles(vec3(90.f, 10.f, 0.f)));
        trx.SetPosition(vec3(0.022357, -0.001095f, 0.055158f));

        auto& modelScript = weapon6.AddScript<ModelScript>();
        Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 0.25f;
        model.shaderHandle = ResourceDatabase::MakeHandle<ShaderResource>("/Shaders/Model.shader");
        model.modelHandle = ResourceDatabase::MakeHandle<ModelResource>("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Shield00_mesh.obj");
        model.albedoTexHandle = ResourceDatabase::MakeHandle<TextureResource>("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Shield00_diff.png");
        modelScript.AddModel("Model", model);
    }

    GameObject weapon7 = gameObjectManager.CreateGameObject();
    {
        auto& trx = weapon7.AddScript<Transform3DScript>();
        trx.SetRotation(Math::FromAngles(vec3(95.f, 5.f, -5.f)));
        trx.SetPosition(vec3(-0.01324f, 0.232875f, -0.038918f));

        auto& modelScript = weapon7.AddScript<ModelScript>();
        Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 0.25f;
        model.shaderHandle = ResourceDatabase::MakeHandle<ShaderResource>("/Shaders/Model.shader");
        model.modelHandle = ResourceDatabase::MakeHandle<ModelResource>("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Staff00_mesh.obj");
        model.albedoTexHandle = ResourceDatabase::MakeHandle<TextureResource>("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Staff00_diff.png");
        modelScript.AddModel("Model", model);
    }

    GameObject weapon8 = gameObjectManager.CreateGameObject();
    {
        auto& trx = weapon8.AddScript<Transform3DScript>();
        trx.SetRotation(Math::FromAngles(vec3(95.f, -10.f, 5.f)));
        trx.SetPosition(vec3(-0.090118f, -0.084825f, -0.219935f));

        auto& modelScript = weapon8.AddScript<ModelScript>();
        Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 0.25f;
        model.shaderHandle = ResourceDatabase::MakeHandle<ShaderResource>("/Shaders/Model.shader");
        model.modelHandle = ResourceDatabase::MakeHandle<ModelResource>("/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Sword00_mesh.obj");
        model.albedoTexHandle = ResourceDatabase::MakeHandle<TextureResource>("/VertexFrog - Free Stylised Fantasy Weapons/Textures/Sword00_diff.png");
        modelScript.AddModel("Model", model);
    }
}

void LevelMenu::UnLoad()
{
}