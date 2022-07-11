#include "Core/Log.hpp"

#include "Framework/GaunApplication.hpp"

#include "Framework/AudioLoader.hpp"
#include "Framework/TextureLoader.hpp"
#include "Framework/ShaderLoader.hpp"
#include "Framework/ModelLoader.hpp"

#include "Levels/LevelMenu.hpp"

#include "PlayerSetup.hpp"

#include <imgui.h>

using namespace Metro;

class GauntletApp final : public GaunApplication
{
public:
    GauntletApp(const WindowConfig& config)
        : GaunApplication(config)
    {}

    void Initialize() override;
    void Update(f32 dt) override;
    void Render() override;
    void Shutdown() override;

private:
    f32 m_timer = 0.f;
    i32 m_frames = 0;
};

static void SetupPlayerDefaults();
static void SetupRangeDefaults();
static void SetupMeleeDefaults();

void GauntletApp::Initialize()
{
    // Setup loaders
    auto& resourceManager = GetResourceManager();
    resourceManager.AddLoader(new TextureLoader(GetRenderer()));
    resourceManager.AddLoader(new ModelLoader(GetRenderer()));
    resourceManager.AddLoader(new ShaderLoader(GetRenderer()));
    resourceManager.AddLoader(new AudioLoader(GetAudioManager()));

    std::vector<std::string> resources;
    resources.emplace_back("Audio/GameSong.wav");
    resourceManager.LoadResources(resources);

    GetAudioManager().Play(GetResourceManager().GetResourceDatabase(), ResourceDatabase::MakeHandle<AudioResource>("Audio/GameSong.wav"), 100.f, true);

    // Setup input bindings
    auto& inputSystem = GetInputSystem();

    inputSystem.AddActionBool("CameraActive", ActionBind::Create(MouseButton::RIGHT));
    inputSystem.AddActionBool("CameraX+", ActionBind::Create(KeyCode::A));
    inputSystem.AddActionBool("CameraX-", ActionBind::Create(KeyCode::D));
    inputSystem.AddActionBool("CameraY+", ActionBind::Create(KeyCode::E));
    inputSystem.AddActionBool("CameraY-", ActionBind::Create(KeyCode::Q));
    inputSystem.AddActionBool("CameraZ+", ActionBind::Create(KeyCode::W));
    inputSystem.AddActionBool("CameraZ-", ActionBind::Create(KeyCode::S));
    inputSystem.AddActionVec2("CameraLook", ActionBind::Create(MouseButton::POSITION));

    inputSystem.AddActionBool("MovementX+", ActionBind::Create(KeyCode::D));
    inputSystem.AddActionBool("MovementX-", ActionBind::Create(KeyCode::A));
    inputSystem.AddActionBool("MovementZ+", ActionBind::Create(KeyCode::W));
    inputSystem.AddActionBool("MovementZ-", ActionBind::Create(KeyCode::S));
    inputSystem.AddActionVec2("MousePos", ActionBind::Create(MouseButton::POSITION));

    //inputSystem.AddActionBool("MovementX+", ActionBind::Create(KeyCode::RIGHT));
    //inputSystem.AddActionBool("MovementX-", ActionBind::Create(KeyCode::LEFT));
    //inputSystem.AddActionBool("MovementZ+", ActionBind::Create(KeyCode::UP));
    //inputSystem.AddActionBool("MovementZ-", ActionBind::Create(KeyCode::DOWN));

    inputSystem.AddActionBool("MeleeAttack", ActionBind::Create(MouseButton::LEFT));
    inputSystem.AddActionBool("RangeAttack", ActionBind::Create(MouseButton::RIGHT));

    SetupPlayerDefaults();
    SetupRangeDefaults();
    SetupMeleeDefaults();

    // Set initial level
    SetLevel(new LevelMenu());
}

