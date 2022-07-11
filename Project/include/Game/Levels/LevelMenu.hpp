#pragma once

#include "Framework/Level.hpp"

class LevelMenu : public Metro::Level
{
public:
	void Load(Metro::Application& application) override;
	void UnLoad() override;

private:
};