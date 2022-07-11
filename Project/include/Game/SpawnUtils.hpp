#pragma once

#include <Core/Math.hpp>
#include <Framework/GameObjectManager.hpp>
#include <Framework/Physics3DManager.hpp>
#include <Framework/AudioLoader.hpp>
#include <Framework/TextureLoader.hpp>
#include <Framework/ShaderLoader.hpp>
#include <Framework/ModelLoader.hpp>
#include <Framework/Scripts/Transform3DScript.hpp>
#include <Framework/Scripts/ModelScript.hpp>
#include <Framework/Scripts/Body3DScript.hpp>

#include "Game/Scripts/HudScript.hpp"
#include "Game/Scripts/CameraControllerScript.hpp"
#include "Game/Scripts/CharacterControllerScript.hpp"
#include "Game/Scripts/PlayerControllerScript.hpp"
#include "Game/Scripts/EnemyControllerScript.hpp"
#include "Game/Scripts/EnemySpawnerScript.hpp"
#include "Game/Scripts/HealthScript.hpp"
#include "Game/Scripts/KeyScript.hpp"
#include "Game/Scripts/TreasureScript.hpp"
#include "Game/Scripts/PotionScript.hpp"
#include "Game/Scripts/DoorScript.hpp"
#include "Game/Scripts/CollisionFlags.hpp"
#include "Game/Scripts/FreeLookScript.hpp"
#include "Game/PlayerSetup.hpp"

namespace SpawnUtils
{
    static std::vector<std::string> GetResources()
    {
        std::vector<std::string> resources;
        {            
            resources.emplace_back("/Audio/GameSong.wav");

            resources.emplace_back("/Shaders/Model.shader");
            resources.emplace_back("/Shaders/Weapon.shader");

            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickA_large.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickB_large.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickB_largeCrackedA.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/tileBrickB_largeCrackedB.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wallSingle_windowGate.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_windowGate.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/wall_window.obj");

            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/artifact.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/potionLarge_red.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/chest_rare.obj");

            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/axe_common.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/crossbow_common.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/arrow.obj");
            
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianArmLeft.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianArmRight.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianBody.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianHead.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_barbarianHat.obj");

            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightArmLeft.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightArmRight.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightBody.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightHead.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightHelmet.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_knightHelmetVisor.obj");

            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageArnLeft.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageArmRight.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageBody.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageHead.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageHair.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_mageHat.obj");

            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_rogueArmLeft.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_rogueArmRight.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_rogueBody.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_rogueHead.obj");
            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_rogueHair.obj");

            resources.emplace_back("/KayKit Dungeon Pack 1.0/Models/Characters/character_skullHead.obj");
        }

        return resources;
    }

    static Metro::GameObject SpawnFloor(Metro::GameObjectManager& gameObjectManager, const Metro::vec3& pos, const Metro::vec3& size)
    {
        Metro::GameObject floor = gameObjectManager.CreateGameObject();
        {
            auto& trx = floor.AddScript<Metro::Transform3DScript>();
            trx.SetPosition(pos);

            auto& modelScript = floor.AddScript<Metro::ModelScript>();
            Metro::Model model;
            model.pipeline.face_winding = Metro::FaceWinding::CW;
            model.metallic = 0.f;
            model.roughness = 0.f;
            model.ao = 0.f;
            model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("/Shaders/Model.shader");
            model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("/KayKit Dungeon Pack 1.0/Models/tileBrickA_large.obj");
            modelScript.AddModel("Floor", model);

            auto& body = floor.AddScript<Metro::Body3DScript>();
            body.SetType(Metro::Body3DType::STATIC);
            body.SetSize(size);
            body.SetCollisionFlags(DEFAULT_COLLISION_FLAGS, DEFAULT_COLLIDER_FLAGS);
        }

        return floor;
    }

    static Metro::GameObject SpawnWall(Metro::GameObjectManager& gameObjectManager, const Metro::vec3& pos, const Metro::vec3& rot, const Metro::vec3& size)
    {
        Metro::GameObject wall = gameObjectManager.CreateGameObject();
        {
            auto& trx = wall.AddScript<Metro::Transform3DScript>();
            trx.SetPosition(pos);
            trx.SetRotation(Metro::Math::FromAngles(rot));

            auto& modelScript = wall.AddScript<Metro::ModelScript>();
            Metro::Model model;
            model.pipeline.face_winding = Metro::FaceWinding::CW;
            model.metallic = 0.f;
            model.roughness = 0.f;
            model.ao = 0.f;
            model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("/Shaders/Model.shader");
            model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("/KayKit Dungeon Pack 1.0/Models/wallSingle_windowGate.obj");
            modelScript.AddModel("Wall", model);

            auto& body = wall.AddScript<Metro::Body3DScript>();
            body.SetType(Metro::Body3DType::STATIC);
            body.SetSize(size);
            body.SetCollisionFlags(DEFAULT_COLLISION_FLAGS, DEFAULT_COLLIDER_FLAGS);
        }

        return wall;
    }

