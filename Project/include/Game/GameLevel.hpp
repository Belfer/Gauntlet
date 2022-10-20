#pragma once

#include "Engine/Level.hpp"
#include "Engine/Graphics.hpp"

using namespace Gaun;

enum struct GameState { LOADING, GAMEPLAY };

struct StaticObject
{
	Resource<ModelData> model;
	glm::mat4 matrix = glm::mat4(1);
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
	void LoadingUpdate(f32 dt);
	void GameplayUpdate(f32 dt);

private:
	GameState m_gameState = GameState::LOADING;
	std::size_t m_meshIdx = 0;

	Pipeline m_pipeline;
	std::vector<StaticObject> m_staticObjects;
};