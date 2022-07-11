#pragma once

#include "Framework/Script.hpp"

class EnemySpawnerScript final : public Metro::Script
{
public:
	void Update(Metro::f32 dt) override;

	void SetTarget(Metro::GameObject target) { m_Target = target; }

private:
	Metro::i32 m_SpawnCount = 3.f;
	Metro::f32 m_SpawnDelay = 15.f;
	Metro::f32 m_Timer = m_SpawnDelay;

	Metro::GameObject m_Target;
};