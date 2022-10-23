#include "Game/TestLevel.hpp"

#include "Engine/Log.hpp"
#include "Engine/Time.hpp"
#include "Engine/ResourceData.hpp"

#include <imgui.h>
#include <GLFW/glfw3.h>

static glm::mat4 GetMatrix()
{
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, glm::ballRand(5.0f) + glm::vec3(glm::circularRand(10.0f), 0.0f));
    model = glm::rotate(model, glm::linearRand(0.0f, glm::radians(360.0f)), glm::sphericalRand(1.0f));
    model = glm::scale(model, glm::vec3(1.0f));
    return model;
}

static void GenerateGameObjects(i32 drawCount, std::vector<Resource<ModelData>>& models, std::vector<GameObject>& objs, Pipeline& pipeline)
{
    objs.clear();
    objs.resize(drawCount);
    for (auto& obj : objs)
    {
        obj.model = models[glm::linearRand(0, (i32)models.size() - 1)];
        obj.matrix = GetMatrix();
    }
}

void TestLevel::Start()
{
    // Setup render pipeline
    m_pipeline.dirLight.direction = glm::vec3(0.0f, -1.0f, 0.0f);
    m_pipeline.dirLight.color = glm::vec3(0.9f, 0.9f, 0.9f);
    m_pipeline.dirLight.intensity = 2.0f;

    m_pipeline.litShader = Resource<ShaderData>("/Shaders/Model.shader");
    if (m_pipeline.litShader.IsValid())
        m_pipeline.litShader.Load();

    {
#define LOAD_WEAPON_MODELS
        //#define LOAD_LEVEL_MODELS

            //m_pipeline.models.emplace_back(Resource<ModelData>("/Models/Primitives/Sphere.obj"));

#ifdef LOAD_WEAPON_MODELS
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Shield00_mesh.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Sword00_mesh.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Bow00_mesh.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Axe00_mesh.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Mace00_mesh.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Staff00_mesh.obj"));
#endif

#ifdef LOAD_LEVEL_MODELS
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/arrow.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/artifact.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/axe_common.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/axe_rare.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/axe_uncommon.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/axeDouble_common.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/axeDouble_rare.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/axeDouble_uncommon.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/banner.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/barrel.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/barrelDark.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bench.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookA.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookB.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookC.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookcase.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookcase_broken.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookcaseFilled.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookcaseFilled_broken.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookcaseWide.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookcaseWide_broken.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookcaseWideFilled.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookcaseWideFilled_broken.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookD.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookE.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookF.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookOpenA.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bookOpenB.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bricks.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/bucket.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chair.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chest_common.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chest_common_empty.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chest_rare.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chest_rare_mimic.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chest_uncommon.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chest_uncommon_mimic.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chestTop_common.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chestTop_common_empty.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chestTop_rare.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chestTop_rare_mimic.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chestTop_uncommon.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/chestTop_uncommon_mimic.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/coin.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/coinsLarge.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/coinsMedium.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/coinsSmall.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/crate.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/crateDark.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/cratePlatform_large.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/cratePlatform_medium.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/cratePlatform_small.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/crossbow_common.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/crossbow_rare.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/crossbow_uncommon.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/dagger_common.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/dagger_rare.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/dagger_uncommon.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/door.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/door_gate.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/floorDecoration_shatteredBricks.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/floorDecoration_tilesLarge.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/floorDecoration_tilesSmall.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/floorDecoration_wood.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/floorDecoration_woodLeft.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/floorDecoration_woodRight.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/hammer_common.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/hammer_rare.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/hammer_uncommon.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/lootSackA.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/lootSackB.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/mug.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/pillar.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/pillar_broken.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/plate.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/plateFull.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/plateHalf.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potA.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potA_decorated.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potB.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potB_decorated.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potC.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potC_decorated.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potionLarge_blue.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potionLarge_green.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potionLarge_red.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potionMedium_blue.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potionMedium_green.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potionMedium_red.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potionSmall_blue.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potionSmall_green.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/potionSmall_red.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/pots.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/quiver_empty.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/quiver_full.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/quiver_half_full.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_high.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_high_cornerBoth.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_high_cornerLeft.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_high_cornerRight.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_high_railing.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_low.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_low_cornerBoth.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_low_cornerLeft.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_low_cornerRight.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_low_railing.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_medium.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_medium_cornerBoth.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_medium_cornerLeft.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_medium_cornerRight.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_medium_railing.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_high.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_high_cornerLeft.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_high_cornerRight.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_high_long.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_high_railing.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_high_railing_long.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_low.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_low_cornerLeft.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_low_cornerRight.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_low_long.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_low_railing.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_low_railing_long.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_medium.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_medium_cornerLeft.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_medium_cornerRight.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_medium_long.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_medium_railing.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_small_medium_railing_long.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/scaffold_stairs.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/shield_common.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/shield_rare.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/shield_uncommon.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/spellBook.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/staff_common.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/staff_rare.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/staff_uncommon.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/stairs.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/stairs_wide.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/stool.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/sword_common.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/sword_rare.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/sword_uncommon.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tableLarge.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tableMedium.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tableSmall.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileBrickA_large.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileBrickA_medium.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileBrickA_small.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileBrickB_large.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileBrickB_largeCrackedA.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileBrickB_largeCrackedB.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileBrickB_medium.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileBrickB_small.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileSpikes.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileSpikes_large.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/tileSpikes_shallow.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/torch.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/torchWall.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/trapdoor.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wall.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wall_broken.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wall_door.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wall_end.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wall_end_broken.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wall_gate.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wall_gateCorner.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wall_gateDoor.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wall_window.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wall_windowGate.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallCorner.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallDecorationA.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallDecorationB.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallIntersection.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallSingle.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallSingle_broken.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallSingle_corner.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallSingle_decorationA.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallSingle_decorationB.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallSingle_door.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallSingle_split.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallSingle_window.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallSingle_windowGate.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/wallSplit.obj"));
        m_pipeline.models.emplace_back(Resource<ModelData>("/Models/KayKit Dungeon Pack 1.0/Models/obj/weaponRack.obj"));
#endif
    }
}

