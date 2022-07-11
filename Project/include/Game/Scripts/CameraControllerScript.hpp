#pragma once

#include <Framework/Script.hpp>
#include <Core/Math.hpp>

class CameraControllerScript final : public Metro::Script
{
public:
	void Start() override;
	void Update(Metro::f32 dt) override;

	void SetTarget(Metro::GameObject target);

private:
	Metro::GameObject m_Target;
};