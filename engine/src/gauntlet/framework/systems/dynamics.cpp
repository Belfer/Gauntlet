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
            bool hasRigidBody = entity.HasComponent<RigidBody>();
            if (coll.NeedsBuild(trx.WasDirty()))
                coll.Build(!hasRigidBody, trx.GetMatrix());

            if (hasRigidBody)
            {
                auto& rb = entity.GetComponent<RigidBody>();
                if (rb.GetCollider() != coll.GetCollider())
                {
                    rb.SetCollider(coll.GetCollider());
                }

                rb.Build(trx.GetMatrix());
            }
        });

    EntityManager::ForEach<Transform, CharacterController>(
        [&](Entity entity, Transform& trx, CharacterController& cc)
        {
            cc.Build(trx.GetMatrix());
            Physics::SetCharacterControllerMatrix(cc.GetCharacterController(), trx.GetMatrix());
        });

    Physics::Tick();

    EntityManager::ForEach<Transform, RigidBody>(
        [&](Entity entity, Transform& trx, const RigidBody& rb)
        {
            trx.SetMatrix(Physics::GetRigidBodyMatrix(rb.GetRigidBody()));
        });

    EntityManager::ForEach<Transform, Collider>(
        [&](Entity entity, Transform& trx, Collider& coll)
        {
            // Most colliders are walls and floors that never move: only send the ones whose
            // transform changed this frame.
            if (trx.WasDirty())
                Physics::SetColliderMatrix(coll.GetCollider(), trx.GetMatrix());
        });

    EntityManager::ForEach<Transform, CharacterController>(
        [&](Entity entity, Transform& trx, CharacterController& cc)
        {
            // The controller only moves and turns the character: keep the transform's scale,
            // or a scaled character (a giant boss) would snap back to its unscaled size.
            const Vec3 scale = trx.GetScale();
            trx.SetMatrix(Physics::GetCharacterControllerMatrix(cc.GetCharacterController()));
            trx.SetScale(scale);
        });
}

void Dynamics::Render()
{
	PROFILE_SCOPE("Physics Debug Draw", ProfileCategory::PHYSICS);
	Physics::DebugDraw();
}