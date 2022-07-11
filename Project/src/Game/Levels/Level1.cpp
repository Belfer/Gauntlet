#include "Levels/Level1.hpp"

#include "Framework/GaunApplication.hpp"

#include "Framework/AudioLoader.hpp"
#include "Framework/TextureLoader.hpp"
#include "Framework/ShaderLoader.hpp"
#include "Framework/ModelLoader.hpp"
#include "Framework/Physics3DManager.hpp"

#include "Framework/Scripts/Transform3DScript.hpp"
#include "Framework/Scripts/ModelScript.hpp"
#include "Framework/Scripts/Body3DScript.hpp"

#include "Scripts/HudScript.hpp"
#include "SpawnUtils.hpp"

using namespace Metro;

void Level1::Load(Application& application)
{
    auto& app = reinterpret_cast<GaunApplication&>(application);

    auto& camera = app.GetCamera();
    camera.SetClearColor(vec4(0.1f, 0.05f, 0.05f, 1.f));
    camera.SetForwardVector(vec3(0, 0, 1));
    camera.SetUpVector(vec3(0, 1, 0));

    auto& dirLight = app.GetDirectionalLight();
    dirLight.color = vec3(0.9f, 0.6f, 0.6f);
    dirLight.direction = Math::FromAngles(vec3(-15.f, 0.f, 10.f)) * vec3(0.f, -1.f, 0.f);
    dirLight.intensity = 1.0f;

    std::vector<std::string> resources = SpawnUtils::GetResources();

    auto& resourceManager = app.GetResourceManager();
    resourceManager.LoadResources(resources);

    // Setup scene
    auto& gameObjectManager = app.GetGameObjectManager();

    GameObject hud = gameObjectManager.CreateGameObject();
    {
        auto& hudScript = hud.AddScript<HudScript>();
    }

    static const char map[MAP_SIZE][MAP_SIZE] =
    {
        { 'p', 'f', ' ', 'f', 'f', 'f', 'f', 'f', 'f', 's' },
        { 'f', 'f', ' ', 'e', 'f', 'f', 'f', 'f', 'f', 'f' },
        { 'f', 'f', ' ', 'f', 'f', 'f', 's', 'f', 'f', 'f' },
        { 'f', 'f', ' ', ' ', ' ', ' ', ' ', 'h', 'j', 'h' },
        { 'f', 'f', 's', 'v', 'f', 'f', 'f', 'f', 'f', 'f' },
        { 'f', 'f', 'f', 'v', 'f', 'f', 'f', 'f', 'f', 'f' },
        { 'f', 'f', 'f', 'v', 'f', 'f', 's', 'f', 'f', 's' },
        { 'f', 'f', 'f', 'f', 'f', 'f', 'f', 'f', 'f', 'f' },
        { 'f', 'f', 'f', 'v', 'f', 'h', 'h', 'h', 'f', 'h' },
        { 's', 'f', 's', 'v', 'f', 'f', 'f', 'f', 'f', 'k' },
    };

    GameObject player = SpawnUtils::LoadMap(gameObjectManager, map);
    GameObject cam = SpawnUtils::SpawnCamera(gameObjectManager, player);
}

void Level1::UnLoad()
{
}