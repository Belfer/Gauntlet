#include "GauntletGame.hpp"
#include "DummyModule.hpp"
#include "Engine/Module.hpp"

#include "Framework/Systems/Renderer.hpp"

using namespace Engine;
using namespace Gauntlet;

void GauntletGame::Setup()
{
	Module::Register(&DummyModule::Initialize, &DummyModule::BindApi, &DummyModule::Reload, &DummyModule::Shutdown);
}

void GauntletGame::Configure()
{
}

void GauntletGame::Initialize()
{
	SystemManager::AddSystem<Renderer>();
}

void GauntletGame::Update()
{
}

void GauntletGame::Render()
{
}