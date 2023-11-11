#pragma once

#include "Engine/Containers/String.hpp"
#include "Engine/Containers/List.hpp"

#include <string>
#include <vector>

namespace Editor
{
	struct Asset
	{
		Engine::String path;
		Engine::String name;
		Engine::String extension;

		Asset* parent;
		Engine::List<Asset*> children;

		bool isDirectory = false;
	};

	class AssetsView
	{
	public:
		static void Initialize();

		static bool IsImporting();
		static void Import();

		static void Inspect(bool& show);
	};
}