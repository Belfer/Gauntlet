#include "GauntletEditor.hpp"
#include "GauntletGame.hpp"
#include "DummyView.hpp"

#include "Editor/View.hpp"
#include "Editor/SceneView.hpp"

#include "Engine/Modules/GameObject.hpp"

void GauntletEditor::Setup()
{
	GauntletGame::Setup();

	View::Add(&DummyView::Inspect);
}

void GauntletEditor::Configure()
{
	GauntletGame::Configure();
}

void GauntletEditor::Initialize()
{
	GauntletGame::Initialize();
}

void GauntletEditor::Update()
{
	GauntletGame::Update();
}

void GauntletEditor::Render()
{
	GauntletGame::Render();
}