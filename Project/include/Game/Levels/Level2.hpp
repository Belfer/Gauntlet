#pragma once

#include "Framework/Level.hpp"

class Level2 : public Metro::Level
{
public:
	void Load(Metro::Application& application) override;
	void UnLoad() override;

private:
};