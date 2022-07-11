#pragma once

#include <Framework/Level.hpp>

class LevelTest : public Metro::Level
{
public:
	void Load(Metro::Application& application) override;
	void UnLoad() override;

private:
};