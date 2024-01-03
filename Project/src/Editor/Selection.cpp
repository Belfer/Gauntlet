#include "Editor/Selection.hpp"

#include "Engine/Core/Ecs.hpp"
#include "Engine/Core/Resource.hpp"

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