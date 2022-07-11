#include "Game/Scripts/EnemySpawnerScript.hpp"

#include <Framework/Scripts/Transform3DScript.hpp>
#include "Game/SpawnUtils.hpp"

using namespace Metro;

void EnemySpawnerScript::Update(f32 dt)
{
	m_Timer += dt;
	if (m_Timer >= m_SpawnDelay)
	{
		m_Timer -= m_SpawnDelay;

		auto& trx = GetGameObject().GetScript<Transform3DScript>();
		for (i32 i = 0; i < m_SpawnCount; i++)
		{
			SpawnUtils::SpawnEnemy(GetGameObject().GetGameObjectManager(), m_Target, trx.GetPosition());
		}
	}
}