    static Metro::GameObject SpawnWallGate(Metro::GameObjectManager& gameObjectManager, const Metro::vec3& pos, const Metro::vec3& rot, const Metro::vec3& size)
    {
        Metro::GameObject wall = gameObjectManager.CreateGameObject();
        {
            auto& trx = wall.AddScript<Metro::Transform3DScript>();
            trx.SetPosition(pos);
            trx.SetRotation(Metro::Math::FromAngles(rot));

            auto& modelScript = wall.AddScript<Metro::ModelScript>();
            Metro::Model model;
            model.pipeline.face_winding = Metro::FaceWinding::CW;
            model.metallic = 0.f;
            model.roughness = 0.f;
            model.ao = 0.f;
            model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("/Shaders/Model.shader");
            model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("/KayKit Dungeon Pack 1.0/Models/wall_windowGate.obj");
            modelScript.AddModel("WallGate", model);

            auto& body = wall.AddScript<Metro::Body3DScript>();
            body.SetType(Metro::Body3DType::STATIC);
            body.SetSize(size);
            body.SetCollisionFlags(DEFAULT_COLLISION_FLAGS, DEFAULT_COLLIDER_FLAGS);
        }

        return wall;
    }

    static Metro::GameObject SpawnWallDoor(Metro::GameObjectManager& gameObjectManager, Metro::GameObject player, const Metro::vec3& pos, const Metro::vec3& rot, const Metro::vec3& size)
    {
        Metro::GameObject door = gameObjectManager.CreateGameObject();
        {
            auto& trx = door.AddScript<Metro::Transform3DScript>();
            trx.SetPosition(pos);
            trx.SetRotation(Metro::Math::FromAngles(rot));

            auto& modelScript = door.AddScript<Metro::ModelScript>();
            Metro::Model model;
            model.pipeline.face_winding = Metro::FaceWinding::CW;
            model.albedo = Metro::vec3(0.f, 0.f, 1.f);
            model.metallic = 0.f;
            model.roughness = 0.f;
            model.ao = 0.f;
            model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("/Shaders/Model.shader");
            model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("/KayKit Dungeon Pack 1.0/Models/wall_window.obj");
            modelScript.AddModel("WallDoor", model);

            auto& body = door.AddScript<Metro::Body3DScript>();
            body.SetType(Metro::Body3DType::STATIC);
            body.SetSize(size);
            body.SetCollisionFlags(DEFAULT_COLLISION_FLAGS, DEFAULT_COLLIDER_FLAGS);

            auto& d = door.AddScript<DoorScript>();
            d.SetTarget(player);
        }

        return door;
    }

    static Metro::GameObject SpawnPlayer(Metro::GameObjectManager& gameObjectManager, const Metro::vec3& pos)
    {
        Metro::GameObject player = gameObjectManager.CreateGameObject();
        {
            auto& trxScript = player.AddScript<Metro::Transform3DScript>();
            trxScript.SetPosition(pos);

            auto& body = player.AddScript<Metro::Body3DScript>();
            body.SetType(Metro::Body3DType::DYNAMIC);
            body.SetSize(Metro::vec3(0.5f, 1.0f, 0.5f));
            body.SetCollisionFlags(PLAYER_COLLISION_FLAGS, PLAYER_COLLIDER_FLAGS);
            
            auto& health = player.AddScript<HealthScript>();

            auto& modelScript = player.AddScript<Metro::ModelScript>();

            modelScript.AddModel("RightArm", playerRightArm);
            modelScript.AddModel("LeftArm", playerLeftArm);
            modelScript.AddModel("Body", playerBody);
            modelScript.AddModel("Head", playerHead);
            modelScript.AddModel("Hat", playerHat);
            modelScript.AddModel("Melee", characterMelee);
            modelScript.AddModel("Range", characterRange);
            modelScript.AddModel("Projectile", characterProjectile);

            auto& charControllerScript = player.AddScript<CharacterControllerScript>();
            charControllerScript.BindModel(CharacterPart::LEFT_ARM, "RightArm");
            charControllerScript.BindModel(CharacterPart::RIGHT_ARM, "LeftArm");
            charControllerScript.BindModel(CharacterPart::BODY, "Body");
            charControllerScript.BindModel(CharacterPart::HEAD, "Head");
            charControllerScript.BindModel(CharacterPart::HAT, "Hat");
            charControllerScript.BindModel(CharacterPart::MELEE, "Melee");
            charControllerScript.BindModel(CharacterPart::RANGE, "Range");
            charControllerScript.BindModel(CharacterPart::PROJECTILE, "Projectile");

            auto& playerControllerScript = player.AddScript<PlayerControllerScript>();
        }

        return player;
    }

