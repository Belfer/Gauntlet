#include "Game/Levels/LevelTest.hpp"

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
#include "Game/SpawnUtils.hpp"

using namespace Metro;

void LevelTest::Load(Application& app)
{
    auto& camera = app.GetCamera();
    camera.SetClearColor(vec4(0.3f, 0.35f, 0.4f, 1.f));
    camera.SetForwardVector(vec3(0, 0, 1));
    camera.SetUpVector(vec3(0, 1, 0));

    auto& dirLight = app.GetDirectionalLight();
    dirLight.direction = Math::FromAngles(vec3(15.f, 0.f, 10.f)) * vec3(0.f, -1.f, 0.f);
    dirLight.intensity = 2.5f;

#define LOAD_MODELS

    std::vector<std::string> resources;
    {
        resources.emplace_back("/Shaders/Model.shader");

#ifdef LOAD_MODELS
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/arrow.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/artifact.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/axeDouble_common.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/axeDouble_rare.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/axeDouble_uncommon.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/axe_common.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/axe_rare.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/axe_uncommon.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/banner.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/barrel.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/barrelDark.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bench.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookC.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookD.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookE.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookF.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookOpenA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookOpenB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookcase.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookcaseFilled.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookcaseFilled_broken.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookcaseWide.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookcaseWideFilled.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookcaseWideFilled_broken.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookcaseWide_broken.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bookcase_broken.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bricks.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/bucket.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chair.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chestTop_common.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chestTop_common_empty.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chestTop_rare.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chestTop_rare_mimic.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chestTop_uncommon.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chestTop_uncommon_mimic.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chest_common.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chest_common_empty.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chest_rare.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chest_rare_mimic.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chest_uncommon.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chest_uncommon_mimic.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/coin.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/coinsLarge.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/coinsMedium.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/coinsSmall.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/crate.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/crateDark.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/cratePlatform_large.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/cratePlatform_medium.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/cratePlatform_small.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/crossbow_common.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/crossbow_rare.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/crossbow_uncommon.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/dagger_common.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/dagger_rare.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/dagger_uncommon.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/door.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/door_gate.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/floorDecoration_shatteredBricks.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/floorDecoration_tilesLarge.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/floorDecoration_tilesSmall.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/floorDecoration_wood.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/floorDecoration_woodLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/floorDecoration_woodRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/hammer_common.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/hammer_rare.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/hammer_uncommon.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/lootSackA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/lootSackB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/mug.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/pillar.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/pillar_broken.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/plate.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/plateFull.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/plateHalf.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potA_decorated.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potB_decorated.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potC.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potC_decorated.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potionLarge_blue.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potionLarge_green.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potionLarge_red.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potionMedium_blue.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potionMedium_green.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potionMedium_red.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potionSmall_blue.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potionSmall_green.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potionSmall_red.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/pots.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/quiver_empty.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/quiver_full.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/quiver_half_full.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_high.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_high_cornerBoth.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_high_cornerLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_high_cornerRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_high_railing.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_low.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_low_cornerBoth.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_low_cornerLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_low_cornerRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_low_railing.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_medium.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_medium_cornerBoth.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_medium_cornerLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_medium_cornerRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_medium_railing.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_high.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_high_cornerLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_high_cornerRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_high_long.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_high_railing.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_high_railing_long.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_low.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_low_cornerLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_low_cornerRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_low_long.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_low_railing.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_low_railing_long.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_medium.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_medium_cornerLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_medium_cornerRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_medium_long.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_medium_railing.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_small_medium_railing_long.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/scaffold_stairs.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/shield_common.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/shield_rare.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/shield_uncommon.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/spellBook.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/staff_common.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/staff_rare.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/staff_uncommon.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/stairs.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/stairs_wide.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/stool.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/sword_common.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/sword_rare.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/sword_uncommon.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tableLarge.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tableMedium.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tableSmall.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickA_large.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickA_medium.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickA_small.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickB_large.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickB_largeCrackedA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickB_largeCrackedB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickB_medium.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickB_small.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileSpikes.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileSpikes_large.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileSpikes_shallow.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/torch.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/torchWall.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/trapdoor.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallCorner.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallDecorationA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallDecorationB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallIntersection.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSingle.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSingle_broken.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSingle_corner.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSingle_decorationA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSingle_decorationB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSingle_door.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSingle_split.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSingle_window.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSingle_windowGate.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSplit.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_broken.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_door.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_end.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_end_broken.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_gate.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_gateCorner.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_gateDoor.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_window.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_windowGate.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/weaponRack.obj");

        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianArmLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianArmRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianBody.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianHat.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianHead.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightArmLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightArmRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightBody.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightHead.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightHelmet.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightHelmetVisor.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageArmRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageArnLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageBody.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageHair.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageHat.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageHead.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_rogueArmLeft.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_rogueArmRight.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_rogueBody.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_rogueHair.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_rogueHead.obj");

        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/barbarianHeadA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/barbarianHeadB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/barbarianHeadC.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/knightHeadA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/knightHeadB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/knightHeadC.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/mageHairA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/mageHairB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/mageHairC.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/mageHeadA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/mageHeadB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/mageHeadC.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/rogueHairA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/rogueHairB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/rogueHairC.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/rogueHeadA.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/rogueHeadB.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/rogueHeadC.obj");
        resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/extra heads/skull.obj");
#endif
    }

    auto& resourceManager = app.GetResourceManager();
    resourceManager.LoadResources(resources);

    // Setup scene
    auto& gameObjectManager = app.GetGameObjectManager();

    GameObject hud = gameObjectManager.CreateGameObject();
    {
        auto& hudScript = hud.AddScript<HudScript>();
    }

    GameObject cam = gameObjectManager.CreateGameObject();
    {
        cam.AddScript<Transform3DScript>();
        auto& freeLook = cam.AddScript<FreeLookScript>();
    }

    i32 grid = (i32)Math::Floor(Math::Sqrt(resources.size()));
    f32 space = 10.0f;

    Model modelTemplate;
    modelTemplate.pipeline.face_winding = FaceWinding::CW;
    modelTemplate.shaderHandle = ResourceDatabase::MakeHandle<ShaderResource>("/Shaders/Model.shader");

    for (i32 i = 1; i < resources.size(); i++)
    {
        GameObject test = gameObjectManager.CreateGameObject();
        {
            auto& trx = test.AddScript<Transform3DScript>();
            f32 x = (i - 1) % grid;
            f32 z = (i - 1) / grid;
            trx.SetPosition(vec3(x * space, 0.f, z * space));
            //trx.SetRotation(Math::FromAngles(vec3(0.f, 90.f, 0.f)));

            auto& model = test.AddScript<ModelScript>();
            modelTemplate.modelHandle = ResourceDatabase::MakeHandle<ModelResource>(resources[i]);
            model.AddModel(resources[i], modelTemplate);
        }
    }
}

void LevelTest::UnLoad()
{
}