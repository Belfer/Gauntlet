#pragma once

#include <Framework/Script.hpp>

class HealthScript final : public Metro::Script
{
public:
	Metro::f32 GetHealth() { return m_Health; }
	void SetHealth(Metro::f32 health) { m_Health = health; }

private:
	Metro::f32 m_Health = 100.f;
};