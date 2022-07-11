#pragma once

#include <Framework/Script.hpp>

enum struct MenuState { MAIN, LEVELS, CUSTOMIZE, TUTORIAL, CREDITS };

class MenuScript : public Metro::Script
{
public:
	void Update(Metro::f32 dt) override;

private:
	MenuState m_State = MenuState::MAIN;
};