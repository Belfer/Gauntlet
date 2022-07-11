#include "Game/Scripts/ProjectileScript.hpp"

#include <Framework/Scripts/Transform3DScript.hpp>
#include <Framework/Scripts/Body3DScript.hpp>

#include "Game/Scripts/CharacterControllerScript.hpp"
#include "Game/Scripts/PlayerControllerScript.hpp"

using namespace Metro;

void ProjectileScript::Start()
{
	auto& body = GetGameObject().GetScript<Body3DScript>();
	body.SetCollisionCallback(std::bind(&ProjectileScript::OnCollision, this, std::placeholders::_1));
}

void ProjectileScript::Update(f32 dt)
{
	auto& trx = GetGameObject().GetScript<Transform3DScript>();
	auto& body = GetGameObject().GetScript<Body3DScript>();
	
	body.SetVelocity(m_Velocity);
	//trx.SetPosition(trx.GetPosition() + m_Velocity * dt);

	m_Timer += dt;
	if (m_Timer >= m_Lifetime)
		GetGameObject().DestroySelf();
}

void ProjectileScript::SetLifetime(Metro::f32 lt)
{
	m_Lifetime = lt;
}

void ProjectileScript::SetDamage(Metro::f32 dmg)
{
	m_Damage = dmg;
}

void ProjectileScript::SetVelocity(const Metro::vec3& vel)
{
	m_Velocity = vel;
}

void ProjectileScript::OnCollision(GameObject other)
{
	if (other.HasScript<CharacterControllerScript>())
	{
		auto& charController = other.GetScript<CharacterControllerScript>();
		charController.TakeDamage(m_Damage);
	}

	if (m_Origin.HasScript<PlayerControllerScript>())
	{
		auto& player = m_Origin.GetScript<PlayerControllerScript>();
		player.AddScore(m_Damage);
	}

	GetGameObject().DestroySelf();
}
