#pragma once

namespace Gauntlet
{
	class DummyGame
	{
	public:
		static void Initialize();
		static void BindApi();
		static void Reload();
		static void Shutdown();
	};
}