    static Metro::GameObject SpawnEnemy(Metro::GameObjectManager& gameObjectManager, Metro::GameObject player, const Metro::vec3& pos)
    {
        EnemyType type = glm::linearRand(0.f, 1.f) < 0.5f ? EnemyType::RANGE : EnemyType::MELEE;

        Metro::GameObject enemy = gameObjectManager.CreateGameObject();
        {
            auto& trxScript = enemy.AddScript<Metro::Transform3DScript>();
            trxScript.SetPosition(pos);
            trxScript.SetRotation(Metro::Math::FromAngles(Metro::vec3(0.f, glm::linearRand(-180.f, 180.f), 0.f)));

            auto& body = enemy.AddScript<Metro::Body3DScript>();
            body.SetType(Metro::Body3DType::DYNAMIC);
            body.SetSize(Metro::vec3(0.5f, 1.0f, 0.5f));
            body.SetCollisionFlags(ENEMY_COLLISION_FLAGS, ENEMY_COLLIDER_FLAGS);

            auto& health = enemy.AddScript<HealthScript>();

            auto& modelScript = enemy.AddScript<Metro::ModelScript>();

            switch (type)
            {
            case EnemyType::RANGE:
                modelScript.AddModel("RightArm", rangeRightArm);
                modelScript.AddModel("LeftArm", rangeLeftArm);
                modelScript.AddModel("Body", rangeBody);
                modelScript.AddModel("Head", rangeHead);
                modelScript.AddModel("Hat", rangeHat);
                modelScript.AddModel("Melee", characterMelee);
                modelScript.AddModel("Range", characterRange);
                modelScript.AddModel("Projectile", characterProjectile);
                break;

            case EnemyType::MELEE:
                modelScript.AddModel("RightArm", meleeRightArm);
                modelScript.AddModel("LeftArm", meleeLeftArm);
                modelScript.AddModel("Body", meleeBody);
                modelScript.AddModel("Head", meleeHead);
                modelScript.AddModel("Hat", meleeHat);
                modelScript.AddModel("Melee", characterMelee);
                modelScript.AddModel("Range", characterRange);
                modelScript.AddModel("Projectile", characterProjectile);
                break;
            }
            
            auto& charControllerScript = enemy.AddScript<CharacterControllerScript>();
            charControllerScript.BindModel(CharacterPart::LEFT_ARM, "RightArm");
            charControllerScript.BindModel(CharacterPart::RIGHT_ARM, "LeftArm");
            charControllerScript.BindModel(CharacterPart::BODY, "Body");
            charControllerScript.BindModel(CharacterPart::HEAD, "Head");
            charControllerScript.BindModel(CharacterPart::HAT, "Hat");
            charControllerScript.BindModel(CharacterPart::MELEE, "Melee");
            charControllerScript.BindModel(CharacterPart::RANGE, "Range");
            charControllerScript.BindModel(CharacterPart::PROJECTILE, "Projectile");

            auto& enemyControllerScript = enemy.AddScript<EnemyControllerScript>();
            enemyControllerScript.SetTarget(player);
            enemyControllerScript.SetType(type);

            switch (type)
            {
            case EnemyType::RANGE:
                enemyControllerScript.SetMoveSpeed(6.5f);
                enemyControllerScript.SetAttackDistance(10.5f);
                enemyControllerScript.SetSeekDistance(40.f);
                enemyControllerScript.SetFleeDistance(10.f);
                enemyControllerScript.SetAttackDelay(2.0f);
                break;

            case EnemyType::MELEE:
                enemyControllerScript.SetMoveSpeed(7.5f);
                enemyControllerScript.SetAttackDistance(2.5f);
                enemyControllerScript.SetSeekDistance(20.f);
                enemyControllerScript.SetFleeDistance(2.f);
                enemyControllerScript.SetAttackDelay(1.0f);
                break;
            }
        }

        return enemy;
    }

