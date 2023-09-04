#include "Framework/GameObject.hpp"

#include "Engine/Log.hpp"

#include <unordered_map>

using namespace Engine;

static std::unordered_map<std::string, MetaGameObject> s_metaGameObjectsMap;
static std::vector<std::string> s_metaGameObjects;

void GameObject::Register(const MetaGameObject& go)
{
	s_metaGameObjectsMap.insert(std::make_pair(go.name, go));
	s_metaGameObjects.emplace_back(go.name);

	Log::Info("Registered game object class: {}", go.name);
}

const std::vector<std::string>& GameObject::GetMetaGameObjects()
{
	return s_metaGameObjects;
}

void GameObject::New(const std::string& name)
{
	auto it = s_metaGameObjectsMap.find(name);
	if (it == s_metaGameObjectsMap.end())
		return;
	it->second.constructor();
}