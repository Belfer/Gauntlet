#pragma once

namespace Editor
{
	using ViewInspectCallback = void(*)(bool&);

	class View
	{
	public:
		static void Inspect();

		static void Add(ViewInspectCallback inspect);
	};
}