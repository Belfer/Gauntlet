#pragma once

namespace Editor
{
	using InspectorViewCallback = void(*)(bool&);

	class Inspector
	{
	public:
		static void Initialize();
		static void Shutdown();
		static void Render();
		static bool IsPaused();

		static void AddView(InspectorViewCallback inspect);
	};
}