    static Metro::GameObject SpawnSpawner(Metro::GameObjectManager& gameObjectManager, const Metro::vec3& pos, Metro::GameObject target)
    {
        Metro::GameObject spawner = gameObjectManager.CreateGameObject();
        {
            auto& trx = spawner.AddScript<Metro::Transform3DScript>();
            trx.SetPosition(pos);

            auto& spawn = spawner.AddScript<EnemySpawnerScript>();
            spawn.SetTarget(target);
        }

        return spawner;
    }

    static Metro::GameObject SpawnCamera(Metro::GameObjectManager& gameObjectManager, Metro::GameObject player)
    {
        Metro::GameObject camera = gameObjectManager.CreateGameObject();
        {
            camera.AddScript<Metro::Transform3DScript>();

            //auto& controller = camera.AddScript<FreeLookScript>();

            auto& controller = camera.AddScript<CameraControllerScript>();
            controller.SetTarget(player);
        }

        return camera;
    }

    static Metro::GameObject SpawnKey(Metro::GameObjectManager& gameObjectManager, const Metro::vec3& pos, const Metro::vec3& size)
    {
        Metro::GameObject key = gameObjectManager.CreateGameObject();
        {
            auto& trx = key.AddScript<Metro::Transform3DScript>();
            trx.SetPosition(pos);

            auto& modelScript = key.AddScript<Metro::ModelScript>();
            Metro::Model model;
            model.pipeline.face_winding = Metro::FaceWinding::CW;
            model.metallic = 0.5f;
            model.roughness = 0.5f;
            model.ao = 0.25f;
            model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("/Shaders/Model.shader");
            model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("/KayKit Dungeon Pack 1.0/Models/artifact.obj");
            modelScript.AddModel("Key", model);

            auto& body = key.AddScript<Metro::Body3DScript>();
            body.SetType(Metro::Body3DType::KINEMATIC);
            body.SetSize(size);
            body.SetCollisionFlags(KEY_COLLISION_FLAGS, KEY_COLLIDER_FLAGS);

            key.AddScript<KeyScript>();
        }

        return key;
    }

    static Metro::GameObject SpawnTreasure(Metro::GameObjectManager& gameObjectManager, const Metro::vec3& pos, const Metro::vec3& size)
    {
        Metro::GameObject treasure = gameObjectManager.CreateGameObject();
        {
            auto& trx = treasure.AddScript<Metro::Transform3DScript>();
            trx.SetPosition(pos);

            auto& modelScript = treasure.AddScript<Metro::ModelScript>();
            Metro::Model model;
            model.pipeline.face_winding = Metro::FaceWinding::CW;
            model.metallic = 0.5f;
            model.roughness = 0.5f;
            model.ao = 0.25f;
            model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("/Shaders/Model.shader");
            model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("/KayKit Dungeon Pack 1.0/Models/chest_rare.obj");
            modelScript.AddModel("Key", model);

            auto& body = treasure.AddScript<Metro::Body3DScript>();
            body.SetType(Metro::Body3DType::KINEMATIC);
            body.SetSize(size);
            body.SetCollisionFlags(KEY_COLLISION_FLAGS, KEY_COLLIDER_FLAGS);

            treasure.AddScript<TreasureScript>();
        }

        return treasure;
    }

    static Metro::GameObject SpawnPotion(Metro::GameObjectManager& gameObjectManager, const Metro::vec3& pos, const Metro::vec3& size)
    {
        Metro::GameObject potion = gameObjectManager.CreateGameObject();
        {
            auto& trx = potion.AddScript<Metro::Transform3DScript>();
            trx.SetPosition(pos);

            auto& modelScript = potion.AddScript<Metro::ModelScript>();
            Metro::Model model;
            model.pipeline.face_winding = Metro::FaceWinding::CW;
            model.albedo = Metro::vec3(1.f, 0.7f, 0.7f);
            model.metallic = 0.f;
            model.roughness = 0.f;
            model.ao = 1.f;
            model.shaderHandle = Metro::ResourceDatabase::MakeHandle<Metro::ShaderResource>("/Shaders/Model.shader");
            model.modelHandle = Metro::ResourceDatabase::MakeHandle<Metro::ModelResource>("/KayKit Dungeon Pack 1.0/Models/potionLarge_red.obj");
            modelScript.AddModel("Key", model);

            auto& body = potion.AddScript<Metro::Body3DScript>();
            body.SetType(Metro::Body3DType::KINEMATIC);
            body.SetSize(size);
            body.SetCollisionFlags(KEY_COLLISION_FLAGS, KEY_COLLIDER_FLAGS);

            auto& p = potion.AddScript<PotionScript>();
        }

        return potion;
    }

#define MAP_SIZE 10

