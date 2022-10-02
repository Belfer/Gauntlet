#include "Engine/Application.hpp"
#include "Game/MenuLevel.hpp"

int main(int argc, char** argv)
{
	Gaun::Application::SetLevel(new MenuLevel());
	return Gaun::Application::Run(argc, argv);
}