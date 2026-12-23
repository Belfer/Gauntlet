#pragma once

#include <gauntlet/engine/containers/string.hpp>

#include <functional>

struct GameObjectData;

class InspectorView
{
public:
	static void Initialize();
	static void Shutdown();

	static void Present(bool& show);

	// A .gameobject's name, script values and stored components, edited in [data]. [path] is the
	// file its built-in resources live in; [edited] hears when one of them changes.
	static void InspectGameObject(GameObjectData& data, const String& path, std::function<void(const char*)> edited);
};