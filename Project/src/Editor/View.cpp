#include "Editor/View.hpp"

#include "Engine/Containers/List.hpp"

using namespace Engine;
using namespace Editor;

struct InspectorView
{
	bool show = false;
	ViewInspectCallback inspect = nullptr;
};

static List<InspectorView> s_views;

void View::Inspect()
{
	for (auto& view : s_views)
	{
		view.inspect(view.show);
	}
}

void View::Add(ViewInspectCallback inspect)
{
	InspectorView view;
	view.inspect = inspect;
	s_views.Add(view);
}