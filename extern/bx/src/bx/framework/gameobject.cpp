#include "bx/framework/gameobject.hpp"

#include <bx/engine/core/macros.hpp>
#include <bx/engine/core/file.hpp>
#include <bx/engine/core/application.hpp>
#include <bx/engine/containers/hash_map.hpp>

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cereal/types/polymorphic.hpp>

#include "bx/framework/gameobject.serial.hpp"
#include "bx/framework/systems/particles.hpp"

#include <cstring>
#include <fstream>
#include <sstream>
#include <exception>
#include <stdexcept>

#include <cstdlib>

static List<String> g_gameObjectClasses;
static HashMap<String, GameObjectMetaData> g_gameObjectMetaDataMap;

static HashMap<String, GameObjectData> g_blueprintCache;

static Scene g_currentScene;
static String g_currentScenePath;
static String g_pendingScenePath;

class GameObjectReceiver : public Receiver
{
public:
	void Receive(const EntityDestroyed& ev)
	{
		auto& gameObjects = g_currentScene.m_gameObjects;
		auto it = std::find_if(gameObjects.begin(), gameObjects.end(),
			[ev](const GameObjectBase* obj)
			{
				return obj->GetEntity() == ev.entity;
			});

		if (it != gameObjects.end())
			gameObjects.erase(it);
	}
};

static GameObjectReceiver g_receiver;

GameObjectData GameObjectData::Load(const String& filepath)
{
	GameObjectData gameObjData;

	std::ifstream stream(File::GetPath(filepath));
	cereal::JSONInputArchive ar(stream);
	ar(cereal::make_nvp("gameobject", gameObjData));

	return gameObjData;
}

void GameObjectData::Save(const String& filepath, const GameObjectData& data)
{
	std::ofstream stream(File::GetPath(filepath));
	cereal::JSONOutputArchive ar(stream);
	ar(cereal::make_nvp("gameobject", data));
}

GameObjectBase::GameObjectBase(Scene& scene, const GameObjectData& data, GameObjectBindObjectFn bindObjFn, GameObjectStartFn startFn, GameObjectUpdateFn updateFn)
	: m_scene(scene)
	, m_name(data.name)
	, m_className(data.className)
	, m_blueprint(data.blueprint)
	, m_properties(data.properties)
	, m_bindObjFn(bindObjFn)
	, m_startFn(startFn)
	, m_updateFn(updateFn)
{
	if (data.entity.GetId() == INVALID_ENTITY_ID)
		m_entity = EntityManager::CreateEntity();
	else
		m_entity = EntityManager::CreateEntityWithId(data.entity.GetId());

	m_scene.Add(this);
}

GameObjectBase::~GameObjectBase()
{
	if (m_entity.IsValid())
		m_entity.Destroy();
}

void GameObjectBase::Initialize(const GameObjectData& data)
{
	for (const auto& cmp : data.components)
	{
		for (auto cmpPtr : m_entity.GetComponents())
		{
			if (cmpPtr->GetTypeId() == cmp->GetTypeId())
			{
				cmpPtr->Copy(*cmp);
			}
		}
	}
}

const GameObjectProperty* GameObjectBase::FindOwnProperty(const String& name) const
{
	for (const auto& prop : m_properties)
		if (prop.name == name)
			return &prop;
	return nullptr;
}

void GameObjectBase::SetProperty(const GameObjectProperty& prop)
{
	for (auto& p : m_properties)
	{
		if (p.name == prop.name)
		{
			p = prop;
			return;
		}
	}
	m_properties.emplace_back(prop);
}

void GameObjectBase::ClearProperty(const String& name)
{
	m_properties.erase(std::remove_if(m_properties.begin(), m_properties.end(),
		[&name](const GameObjectProperty& p) { return p.name == name; }), m_properties.end());
}

const GameObjectProperty* GameObjectBase::GetProperty(const String& name) const
{
	return GameObject::ResolveProperty(m_className, m_blueprint, m_properties, name);
}

const GameObjectPropertyDecl* GameObjectBase::GetPropertyDecl(const String& name) const
{
	return GameObject::FindPropertyDecl(m_className, name);
}

void GameObjectBase::Destroy()
{
	m_scene.Remove(this);
}

void GameObject::Initialize()
{
	Event::Subscribe<EntityDestroyed, GameObjectReceiver>(g_receiver);
}

void GameObject::Shutdown()
{
	Event::Unsubscribe<EntityDestroyed, GameObjectReceiver>(g_receiver);

	g_gameObjectMetaDataMap.clear();
	g_gameObjectClasses.clear();
	g_blueprintCache.clear();

	g_currentScene.m_gameObjects.clear();
}

