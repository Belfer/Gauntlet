#pragma once

#include <Framework/Script.hpp>
#include <Core/Math.hpp>

class FreeLookScript final : public Metro::Script
{
public:
	void Start() override;
	void Update(Metro::f32 dt) override;

private:
	bool m_UseControls = true;

	Metro::f32 m_MoveSpeed = 50.f;
	Metro::f32 m_LookSpeed = 0.5f;

	Metro::vec2 m_PrevLook = Metro::vec2(0.f);
	Metro::vec3 m_Angles = Metro::vec3(0.f);
};