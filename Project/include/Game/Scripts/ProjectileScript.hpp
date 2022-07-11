#pragma once

#include "Framework/Script.hpp"

class ProjectileScript final : public Metro::Script
{
public:
	void Start() override;
	void Update(Metro::f32 dt) override;

	void SetLifetime(Metro::f32 lt);
	void SetDamage(Metro::f32 dmg);
	void SetVelocity(const Metro::vec3& vel);

	void SetOrigin(Metro::GameObject origin) { m_Origin = origin; }

private:
	void OnCollision(Metro::GameObject other);

	Metro::f32 m_Lifetime = 1.f;
	Metro::f32 m_Damage = 10.f;
	Metro::vec3 m_Velocity = Metro::vec3(0.f);

	Metro::GameObject m_Origin;

	Metro::f32 m_Timer = 0.f;
};