void GameObject::Register(const String& className, const GameObjectMetaData& metaData)
{
	if (g_gameObjectMetaDataMap.find(className) != g_gameObjectMetaDataMap.end())
		return;

	g_gameObjectClasses.emplace_back(className);
	g_gameObjectMetaDataMap.insert(std::make_pair(className, metaData));

	BX_LOGD("Registered GameObject class: {}", className);
}

const List<String>& GameObject::GetClasses()
{
	return g_gameObjectClasses;
}

const GameObjectMetaData& GameObject::GetClassMetaData(const String& className)
{
	auto it = g_gameObjectMetaDataMap.find(className);
	BX_ASSERT(it != g_gameObjectMetaDataMap.end(), "GameObject class not registered!");
	return it->second;
}

bool GameObject::IsRegistered(const String& className)
{
	return g_gameObjectMetaDataMap.find(className) != g_gameObjectMetaDataMap.end();
}

const GameObjectPropertyDecl* GameObject::FindPropertyDecl(const String& className, const String& name)
{
	auto it = g_gameObjectMetaDataMap.find(className);
	if (it == g_gameObjectMetaDataMap.end())
		return nullptr;
	for (const auto& decl : it->second.properties)
		if (decl.defaultValue.name == name)
			return &decl;
	return nullptr;
}

const GameObjectProperty* GameObject::ResolveProperty(const String& className, const String& blueprint, const List<GameObjectProperty>& own, const String& name)
{
	const auto* decl = FindPropertyDecl(className, name);
	if (!decl)
		return nullptr;

	for (const auto& prop : own)
		if (prop.name == name)
			return &prop;

	// Follow the blueprint chain, guarding against an asset that names itself.
	String path = blueprint;
	for (i32 depth = 0; depth < 8 && !path.empty(); ++depth)
	{
		const auto* data = GetBlueprintData(path);
		if (!data || data->className != className)
			break;
		for (const auto& prop : data->properties)
			if (prop.name == name)
				return &prop;
		path = data->blueprint;
	}

	return &decl->defaultValue;
}

const GameObjectData* GameObject::GetBlueprintData(const String& filepath)
{
	auto it = g_blueprintCache.find(filepath);
	if (it != g_blueprintCache.end())
		return &it->second;

	try
	{
		if (!File::Exists(filepath))
			return nullptr;
		GameObjectData data = GameObjectData::Load(filepath);
		data.components.clear(); // only the class and the values are needed here
		return &g_blueprintCache.insert(std::make_pair(filepath, data)).first->second;
	}
	catch (std::exception& e)
	{
		BX_LOGW("Failed to read blueprint {}: {}", filepath, e.what());
		return nullptr;
	}
}

void GameObject::InvalidateBlueprint(const String& filepath)
{
	g_blueprintCache.erase(filepath);
}

GameObjectBase& GameObject::New(Scene& scene, const String& className)
{
	GameObjectData data{ className, className, Entity::Invalid() };
	return NewFromData(scene, data);
}

GameObjectBase& GameObject::NewFromData(Scene& scene, const GameObjectData& data)
{
	const auto& metaData = GetClassMetaData(data.className);
	metaData.bindClassFn();
	if (!metaData.constructFn(data))
	{
		throw std::runtime_error("Failed to construct game object!");
	}

	return *scene.m_gameObjects[scene.m_gameObjects.size() - 1];
}

GameObjectBase& GameObject::Load(Scene& scene, const String& filepath)
{
	// An instance of a blueprint: its components start as copies of the asset's, and its
	// properties stay linked to the asset until set on the instance.
	GameObjectData gameObjData = GameObjectData::Load(filepath);
	gameObjData.entity = Entity::Invalid();
	gameObjData.blueprint = filepath;
	gameObjData.properties.clear();

	auto& obj = GameObject::NewFromData(Scene::GetCurrent(), gameObjData);
	obj.SetName(gameObjData.name);
	obj.Initialize(gameObjData);

	return obj;
}

