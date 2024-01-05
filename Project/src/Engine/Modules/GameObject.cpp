#include "Engine/Modules/GameObject.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Core/File.hpp"
#include "Engine/Containers/HashMap.hpp"

#include "Engine/Containers/List.serial.hpp"
#include "Engine/Modules/GameObject.serial.hpp"

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>

static HashMap<String, GameObject::ConstructorCallback> s_constructorsMap;
static List<String> s_gameObjectClasses;

static List<GameObject> s_addQueue;
static List<GameObject> s_gameObjects;

void GameObject::Initialize()
{
}

void GameObject::Shutdown()
{
	s_constructorsMap.Clear();
	s_gameObjectClasses.Clear();

	s_addQueue.Clear();
	s_gameObjects.Clear();
}

void GameObject::Register(const String& name, GameObject::ConstructorCallback constructor)
{
	s_constructorsMap.Insert(name, constructor);
	s_gameObjectClasses.Add(name);

	//Log::Info("Registered GameObject class: {}", go.name);
}

const List<String>& GameObject::GetClasses()
{
	return s_gameObjectClasses;
}

void GameObject::New(const String& name)
{
	auto it = s_constructorsMap.Find(name);
	if (it == s_constructorsMap.end())
		return;
	it->value();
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

		GameObject::New(className);
		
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
		const auto& go = s_gameObjects[i];
		ar(go.m_className);
	}
}

void Scene::Add(const GameObject& gameObject)
{
	s_addQueue.Add(gameObject);
	s_gameObjects.Add(gameObject);
}

void Scene::Remove(const GameObject& gameObject)
{
	// TODO: Implement this

	// TODO: Remove
	//for (SizeType i = 0; i < s_gameObjects.Count(); ++i)
	//{
	//	if (s_gameObjects[i].GetEntity() == gameObject.GetEntity())
	//		s_gameObjects.Remove(i);
	//	return;
	//}
}

const List<GameObject>& Scene::GetGameObjects()
{
	return s_gameObjects;
}

void Scene::Update()
{
	auto addQueue = s_addQueue;
	s_addQueue.Clear();

	for (const auto& go : addQueue)
	{
		go.Start();
	}

	for (const auto& go : s_gameObjects)
	{
		go.Update();
	}
}