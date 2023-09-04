#pragma once

#include "Engine/Math.hpp"

#include <string>
#include <vector>
#include <functional>

namespace Engine
{
	struct MetaGameObject
	{
		using ConstructorCallback = std::function<void()>;

		std::string name;
		ConstructorCallback constructor;
	};

	class GameObject
	{
	public:
		static void Register(const MetaGameObject& go);

		static const std::vector<std::string>& GetMetaGameObjects();

		static void New(const std::string& name);
	};
}