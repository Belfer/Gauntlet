#pragma once

namespace Gauntlet
{
	class DummyModule
	{
	public:
		static void Initialize();
		static void BindApi();
		static void Reload();
		static void Shutdown();
	};
}