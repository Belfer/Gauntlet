#pragma once

#include <string>
#include <vector>

namespace Editor
{
	struct Asset
	{
		std::string path;
		std::string name;
		std::string extension;

		Asset* parent;
		std::vector<Asset*> children;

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