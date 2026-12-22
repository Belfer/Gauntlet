#include "gauntlet/framework/systems/dynamics.hpp"
#include <gauntlet/engine/core/profiler.hpp>

#include "gauntlet/framework/components/transform.hpp"
#include "gauntlet/framework/components/collider.hpp"
#include "gauntlet/framework/components/rigidbody.hpp"
#include "gauntlet/framework/components/character_controller.hpp"

void Dynamics::Initialize()
{
}

void Dynamics::Shutdown()
{
}

void Dynamics::SyncWithScene()
{
    EntityManager::ForEach<Transform>(
        [&](Entity entity, Transform& trx)
        {
            trx.Update();
        });

    EntityManager::ForEach<Transform, Collider>(
        [&](Entity entity, Transform& trx, Collider& coll)
        {
            bool hasRigidBody = entity.HasComponent<RigidBody>();
            coll.Build(!hasRigidBody, trx.GetMatrix());

            if (hasRigidBody)
            {
                auto& rb = entity.GetComponent<RigidBody>();
                if (rb.GetCollider() != coll.GetCollider())
                {
                    rb.SetCollider(coll.GetCollider());
                }

                rb.Build(trx.GetMatrix());
                Physics::SetRigidBodyMatrix(rb.GetRigidBody(), trx.GetMatrix());
            }

            Physics::SetColliderMatrix(coll.GetCollider(), trx.GetMatrix());
        });

    EntityManager::ForEach<Transform, CharacterController>(
        [&](Entity entity, Transform& trx, CharacterController& cc)
        {
            cc.Build(trx.GetMatrix());
            Physics::SetCharacterControllerMatrix(cc.GetCharacterController(), trx.GetMatrix());
        });
}

void Dynamics::Update()
{
    PROFILE_SCOPE("Dynamics", ProfileCategory::PHYSICS);
    EntityManager::ForEach<Transform>(
        [&](Entity entity, Transform& trx)
        {
            trx.Update();
        });

    EntityManager::ForEach<Transform, Collider>(
        [&](Entity entity, Transform& trx, Collider& coll)
        {
            if (coll.NeedsBuild(trx.WasDirty()))
                coll.Build(!entity.HasComponent<RigidBody>(), trx.GetMatrix());
        });

    EntityManager::ForEach<Transform, Collider, RigidBody>(
        [&](Entity entity, Transform& trx, Collider& coll, RigidBody& rb)
        {
            if (rb.GetCollider() != coll.GetCollider())
                rb.SetCollider(coll.GetCollider());

            rb.Build(trx.GetMatrix());
        });

    // Position and rotation go to and from physics as they are: no matrices to build, invert or
    // decompose for every character each frame.
    EntityManager::ForEach<Transform, CharacterController>(
        [&](Entity entity, Transform& trx, CharacterController& cc)
        {
            cc.Build(trx.GetMatrix());
            Physics::SetCharacterControllerPose(cc.GetCharacterController(), trx.GetPosition(), trx.GetRotation());
        });

    Physics::Tick();

    EntityManager::ForEach<Transform, RigidBody>(
        [&](Entity entity, Transform& trx, const RigidBody& rb)
        {
            Vec3 position;
            Quat rotation;
            Physics::GetRigidBodyPose(rb.GetRigidBody(), position, rotation);
            trx.Set(position, rotation, Vec3(1, 1, 1));
        });

    EntityManager::ForEach<Transform, Collider>(
        [&](Entity entity, Transform& trx, Collider& coll)
        {
            // Most colliders are walls and floors that never move: only send the ones whose
            // transform changed this frame.
            if (trx.WasDirty())
                Physics::SetColliderPose(coll.GetCollider(), trx.GetPosition(), trx.GetRotation());
        });

    EntityManager::ForEach<Transform, CharacterController>(
        [&](Entity entity, Transform& trx, CharacterController& cc)
        {
            // The controller only moves and turns the character: the transform keeps its scale,
            // or a scaled character (a giant boss) would snap back to its unscaled size.
            Vec3 position;
            Quat rotation;
            Physics::GetCharacterControllerPose(cc.GetCharacterController(), position, rotation);
            trx.SetPosition(position);
            trx.SetRotation(rotation);
        });
}

void Dynamics::Render()
{
	PROFILE_SCOPE("Physics Debug Draw", ProfileCategory::PHYSICS);
	Physics::DebugDraw();
}