    static char GetMapData(Metro::i32 x, Metro::i32 z, const char map[][MAP_SIZE])
    {
        if (x <= -1) return ' ';
        if (x >= MAP_SIZE) return ' ';
        if (z <= -1) return ' ';
        if (z >= MAP_SIZE) return ' ';
        return map[z][x];
    }

    static Metro::GameObject LoadMap(Metro::GameObjectManager& gameObjectManager, const char map[][MAP_SIZE])
    {
        Metro::GameObject player;

        const static Metro::f32 s = 6.f;

        for (Metro::i32 x = 0; x < MAP_SIZE; x++)
        {
            for (Metro::i32 z = 0; z < MAP_SIZE; z++)
            {
                if (GetMapData(x, z, map) == 'p')
                {
                    ASSERT(!player.IsValid(), "Already added a player!");
                    player = SpawnUtils::SpawnPlayer(gameObjectManager, Metro::vec3(x * s, 0.f, z * s));
                }
            }
        }

        for (Metro::i32 x = 0; x < MAP_SIZE; x++)
        {
            for (Metro::i32 z = 0; z < MAP_SIZE; z++)
            {
                char curr = GetMapData(x, z, map);
                if (curr == ' ')
                    continue;

                if (curr == 's')
                    SpawnUtils::SpawnSpawner(gameObjectManager, Metro::vec3(x * s, 0.f, z * s), player);

                if (curr == 'k')
                    SpawnUtils::SpawnKey(gameObjectManager, Metro::vec3(x * s, 0.25f, z * s), Metro::vec3(0.25f, 0.25f, 0.25f));

                if (curr == 'e')
                    SpawnUtils::SpawnTreasure(gameObjectManager, Metro::vec3(x * s, 0.f, z * s), Metro::vec3(0.25f, 0.25f, 0.25f));

                if (curr == 'p' || curr == 'e' ||
                    curr == 'f' || curr == 's' || curr == 'k' ||
                    curr == 'h' || curr == 'v' || curr == 'j' || curr == 'b')
                    SpawnUtils::SpawnFloor(gameObjectManager, Metro::vec3(x * s, -1.f, z * s), Metro::vec3(s, 0.5f, s));

                if (curr == 'h')
                    SpawnUtils::SpawnWallGate(gameObjectManager, Metro::vec3(x * s, 0.f, z * s), Metro::vec3(0.f, 0.f, 0.f), Metro::vec3(s * 0.5f, s * 0.5f, 0.5f));
                if (curr == 'v')
                    SpawnUtils::SpawnWallGate(gameObjectManager, Metro::vec3(x * s, 0.f, z * s), Metro::vec3(0.f, 90.f, 0.f), Metro::vec3(s * 0.5f, s * 0.5f, 0.5f));

                if (curr == 'j')
                    SpawnUtils::SpawnWallDoor(gameObjectManager, player, Metro::vec3(x * s, 0.f, z * s), Metro::vec3(0.f, 0.f, 0.f), Metro::vec3(s * 0.5f, s * 0.5f, 0.5f));
                if (curr == 'b')
                    SpawnUtils::SpawnWallDoor(gameObjectManager, player, Metro::vec3(x * s, 0.f, z * s), Metro::vec3(0.f, 90.f, 0.f), Metro::vec3(s * 0.5f, s * 0.5f, 0.5f));

                if (GetMapData(x - 1, z, map) == ' ')
                    SpawnUtils::SpawnWall(gameObjectManager, Metro::vec3((x - 0.5) * s, 0.f, z * s), Metro::vec3(0.f, 90.f, 0.f), Metro::vec3(s * 0.5f, s * 0.5f, 0.5f));
                if (GetMapData(x + 1, z, map) == ' ')
                    SpawnUtils::SpawnWall(gameObjectManager, Metro::vec3((x + 0.5) * s, 0.f, z * s), Metro::vec3(0.f, -90.f, 0.f), Metro::vec3(s * 0.5f, s * 0.5f, 0.5f));

                if (GetMapData(x, z - 1, map) == ' ')
                    SpawnUtils::SpawnWall(gameObjectManager, Metro::vec3(x * s, 0.f, (z - 0.5) * s), Metro::vec3(0.f, 0.f, 0.f), Metro::vec3(s * 0.5f, s * 0.5f, 0.5f));
                if (GetMapData(x, z + 1, map) == ' ')
                    SpawnUtils::SpawnWall(gameObjectManager, Metro::vec3(x * s, 0.f, (z + 0.5) * s), Metro::vec3(0.f, 180.f, 0.f), Metro::vec3(s * 0.5f, s * 0.5f, 0.5f));
            }
        }

        return player;
    }
}