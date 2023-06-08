#include "Editor/Selection.hpp"
#include "Engine/Ecs.hpp"
#include "Engine/Resource.hpp"

using namespace Editor;
using namespace Engine;

static Handle s_selected = Handle::Null();

Handle Selection::GetSelected()
{
	return s_selected;
}

void Selection::SetSelected(Handle selected)
{
	s_selected = selected;
}

void Selection::ClearSelection()
{
	s_selected = Handle::Null();
}