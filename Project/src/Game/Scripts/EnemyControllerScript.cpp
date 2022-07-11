#include "Game/Scripts/EnemyControllerScript.hpp"

#include <Framework/Scripts/Transform3DScript.hpp>
#include <Framework/Scripts/Body3DScript.hpp>

#include "Game/Scripts/CharacterControllerScript.hpp"
#include "Game/Scripts/HealthScript.hpp"
#include "Game/Scripts/CollisionFlags.hpp"
#include "Game/SpawnUtils.hpp"

using namespace Metro;

void EnemyControllerScript::Start()
{
	auto& charController = GetGameObject().GetScript<CharacterControllerScript>();
	charController.SetProjectileFlags(ENEMY_COLLISION_FLAGS, ENEMY_COLLIDER_FLAGS);
}

void EnemyControllerScript::Update(f32 dt)
{
	auto& trx = GetGameObject().GetScript<Transform3DScript>();
	auto& health = GetGameObject().GetScript<HealthScript>();
	if (health.GetHealth() <= 0.f)
	{
		if (glm::linearRand(0.f, 1.f) < 0.2f)
			SpawnUtils::SpawnPotion(GetGameObject().GetGameObjectManager(), trx.GetPosition(), vec3(0.25f));

		GetGameObject().DestroySelf();
	}

	if (!m_Target.IsValid())
		return;

	auto& charController = GetGameObject().GetScript<CharacterControllerScript>();

	auto& targetTrx = m_Target.GetScript<Transform3DScript>();
	vec3 forward = targetTrx.GetPosition() - trx.GetPosition();
	f32 sqDistance = Math::SqLength(forward);
	forward.y = 0.f;
	forward = Math::Normalize(forward);

	vec3 move = forward * m_MoveSpeed;

	if (sqDistance <= m_SeekDistance * m_SeekDistance)
		m_State = EnemyState::SEEK;
	else
		m_State = EnemyState::IDLE;

	if (sqDistance <= m_AttackDistance * m_AttackDistance)
		m_State = EnemyState::ATTACK;

	if (sqDistance <= m_FleeDistance * m_FleeDistance)
		m_State = EnemyState::FLEE;

	switch (m_State)
	{
	case EnemyState::IDLE:
		charController.Move(vec3(0.f), forward, dt);
		break;

	case EnemyState::WANDER:
		break;

	case EnemyState::SEEK:
		charController.Move(move, forward, dt);
		break;

	case EnemyState::FLEE:
		charController.Move(-move, forward, dt);
		break;

	case EnemyState::ATTACK:
		{
			charController.Move(move, forward, dt);

			m_Timer += dt;
			bool canAttack = m_Timer >= m_AttackDelay;
			if (canAttack)
				m_Timer -= m_AttackDelay;

			if (canAttack)
			{
				switch (m_Type)
				{
				case EnemyType::RANGE:
					charController.RangeAttack();
					break;

				case EnemyType::MELEE:
					charController.MeleeAttack();
					break;
				}
			}
		}
		break;
	}
}

void EnemyControllerScript::SetTarget(GameObject target)
{
	m_Target = target;
}