void GauntletApp::Update(f32 dt)
{
    GaunApplication::Update(dt);

    m_frames++;
    m_timer += dt;
    if (m_timer >= 1.f)
    {
        f32 fps = m_frames;
        f32 frametime = (m_timer / m_frames) * 1000;
        Log::Info("Frametime: {} - FPS: {}", frametime, fps);

        m_timer -= 1.f;
        m_frames = 0;
    }

#ifdef _ARM
    //auto& io = ImGui::GetIO();
    //ImGui::SetNextWindowPos(io.MousePos);
    //Log::Info("Mouse pos: [{}, {}]", io.MousePos.x, io.MousePos.y);
    //ImGui::Begin("MouseTest");
    //ImGui::End();
#endif
}

void GauntletApp::Render()
{
}

void GauntletApp::Shutdown()
{
}

static void SetupPlayerDefaults()
{
    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 1.0f;
        model.roughness = 0.25f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_knightArmLeft.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        playerLeftArm = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 1.0f;
        model.roughness = 0.25f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_knightArmRight.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        playerRightArm = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 1.0f;
        model.roughness = 0.25f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_knightBody.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        playerBody = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_knightHead.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        playerHead = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_knightHelmet.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        playerHat = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/axe_common.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Weapon.shader");
        characterMelee = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/crossbow_common.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Weapon.shader");
        characterRange = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/arrow.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Weapon.shader");
        characterProjectile = model;
    }
}

static void SetupRangeDefaults()
{
    vec3 tint = vec3(0.5f, 1.f, 0.5f);

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.albedo = tint;
        model.metallic = 1.0f;
        model.roughness = 0.25f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_rogueArmLeft.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        rangeLeftArm = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.albedo = tint;
        model.metallic = 1.0f;
        model.roughness = 0.25f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_rogueArmRight.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        rangeRightArm = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.albedo = tint;
        model.metallic = 1.0f;
        model.roughness = 0.25f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_rogueBody.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        rangeBody = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.albedo = tint;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_skullHead.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        rangeHead = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.albedo = tint;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianHat.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        rangeHat = model;
    }
}

static void SetupMeleeDefaults()
{
    vec3 tint = vec3(1.f, 0.5f, 0.5f);

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.albedo = tint;
        model.metallic = 1.0f;
        model.roughness = 0.25f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianArmLeft.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        meleeLeftArm = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.albedo = tint;
        model.metallic = 1.0f;
        model.roughness = 0.25f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianArmRight.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        meleeRightArm = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.albedo = tint;
        model.metallic = 1.0f;
        model.roughness = 0.25f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianBody.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        meleeBody = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.albedo = tint;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_skullHead.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        meleeHead = model;
    }

    {
        Metro::Model model;
        model.pipeline.face_winding = FaceWinding::CW;
        model.albedo = tint;
        model.metallic = 0.1f;
        model.roughness = 0.75f;
        model.ao = 1.f;
        model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianHat.obj");
        model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("Shaders/Model.shader");
        meleeHat = model;
    }
}

int AppMain(int argc, char** args, WindowConfig& config)
{
    // Initialize
    config.title = "Gauntlet";
    
    auto app = new GauntletApp(config);

#ifdef _ASSETSPATH
    app->GetResourceManager().SetRootDir(_ASSETSPATH);
#else
    if (argc > 1)
        app->GetResourceManager().SetRootDir(args[1]);
    else
        app->GetResourceManager().SetRootDir("../Assets/");
#endif

    //app->GetResourceManager().SetRootDir("./Assets/");

    return app->Run();
}

#if defined _WIN32
int main(int argc, char** args)
{
    WindowConfig config;
    config.fullscreen = true;
    config.msaaSamples = 4;

    return AppMain(argc, args, config);
}

#elif defined _ARM
int main(int argc, char** args)
{
    WindowConfig config;
    config.fullscreen = true;
    config.msaaSamples = 0;

    return AppMain(argc, args, config);
}

#elif defined _NX
extern "C" int nnMain(int argc, char** args)
{
    WindowConfig config;
    config.fullscreen = true;
    config.msaaSamples = 4;

    return AppMain(argc, args, config);
}
#endif