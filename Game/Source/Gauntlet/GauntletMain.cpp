#include "Engine/Runtime.hpp"
#include "Engine/Application.hpp"
#include "GauntletGame.hpp"

using namespace Engine;
using namespace Gauntlet;

int main(int argc, char** argv)
{
	Application::SetGame<GauntletGame>();
	return Runtime::Launch(argc, argv);
}