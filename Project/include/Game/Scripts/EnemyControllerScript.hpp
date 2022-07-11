#pragma once

#include <Framework/Script.hpp>

enum struct EnemyType { RANGE, MELEE };
enum struct EnemyState { IDLE, WANDER, SEEK, FLEE, ATTACK };

class EnemyControllerScript final : public Metro::Script
{
public:
	void Start() override;
	void Update(Metro::f32 dt) override;

	void SetTarget(Metro::GameObject target);
	void SetType(EnemyType type) { m_Type = type; }

	void SetMoveSpeed(Metro::f32 v) { m_MoveSpeed = v; }
	void SetAttackDistance(Metro::f32 v) { m_AttackDistance = v; }
	void SetSeekDistance(Metro::f32 v) { m_SeekDistance = v; }
	void SetFleeDistance(Metro::f32 v) { m_FleeDistance = v; }
	void SetAttackDelay(Metro::f32 v) { m_AttackDelay = v; }

private:
	Metro::GameObject m_Target;

	Metro::f32 m_MoveSpeed = 6.5f;

	Metro::f32 m_AttackDistance = 7.5f;
	Metro::f32 m_SeekDistance = 20.f;
	Metro::f32 m_FleeDistance = 5.f;

	Metro::f32 m_AttackDelay = 1.5f;
	Metro::f32 m_Timer = m_AttackDelay;

	EnemyState m_State = EnemyState::IDLE;

	EnemyType m_Type = EnemyType::RANGE;
};