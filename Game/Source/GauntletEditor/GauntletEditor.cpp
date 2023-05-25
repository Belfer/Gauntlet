#include "Editor/Application.hpp"
#include "Editor/Inspector.hpp"
#include "Engine/Module.hpp"

#include "DummyGame.hpp"
#include "DummyEditor.hpp"

using namespace Editor;
using namespace Gauntlet;

int main(int argc, char** argv)
{
	Engine::Module::Register(&DummyGame::Initialize, &DummyGame::BindApi, &DummyGame::Reload, &DummyGame::Shutdown);
	Inspector::AddView(&DummyEditor::Inspect);
	return Application::Run(argc, argv);
}