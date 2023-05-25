#include "GauntletEditor.hpp"
#include "DummyView.hpp"
#include "Editor/Inspector.hpp"

using namespace Editor;
using namespace Gauntlet;

void GauntletEditor::Setup()
{
	Inspector::AddView(&DummyView::Inspect);
}