#include "GauntletEditor.hpp"
#include "GauntletGame.hpp"
#include "DummyView.hpp"
#include "Editor/View.hpp"
#include "Editor/SceneView.hpp"

#include "Framework/GameObject.hpp"

using namespace Engine;
using namespace Editor;
using namespace Gauntlet;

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