#pragma once

#include "Engine/Level.hpp"
#include "Engine/Graphics.hpp"

using namespace Gaun;

struct GameObject
{
	Resource<MeshData> mesh;
	glm::mat4 matrix = glm::mat4(1);
};

struct DrawCache
{
	Resource<MeshData> mesh;
	std::vector<glm::mat4> matrices;
};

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
	std::vector<GameObject> m_gameObjects;
};