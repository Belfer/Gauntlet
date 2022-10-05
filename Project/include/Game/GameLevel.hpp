#pragma once

#include "Engine/Level.hpp"

class GameLevel final : public Gaun::Level
{
public:

private:
	void Start() override;
	void Clean() override;
	void Update(float dt) override;
	void Render() override;
};