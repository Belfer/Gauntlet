#include "Engine/Application.hpp"
#include "GauntletGame.hpp"

using namespace Engine;
using namespace Gauntlet;

int main(int argc, char** argv)
{
	GauntletGame::Setup();
	return Application::Run(argc, argv);
}