#include "Framework/GameObject.hpp"

#include "Engine/Log.hpp"
#include "Engine/Containers/HashMap.hpp"

using namespace Engine;

static HashMap<String, MetaGameObject> s_metaGameObjectsMap;
static List<String> s_metaGameObjects;

void GameObject::Register(const MetaGameObject& go)
{
	s_metaGameObjectsMap.insert(std::make_pair(go.name, go));
	s_metaGameObjects.Add(go.name);

	Log::Info("Registered game object class: {}", go.name);
}

const List<String>& GameObject::GetMetaGameObjects()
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