void GameObject::Save(const GameObjectBase& gameObj, const String& filepath)
{
	GameObjectData gameObjData;
	gameObjData.name = gameObj.GetName();
	gameObjData.className = gameObj.GetClassName();
	gameObjData.entity = Entity::Invalid();
	gameObjData.properties = gameObj.GetProperties();
	// Saving an object back over its own blueprint must not make the asset point at itself.
	gameObjData.blueprint = gameObj.GetBlueprint() == filepath ? GameObjectData::Load(filepath).blueprint : gameObj.GetBlueprint();

	const auto& cmpPtrs = gameObj.GetEntity().GetComponents();
	gameObjData.components.reserve(cmpPtrs.size());
	for (const auto cmpPtr : cmpPtrs)
	{
		gameObjData.components.emplace_back(cmpPtr, [](ComponentBase*) {});
	}

	GameObjectData::Save(filepath, gameObjData);
	InvalidateBlueprint(filepath);
}

GameObjectBase& GameObject::Find(Scene& scene, EntityId entityId)
{
	for (auto& gameObj : scene.m_gameObjects)
		if (gameObj->GetEntity().GetId() == entityId)
			return *gameObj;
	BX_FAIL("No game object found for entity ID!");
	std::abort(); // BX_FAIL compiles out in release; never return a dangling reference
}

GameObjectBase& GameObject::Duplicate(const GameObjectBase& gameObj)
{
	String name = gameObj.GetName();
	Entity entity = gameObj.GetEntity();

	auto& copy = GameObject::New(Scene::GetCurrent(), gameObj.GetClassName());
	copy.SetName(name);
	copy.SetBlueprint(gameObj.GetBlueprint());
	copy.m_properties = gameObj.GetProperties();

	const auto& cmps = entity.GetComponents();
	const auto& copyCmps = copy.GetEntity().GetComponents();
	for (SizeType i = 0; i < cmps.size(); ++i)
	{
		copyCmps[i]->Copy(*cmps[i]);
	}
	return copy;
}

void Scene::Create(const String& filename)
{
	Scene scene;
	Save(scene, filename);
}

void Scene::Load(const String& filename)
{
	g_currentScenePath = filename;
	Load(g_currentScene, filename);
}

void Scene::RequestLoad(const String& filename)
{
	g_pendingScenePath = filename;
}

bool Scene::ApplyPendingLoad()
{
	if (g_pendingScenePath.empty())
		return false;

	const String filename = g_pendingScenePath;
	g_pendingScenePath.clear();

	// Destroy every object of the current level. The EntityDestroyed receiver
	// removes each one from m_gameObjects, so iterate copies.
	List<GameObjectBase*> objects = g_currentScene.m_gameObjects;
	objects.insert(objects.end(), g_currentScene.m_pendingRemoved.begin(), g_currentScene.m_pendingRemoved.end());
	for (auto* gameObj : objects)
	{
		Entity entity = gameObj->GetEntity();
		if (entity.IsValid())
			entity.Destroy();
	}

	Particles::Clear();
	Load(filename);
	return true;
}

const String& Scene::GetCurrentPath()
{
	return g_currentScenePath;
}

void Scene::Save(const String& filename)
{
	Save(g_currentScene, filename);
}

void Scene::Load(Scene& scene, const String& filename)
{
	if (!File::Exists(filename))
	{
		BX_LOGW("Failed to load non-existent scene: {}", filename);
		return;
	}

	scene.m_gameObjects.clear();
	scene.m_pendingAdded.clear();
	scene.m_pendingRemoved.clear();

	try
	{
		std::ifstream stream(File::GetPath(filename));
		cereal::JSONInputArchive ar(stream);
		ar(cereal::make_nvp("scene", scene));
	}
	catch (cereal::Exception& e)
	{
		BX_LOGW("Failed to load scene ({}): {}", filename, e.what());
	}
}

void Scene::Save(const Scene& scene, const String& filename)
{
	try
	{
		std::ofstream stream(File::GetPath(filename));
		cereal::JSONOutputArchive ar(stream);
		ar(cereal::make_nvp("scene", scene));
	}
	catch (cereal::Exception& e)
	{
		BX_LOGW("Failed to save scene ({}): {}", filename, e.what());
	}
}

Scene& Scene::GetCurrent()
{
	return g_currentScene;
}

void Scene::Update()
{
	// Ensure all gameobjects are started before update
	List<GameObjectBase*> added = m_pendingAdded;
	while (!added.empty())
	{
		m_pendingAdded.clear();

		// Start game objects
		for (auto& go : added)
			go->Start();

		added = m_pendingAdded;
	}

	// Update game objects. Iterate a copy: scripts may create or destroy
	// objects during their update.
	const List<GameObjectBase*> updating = m_gameObjects;
	for (const auto& go : updating)
		go->Update();

	// Remove pending objects
	for (const auto& go : m_pendingRemoved)
		go->GetEntity().Destroy();
	m_pendingRemoved.clear();
}