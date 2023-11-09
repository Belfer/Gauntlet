#include "Editor/Selection.hpp"
#include "Engine/Ecs.hpp"
#include "Engine/Resource.hpp"

using namespace Editor;
using namespace Engine;

static Object s_selected = Object::Null();

Object Selection::GetSelected()
{
	return s_selected;
}

void Selection::SetSelected(Object selected)
{
	s_selected = selected;
}

void Selection::ClearSelection()
{
	s_selected = Object::Null();
}