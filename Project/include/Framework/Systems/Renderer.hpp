#pragma once

#include "Engine/Core/Ecs.hpp"

class Renderer : public System
{
private:
	void Initialize() override;
	void Update() override;
	void Render() override;
	void Clean() override;
};