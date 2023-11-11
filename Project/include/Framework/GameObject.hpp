#pragma once

#include "Engine/Math.hpp"
#include "Engine/Containers/String.hpp"
#include "Engine/Containers/List.hpp"

#include <functional>

namespace Engine
{
	struct MetaGameObject
	{
		using ConstructorCallback = std::function<void()>;

		String name;
		ConstructorCallback constructor;
	};

	class GameObject
	{
	public:
		static void Register(const MetaGameObject& go);

		static const List<String>& GetMetaGameObjects();

		static void New(const String& name);
	};
}