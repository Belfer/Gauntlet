#include "GauntletGame.hpp"
#include "DummyModule.hpp"
#include "Engine/Core/Module.hpp"

#include "Framework/Systems/Renderer.hpp"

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