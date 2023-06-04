#pragma once

#include "Engine/Ecs.hpp"

namespace Engine
{
	class Renderer : public System
	{
	private:
		void Initialize() override;
		void Update() override;
		void Render() override;
		void Clean() override;
	};
}