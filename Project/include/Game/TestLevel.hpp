#pragma once

#include "Engine/Level.hpp"
#include "Engine/Graphics.hpp"

using namespace Gaun;

struct GameObject
{
	Resource<ModelData> model;
	glm::mat4 matrix = glm::mat4(1);
};

class TestLevel final : public Level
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

	bool m_loading = true;
	std::size_t m_meshIdx = 0;

	i32 m_drawCount = 2000;

	Scene m_scene;
	Pipeline m_staticPipeline;
	Pipeline m_skinnedPipeline;
	std::vector<GameObject> m_gameObjects;
};