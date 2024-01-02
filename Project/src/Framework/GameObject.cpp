#include "Framework/GameObject.hpp"

#include "Engine/Log.hpp"
#include "Engine/Containers/HashMap.hpp"

static HashMap<String, MetaGameObject> s_metaGameObjectsMap;
static List<String> s_metaGameObjects;

void GameObject::Register(const MetaGameObject& go)
{
	s_metaGameObjectsMap.Insert(go.name, go);
	s_metaGameObjects.Add(go.name);

	//Log::Info("Registered GameObject class: {}", go.name);
}

const List<String>& GameObject::GetMetaGameObjects()
{
	return s_metaGameObjects;
}

void GameObject::New(const String& name)
{
	auto it = s_metaGameObjectsMap.Find(name);
	if (it == s_metaGameObjectsMap.end())
		return;
	it->value.constructor();
}

void GameObject::Clear()
{
	s_metaGameObjectsMap.Clear();
	s_metaGameObjects.Clear();
}