void TestLevel::Clean()
{
    Graphics::UnloadPipeline(m_pipeline);
}

void TestLevel::Update(f32 dt)
{
    if (m_loading)
    {
        const auto& io = ImGui::GetIO();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("Loading", 0, ImGuiWindowFlags_NoDecoration);
        ImGui::ProgressBar((f32)m_meshIdx / (f32)m_pipeline.models.size());
        ImGui::End();

        const auto& meshRes = m_pipeline.models[m_meshIdx++];
        if (meshRes.IsValid() && meshRes.Load())
        {
            const auto& meshData = meshRes.GetData();
            for (const auto& material : meshData.materials)
            {
                if (material.diffuseMap.IsValid())
                    material.diffuseMap.Load();

                if (material.normalMap.IsValid())
                    material.normalMap.Load();

                if (material.emmisionMap.IsValid())
                    material.emmisionMap.Load();

                if (material.metallicMap.IsValid())
                    material.metallicMap.Load();

                if (material.roughnessMap.IsValid())
                    material.roughnessMap.Load();

                if (material.aoMap.IsValid())
                    material.aoMap.Load();
            }
        }

        if (m_meshIdx == m_pipeline.models.size())
        {
            // Initialize pipeline
            Pipeline::Settings settings;
            settings.textureSize = 128;
            Graphics::LoadPipeline(m_pipeline, settings);

            GenerateGameObjects(m_drawCount, m_pipeline.models, m_gameObjects, m_pipeline);

            m_loading = false;
        }

        return;
    }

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
        GenerateGameObjects(m_drawCount, m_pipeline.models, m_gameObjects, m_pipeline);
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
    if (io.KeysDown[GLFW_KEY_E])
        move.y += 1;
    if (io.KeysDown[GLFW_KEY_Q])
        move.y -= 1;
    if (io.KeysDown[GLFW_KEY_A])
        move.x += 1;
    if (io.KeysDown[GLFW_KEY_D])
        move.x -= 1;
    camera.position += rot * move * dt;

    camera.view = glm::lookAt(camera.position, camera.position + rot * glm::vec3(0, 0, 1), glm::vec3(0, 1, 0));
    f32 aspect = io.DisplaySize.y != 0 ? io.DisplaySize.x / io.DisplaySize.y : 1.0f;
    camera.projection = glm::perspective(70.0f, aspect, 0.1f, 1000.0f);
}

void TestLevel::Render()
{
    for (const auto& obj : m_gameObjects)
        Graphics::DrawStatic(m_pipeline, obj.model, obj.matrix);
    Graphics::GenerateDrawCommands(m_pipeline);
    Graphics::DrawCommands(m_pipeline);
    Graphics::ClearDrawCommands(m_pipeline);
}