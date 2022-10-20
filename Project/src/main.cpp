#include "Engine/Application.hpp"
#include "Engine/Audio.hpp"

#include "Game/MenuLevel.hpp"
#include "Game/TestLevel.hpp"
#include "Game/GameLevel.hpp"

int main(int argc, char** argv)
{
	//Gaun::Audio::Test();

	Gaun::Application::SetLevel(new TestLevel());
	return Gaun::Application::Run(argc, argv);
}