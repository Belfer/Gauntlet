#include "Game/Scripts/DoorScript.hpp"

#include "Game/Scripts/PlayerControllerScript.hpp"

using namespace Metro;

void DoorScript::Update(f32 dt)
{
	auto& p = m_Target.GetScript<PlayerControllerScript>();
	if (p.HasKey()) GetGameObject().DestroySelf();
}
