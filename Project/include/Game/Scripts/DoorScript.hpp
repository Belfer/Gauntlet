#pragma once

#include "Framework/Script.hpp"

class DoorScript final : public Metro::Script
{
public:
	void Update(Metro::f32 dt) override;

	void SetTarget(Metro::GameObject target) { m_Target = target; }

private:
	Metro::GameObject m_Target;
};