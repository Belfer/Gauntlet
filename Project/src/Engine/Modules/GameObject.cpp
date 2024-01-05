#include "Engine/Modules/GameObject.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Core/File.hpp"
#include "Engine/Containers/HashMap.hpp"

#include "Engine/Containers/List.serial.hpp"
#include "Engine/Modules/GameObject.serial.hpp"

#include "Framework/Components/Transform.hpp"
#include "Framework/Components/Transform.serial.hpp"

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>

static HashMap<String, GameObject::ConstructCallback> s_constructMap;
static List<String> s_gameObjectClasses;

static List<GameObjectBase*> s_addQueue;
static List<GameObjectBase*> s_gameObjects;

GameObjectBase::GameObjectBase(const String& className, Entity entity,
	StartCallback startFn,
	UpdateCallback updateFn)
	: m_className(className)
	, m_entity(entity)
	, m_startFn(startFn)
	, m_updateFn(updateFn)
{
	s_addQueue.Add(this);
	s_gameObjects.Add(this);
}

void GameObject::Initialize()
{
}

void GameObject::Shutdown()
{
	s_constructMap.Clear();
	s_gameObjectClasses.Clear();

	s_addQueue.Clear();
	s_gameObjects.Clear();
}

void GameObject::Register(const String& className, ConstructCallback construct)
{
	s_constructMap.Insert(className, construct);
	s_gameObjectClasses.Add(className);

	//Log::Info("Registered GameObject class: {}", go.name);
}

const List<String>& GameObject::GetClasses()
{
	return s_gameObjectClasses;
}

GameObjectBase* GameObject::New(const String& name)
{
	auto it = s_constructMap.Find(name);
	ENGINE_ASSERT(it != s_constructMap.end(), "GameObject class not registered!");
	return it->value();
}

const List<GameObjectBase*>& GameObject::GetGameObjects()
{
	return s_gameObjects;
}

void Scene::Load(const String& filename)
{
	std::ifstream is(File::GetPath(filename));
	cereal::JSONInputArchive ar(is);
	
	SizeType count;
	ar(count);
	
	for (SizeType i = 0; i < count; ++i)
	{
		String className;
		ar(className);
	
		auto gameObject = GameObject::New(className);
		auto entity = gameObject->GetEntity();
	
		if (entity.HasComponent<Transform>())
		{
			ar(*entity.GetComponent<Transform>().Get());
		}
		
		// TODO: The following works because GameObject::New will have a callback to add a new item to the list.
		// However, this is highly dependant on all things working correctly which isn't reliable, so a better
		// solution must be found.
		
		//auto& go = s_gameObjects[i];
	}
}

void Scene::Save(const String& filename)
{
	std::ofstream os(File::GetPath(filename));
	cereal::JSONOutputArchive ar(os);
	
	ar(s_gameObjects.Count());
	
	for (SizeType i = 0; i < s_gameObjects.Count(); ++i)
	{
		auto gameObject = s_gameObjects[i];
		ar(gameObject->GetClassName());
	
		auto entity = gameObject->GetEntity();
		if (entity.HasComponent<Transform>())
		{
			ar(*entity.GetComponent<Transform>().Get());
		}
	}
}

//void Scene::Add(const GameObject& gameObject)
//{
//	s_addQueue.Add(gameObject);
//	s_gameObjects.Add(gameObject);
//}
//
//void Scene::Remove(const GameObject& gameObject)
//{
//	// TODO: Implement this
//
//	// TODO: Remove
//	//for (SizeType i = 0; i < s_gameObjects.Count(); ++i)
//	//{
//	//	if (s_gameObjects[i].GetEntity() == gameObject.GetEntity())
//	//		s_gameObjects.Remove(i);
//	//	return;
//	//}
//}

void Scene::Update()
{
	auto addQueue = s_addQueue;
	s_addQueue.Clear();

	for (const auto& go : addQueue)
	{
		go->Start();
	}

	for (const auto& go : s_gameObjects)
	{
		go->Update();
	}
}