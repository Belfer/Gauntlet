#include "GauntletEditor.hpp"
#include "DummyView.hpp"
#include "Editor/View.hpp"

using namespace Editor;
using namespace Gauntlet;

void GauntletEditor::Setup()
{
	View::Add(&DummyView::Inspect);
}