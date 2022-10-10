#pragma once

#include "Engine/Level.hpp"
#include "Engine/Graphics.hpp"

using namespace Gaun;

class GameLevel final : public Level
{
public:

private:
	void Start() override;
	void Clean() override;
	void Update(f32 dt) override;
	void Render() override;

private:
	f32 m_fps = 0.0f;
	f32 m_timer = 0.0f;
	i32 m_frames = 0;

	i32 m_drawCount = 2000;

	Pipeline m_pipeline;
	std::vector<Resource<MeshData>> m_meshes;
	std::vector<DrawCommand> m_cmds;
};