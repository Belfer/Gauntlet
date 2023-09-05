#include "GauntletGame.hpp"
#include "DummyModule.hpp"
#include "Engine/Module.hpp"

using namespace Engine;
using namespace Gauntlet;

void GauntletGame::Setup()
{
	Module::Register(&DummyModule::Initialize, &DummyModule::BindApi, &DummyModule::Reload, &DummyModule::Shutdown);
}

void GauntletGame::Config()
{
}

void GauntletGame::Init()
{
}

void GauntletGame::Update()
{
}

void GauntletGame::Render()
{
}