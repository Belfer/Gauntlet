#pragma once

using ViewInspectCallback = void(*)(bool&);

class View
{
public:
	static void Inspect();

	static void Add(ViewInspectCallback inspect);
};