#include "Editor/Application.hpp"
#include "GauntletGame.hpp"
#include "GauntletEditor.hpp"

using namespace Editor;
using namespace Gauntlet;

int main(int argc, char** argv)
{
	GauntletGame::Setup();
	GauntletEditor::Setup();
	return Application::Run(argc, argv);
}