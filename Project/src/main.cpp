#include "Engine/Application.hpp"
#include "Game/MenuLevel.hpp"

#include "Engine/Audio.hpp"

int main(int argc, char** argv)
{
	//Gaun::Audio::Test();

	Gaun::Application::SetLevel(new MenuLevel());
	return Gaun::Application::Run(argc, argv);
}