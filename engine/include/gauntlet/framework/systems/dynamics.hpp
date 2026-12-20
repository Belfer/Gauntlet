#pragma once

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/modules/physics.hpp>

class Dynamics : public System
{
private:
	void Initialize() override;
	void Shutdown() override;

	void Update() override;
	void Render() override;
};