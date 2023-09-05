#include "GauntletEditor.hpp"
#include "DummyView.hpp"
#include "Editor/View.hpp"
#include "Editor/SceneView.hpp"

#include "Framework/GameObject.hpp"

using namespace Engine;
using namespace Editor;
using namespace Gauntlet;

void GauntletEditor::Setup()
{
	View::Add(&DummyView::Inspect);
}

void GauntletEditor::Config()
{
}


void GauntletEditor::Init()
{
	
}

void GauntletEditor::Update()
{
}

void GauntletEditor::Render()
{
}