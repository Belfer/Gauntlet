#pragma once

#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/core/resource.hpp>

#include <functional>

struct GameObjectData;
class Material;
class Mesh;

class InspectorView
{
public:
	static void Initialize();
	static void Shutdown();

	static void Present(bool& show);

	// A .gameobject's name, script values and stored components, edited in [data]. [path] is the
	// file its built-in resources live in; [edited] hears when one of them changes.
	static void InspectGameObject(GameObjectData& data, const String& path, std::function<void(const char*)> edited);

	// The Inspector's resource slots (pick, drop, built-in, edit in place), for other editors.
	static bool MaterialSlot(const char* id, Resource<Material>& material);
	static bool MeshSlot(const char* id, Resource<Mesh>& mesh);
};