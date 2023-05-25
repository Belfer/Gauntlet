#include "Engine/Application.hpp"
#include "Engine/Module.hpp"

#include "DummyGame.hpp"

using namespace Engine;
using namespace Gauntlet;

int main(int argc, char** argv)
{
	Module::Register(&DummyGame::Initialize, &DummyGame::BindApi, &DummyGame::Reload, &DummyGame::Shutdown);
	return Application::Run(argc, argv);
}