#pragma once

#include "Engine/Level.hpp"
#include "Engine/Graphics.hpp"

class GameLevel final : public Gaun::Level
{
public:

private:
	void Start() override;
	void Clean() override;
	void Update(float dt) override;
	void Render() override;

private:
	float m_fps = 0.0f;
	float m_timer = 0.0f;
	int m_frames = 0;

	int m_drawCount = 20;

	Gaun::Pipeline m_pipeline;
	std::vector<Gaun::DrawCommand> m_drawCmds;
};