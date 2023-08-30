#include "Engine/Runtime.hpp"
#include "Engine/Application.hpp"
#include "GauntletGame.hpp"
#include "GauntletEditor.hpp"

using namespace Engine;
using namespace Gauntlet;

int main(int argc, char** argv)
{
	Application::SetGame<GauntletGame>();
	Application::SetGame<GauntletEditor>();
	return Runtime::Launch(argc, argv);
}