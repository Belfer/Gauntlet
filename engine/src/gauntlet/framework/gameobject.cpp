#include "gauntlet/framework/gameobject.hpp"
#include "gauntlet/framework/placed_objects.hpp"
#include <chrono>
#include <gauntlet/engine/core/profiler.hpp>

#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/asset_header.serial.hpp>
#include <gauntlet/engine/core/json.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/core/application.hpp>
#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cereal/types/polymorphic.hpp>

#include "gauntlet/framework/gameobject.serial.hpp"
#include "gauntlet/framework/systems/particles.hpp"
#include "gauntlet/framework/systems/dynamics.hpp"
#include "gauntlet/framework/components/transform.hpp"
#include "gauntlet/framework/components/mesh_filter.hpp"
#include "gauntlet/framework/components/collider.hpp"
#include "gauntlet/framework/resources/mesh.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>
#include <exception>
#include <stdexcept>

#include <cstdlib>

static List<String> g_gameObjectClasses;
static HashMap<String, GameObjectMetaData> g_gameObjectMetaDataMap;

static HashMap<String, GameObjectData> g_assetCache;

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

// Inline resources (RESOURCE_SYSTEM.md, section 5): a .gameobject or .scene keeps the resources
// made inside it in a "resources" section after its header, written and read with yyjson next to
// the cereal payload, so the payload's references to them ({uuid, path: "file#name"}) find them.
static void AddInlineResources(String& text, const String& container)
{
	if (ResourceCache::GetInline(container).empty())
		return;
	AssetFile::InsertJsonMember(text, "resources", ResourceCache::WriteInline(container));
}

// Puts a container's inline resources in the cache before its objects refer to them.
static void RestoreInlineResources(const String& text, const String& container)
{
	if (text.find("\"resources\"") == String::npos)
		return;
	const JsonDocument doc = JsonDocument::Parse(text);
	const JsonValue resources = doc.Root()["resources"];
	if (resources.IsArray())
		ResourceCache::RestoreInline(container, resources.Write());
}

static String ReadFileText(const String& path)
{
	InputFile streamFile = File::Open(path);
	std::istream& stream = streamFile.Stream();
	std::stringstream buffer;
	buffer << stream.rdbuf();
	return buffer.str();
}

static void WriteFileText(const String& path, const String& text)
{
	std::ofstream stream(File::GetPath(path));	// text mode, as the files always were
	stream << text;
}

GameObjectData GameObjectData::Load(const String& filepath)
{
	GameObjectData gameObjData;

	ResourceOwnerScope owner("GameObject " + filepath);
	const String text = ReadFileText(filepath);
	RestoreInlineResources(text, filepath);
	std::istringstream stream(text);
	cereal::JSONInputArchive ar(stream);
	ar(cereal::make_nvp("gameobject", gameObjData));

	return gameObjData;
}

void GameObjectData::Save(const String& filepath, const GameObjectData& data)
{
	const AssetHeader header = AssetRegistry::HeaderForSave(filepath, "GameObject");
	std::ostringstream stream;
	{
		cereal::JSONOutputArchive ar(stream);
		ar(cereal::make_nvp("meta", AssetHeaderNvp{ header }));
		ar(cereal::make_nvp("gameobject", data));
	}
	String text = stream.str();
	AddInlineResources(text, filepath);
	WriteFileText(filepath, text);
	AssetRegistry::NotifySaved(filepath);
}

String GameObjectData::ToText(const GameObjectData& data)
{
	std::ostringstream stream;
	{
		cereal::JSONOutputArchive ar(stream);
		ar(cereal::make_nvp("gameobject", data));
	}
	return stream.str();
}

GameObjectData GameObjectData::FromText(const String& text)
{
	GameObjectData gameObjData;
	std::istringstream stream(text);
	cereal::JSONInputArchive ar(stream);
	ar(cereal::make_nvp("gameobject", gameObjData));
	return gameObjData;
}

GameObjectBase::GameObjectBase(Scene& scene, const GameObjectData& data, GameObjectBindObjectFn bindObjFn, GameObjectStartFn startFn, GameObjectUpdateFn updateFn)
	: m_scene(scene)
	, m_name(data.name)
	, m_className(data.className)
	, m_asset(data.asset)
	, m_properties(data.properties)
	, m_folder(data.folder)
	, m_bindObjFn(bindObjFn)
	, m_startFn(startFn)
	, m_updateFn(updateFn)
{
	if (data.entity.GetId() == INVALID_ENTITY_ID)
		m_entity = EntityManager::CreateEntity();
	else
		m_entity = EntityManager::CreateEntityWithId(data.entity.GetId());

	AddComponents(data);
	m_scene.Add(this);
}

// The components the class declares and the ones its data has (an asset can add components the
// engine runs by itself: a light, a sound, a collider), in component order, holding the saved
// values: all there before the script's constructor runs. Initialize copies the values again
// afterwards, so saved values still win over what a constructor sets.
void GameObjectBase::AddComponents(const GameObjectData& data)
{
	List<const ComponentClassWrapper*> classes;
	auto add = [&classes](const ComponentClassWrapper* cls)
	{
		if (cls && cls->add && std::find(classes.begin(), classes.end(), cls) == classes.end())
			classes.emplace_back(cls);
	};
	if (GameObject::IsRegistered(m_className))
		for (const auto& name : GameObject::GetClassMetaData(m_className).components)
			add(Script::FindComponentClass(name));
	for (const auto& cmp : data.components)
		if (cmp)
			add(Script::FindComponentClass(cmp->GetTypeId()));
	std::stable_sort(classes.begin(), classes.end(), [](const ComponentClassWrapper* a, const ComponentClassWrapper* b)
		{
			const i32 oa = Script::ComponentOrder(a->name), ob = Script::ComponentOrder(b->name);
			return oa != ob ? oa < ob : a->name < b->name;
		});

	for (const auto* cls : classes)
	{
		ComponentBase* target = cls->add(m_entity);
		for (const auto& cmp : data.components)
			if (cmp && cmp->GetTypeId() == cls->typeId)
				target->Copy(*cmp);
	}
}

GameObjectBase::~GameObjectBase()
{
	m_scene.ForgetNet(this);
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
	return GameObject::ResolveProperty(m_className, m_asset, m_properties, name);
}

const GameObjectPropertyDecl* GameObjectBase::GetPropertyDecl(const String& name) const
{
	return GameObject::FindPropertyDecl(m_className, name);
}

namespace
{
	struct BoundsBuilder
	{
		bool empty = true;
		Box3 box;

		void Add(const Vec3& p)
		{
			if (empty)
			{
				box = Box3(p, p);
				empty = false;
				return;
			}
			box.min = Vec3(std::min(box.min.x, p.x), std::min(box.min.y, p.y), std::min(box.min.z, p.z));
			box.max = Vec3(std::max(box.max.x, p.x), std::max(box.max.y, p.y), std::max(box.max.z, p.z));
		}

		// The eight corners of a local box, through a column-major matrix.
		void AddBox(const Mat4& m, const Vec3& mn, const Vec3& mx)
		{
			for (i32 i = 0; i < 8; ++i)
			{
				const Vec3 p((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z);
				Add(Vec3(
					m.basis[0].x * p.x + m.basis[1].x * p.y + m.basis[2].x * p.z + m.basis[3].x,
					m.basis[0].y * p.x + m.basis[1].y * p.y + m.basis[2].y * p.z + m.basis[3].y,
					m.basis[0].z * p.x + m.basis[1].z * p.y + m.basis[2].z * p.z + m.basis[3].z));
			}
		}

		Box3 Result() const { return empty ? Box3() : box; }
	};

	bool LocalBounds(const List<Vec3>& vertices, Vec3& mn, Vec3& mx)
	{
		if (vertices.empty())
			return false;
		mn = mx = vertices[0];
		for (const auto& v : vertices)
		{
			mn = Vec3(std::min(mn.x, v.x), std::min(mn.y, v.y), std::min(mn.z, v.z));
			mx = Vec3(std::max(mx.x, v.x), std::max(mx.y, v.y), std::max(mx.z, v.z));
		}
		return true;
	}
}

void GameObjectBase::ComputeBounds(Box3& meshBounds, Box3& colliderBounds) const
{
	meshBounds = Box3();
	colliderBounds = Box3();
	if (!m_entity.IsValid() || !m_entity.HasComponent<Transform>())
		return;

	const auto& trx = m_entity.GetComponent<Transform>();
	const Mat4& world = trx.GetMatrix();

	// Meshes: same matrices as the renderer (world * mesh node matrix).
	if (m_entity.HasComponent<MeshFilter>())
	{
		BoundsBuilder b;
		for (const auto& mesh : m_entity.GetComponent<MeshFilter>().GetMeshes())
		{
			if (!mesh.IsValid())
				continue;
			const auto& data = mesh.GetData();
			Vec3 mn, mx;
			if (LocalBounds(data.GetVertices(), mn, mx))
				b.AddBox(world * data.GetMatrix(), mn, mx);
		}
		meshBounds = b.Result();
	}

	// Collider: same as physics, which uses the position and rotation but not the scale.
	Mat4 frame;
	Vec3 mn, mx;
	if (GetColliderBox(m_entity, frame, mn, mx))
	{
		BoundsBuilder b;
		b.AddBox(frame, mn, mx);
		colliderBounds = b.Result();
	}
}

bool GameObjectBase::GetColliderBox(Entity entity, Mat4& frame, Vec3& mn, Vec3& mx)
{
	if (!entity.IsValid() || !entity.HasComponent<Transform>() || !entity.HasComponent<Collider>())
		return false;

	const auto& coll = entity.GetComponent<Collider>();
	Vec3 pos, scl;
	Quat rot;
	Mat4::Decompose(entity.GetComponent<Transform>().GetMatrix(), pos, rot, scl);
	const Mat4 body = Mat4::TRS(pos, rot, Vec3(1, 1, 1));
	frame = body * Mat4::Translate(coll.GetCenter());

	Vec3 fitCenter, fitHalf;
	if (coll.IsFitToMesh() && (coll.GetShape() == ColliderShape::BOX || coll.GetShape() == ColliderShape::MESH)
		&& coll.ComputeFittedBox(scl, fitCenter, fitHalf))
	{
		// Fitted to the meshes: their box, scaled, in the body frame (its center included).
		frame = body;
		mn = fitCenter - fitHalf;
		mx = fitCenter + fitHalf;
		return true;
	}

	switch (coll.GetShape())
	{
	case ColliderShape::BOX:
		mn = coll.GetSize() * -1.0f;
		mx = coll.GetSize();
		return true;
	case ColliderShape::SPHERE:
	case ColliderShape::CAPSULE:
	{
		const f32 r = coll.GetRadius() + (coll.GetShape() == ColliderShape::CAPSULE ? coll.GetHeight() * 0.5f : 0.0f);
		mn = Vec3(-r, -r, -r);
		mx = Vec3(r, r, r);
		return true;
	}
	case ColliderShape::MESH:
		if (coll.GetMesh().IsValid())
		{
			// Physics reads mesh vertices Z-up and swaps them to Y-up, then applies the collider scale.
			Vec3 lo, hi;
			if (LocalBounds(coll.GetMesh().GetData().GetVertices(), lo, hi))
			{
				const Vec3 s = coll.GetScale();
				const Vec3 a(lo.x * s.x, lo.z * s.y, -hi.y * s.z);
				const Vec3 c(hi.x * s.x, hi.z * s.y, -lo.y * s.z);
				mn = Vec3(std::min(a.x, c.x), std::min(a.y, c.y), std::min(a.z, c.z));
				mx = Vec3(std::max(a.x, c.x), std::max(a.y, c.y), std::max(a.z, c.z));
				return true;
			}
		}
		return false;
	default:
		return false;
	}
}

bool GameObjectBase::HasVisibleMesh(Entity entity)
{
	if (!entity.IsValid() || !entity.HasComponent<MeshFilter>())
		return false;
	for (const auto& mesh : entity.GetComponent<MeshFilter>().GetMeshes())
		if (mesh.IsValid())
			return true;
	return false;
}

void GameObjectBase::Destroy()
{
	m_scene.Remove(this);
}

void GameObjectBase::SetNetId(u32 id)
{
	if (id == m_netId)
		return;
	auto it = m_scene.m_byNetId.find(m_netId);
	if (m_netId != 0 && it != m_scene.m_byNetId.end() && it->second == this)
		m_scene.m_byNetId.erase(it);
	m_netId = id;
	if (id != 0)
		m_scene.m_byNetId[id] = this;
}

void GameObjectBase::SetSyncTransform(bool sync)
{
	if (sync == m_syncTransform)
		return;
	m_syncTransform = sync;
	auto& synced = m_scene.m_synced;
	if (sync)
		synced.push_back(this);
	else
		synced.erase(std::remove(synced.begin(), synced.end(), this), synced.end());
}

GameObjectBase* Scene::FindByNetId(u32 id) const
{
	auto it = m_byNetId.find(id);
	return it == m_byNetId.end() ? nullptr : it->second;
}

void Scene::ForgetNet(GameObjectBase* gameObj)
{
	if (gameObj->m_netId != 0)
	{
		auto it = m_byNetId.find(gameObj->m_netId);
		if (it != m_byNetId.end() && it->second == gameObj)
			m_byNetId.erase(it);
	}
	if (gameObj->m_syncTransform)
		m_synced.erase(std::remove(m_synced.begin(), m_synced.end(), gameObj), m_synced.end());
}

void Scene::NumberNetObjects(const String& filename)
{
	m_byNetId.clear();
	static u32 s_loads = 0;
	m_loadSerial = ++s_loads;
	u32 hash = 2166136261u;
	for (char c : filename)
		hash = (hash ^ static_cast<u8>(c)) * 16777619u;
	u32 id = 0;
	for (GameObjectBase* obj : m_gameObjects)
	{
		obj->m_netId = ++id;
		m_byNetId[id] = obj;
	}
	hash = (hash ^ id) * 16777619u;
	m_netHash = static_cast<u16>(hash ^ (hash >> 16));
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
	g_assetCache.clear();

	g_currentScene.m_gameObjects.clear();
}

bool GameObject::IsRequiredComponent(const String& className, const String& component)
{
	if (!IsRegistered(className))
		return false;
	const auto& required = GetClassMetaData(className).components;
	return std::find(required.begin(), required.end(), component) != required.end();
}

bool GameObject::AddDeclaredComponents(GameObjectData& data)
{
	bool changed = false;
	if (IsRegistered(data.className))
	{
		for (const auto& name : GetClassMetaData(data.className).components)
		{
			const ComponentClassWrapper* cls = Script::FindComponentClass(name);
			if (!cls || !cls->make)
				continue;
			const bool has = std::any_of(data.components.begin(), data.components.end(),
				[cls](const std::shared_ptr<ComponentBase>& c) { return c && c->GetTypeId() == cls->typeId; });
			if (!has)
			{
				data.components.push_back(cls->make());
				changed = true;
			}
		}
	}

	auto order = [](const std::shared_ptr<ComponentBase>& c)
	{
		const ComponentClassWrapper* cls = c ? Script::FindComponentClass(c->GetTypeId()) : nullptr;
		return cls ? Script::ComponentOrder(cls->name) : 2000;
	};
	if (!std::is_sorted(data.components.begin(), data.components.end(), [&order](const auto& a, const auto& b) { return order(a) < order(b); }))
	{
		std::stable_sort(data.components.begin(), data.components.end(), [&order](const auto& a, const auto& b) { return order(a) < order(b); });
		changed = true;
	}
	return changed;
}

void GameObject::Register(const String& className, const GameObjectMetaData& metaData)
{
	if (g_gameObjectMetaDataMap.find(className) != g_gameObjectMetaDataMap.end())
		return;

	g_gameObjectClasses.emplace_back(className);
	g_gameObjectMetaDataMap.insert(std::make_pair(className, metaData));
	PlacedObjects::InvalidateAsset(""); // instances are compared with the declared components too

	GAUNTLET_LOGD("Registered GameObject class: {}", className);
}

const List<String>& GameObject::GetClasses()
{
	return g_gameObjectClasses;
}

const GameObjectMetaData& GameObject::GetClassMetaData(const String& className)
{
	auto it = g_gameObjectMetaDataMap.find(className);
	GAUNTLET_ASSERT(it != g_gameObjectMetaDataMap.end(), "GameObject class not registered!");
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

const GameObjectProperty* GameObject::ResolveProperty(const String& className, const String& asset, const List<GameObjectProperty>& own, const String& name)
{
	const auto* decl = FindPropertyDecl(className, name);
	if (!decl)
		return nullptr;

	for (const auto& prop : own)
		if (prop.name == name)
			return &prop;

	// Follow the chain of assets, guarding against one that names itself.
	String path = asset;
	for (i32 depth = 0; depth < 8 && !path.empty(); ++depth)
	{
		const auto* data = GetAssetData(path);
		if (!data || data->className != className)
			break;
		for (const auto& prop : data->properties)
			if (prop.name == name)
				return &prop;
		path = data->asset;
	}

	return &decl->defaultValue;
}

const GameObjectData* GameObject::GetAssetData(const String& filepath)
{
	auto it = g_assetCache.find(filepath);
	if (it != g_assetCache.end())
		return &it->second;

	try
	{
		if (!File::Exists(filepath))
			return nullptr;
		GameObjectData data = GameObjectData::Load(filepath);
		data.components.clear(); // only the class and the values are needed here
		return &g_assetCache.insert(std::make_pair(filepath, data)).first->second;
	}
	catch (std::exception& e)
	{
		GAUNTLET_LOGW("Failed to read gameobject asset {}: {}", filepath, e.what());
		return nullptr;
	}
}

void GameObject::InvalidateAsset(const String& filepath)
{
	g_assetCache.erase(filepath);
	PlacedObjects::InvalidateAsset(filepath);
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
	// An object from a .gameobject asset: its components start as copies of the asset's, and its
	// properties stay linked to the asset until set on the instance.
	GameObjectData gameObjData = GameObjectData::Load(filepath);
	gameObjData.entity = Entity::Invalid();
	gameObjData.asset = filepath;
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
	gameObj.ComputeBounds(gameObjData.bounds, gameObjData.colliderBounds);
	// Saving an object back over its own asset must not make the asset point at itself.
	gameObjData.asset = gameObj.GetAsset() == filepath ? GameObjectData::Load(filepath).asset : gameObj.GetAsset();

	const auto& cmpPtrs = gameObj.GetEntity().GetComponents();
	gameObjData.components.reserve(cmpPtrs.size());
	for (const auto cmpPtr : cmpPtrs)
	{
		gameObjData.components.emplace_back(cmpPtr, [](ComponentBase*) {});
	}

	// Resources made inline in the scene that this object uses now live in its asset, under the
	// same ids, so the scene's references to them still hold.
	const List<InlineResource> sceneResources = ResourceCache::GetInline(g_currentScenePath);
	if (!sceneResources.empty())
	{
		std::ostringstream stream;
		{
			cereal::JSONOutputArchive ar(stream);
			ar(cereal::make_nvp("gameobject", gameObjData));
		}
		const String text = stream.str();
		for (const InlineResource& res : sceneResources)
			if (text.find(res.id.ToString()) != String::npos)
				ResourceCache::SetContainer(res.handle, filepath);
	}

	GameObjectData::Save(filepath, gameObjData);
	InvalidateAsset(filepath);
}

GameObjectBase& GameObject::Find(Scene& scene, EntityId entityId)
{
	for (auto& gameObj : scene.m_gameObjects)
		if (gameObj->GetEntity().GetId() == entityId)
			return *gameObj;
	GAUNTLET_FAIL("No game object found for entity ID!");
	std::abort(); // GAUNTLET_FAIL compiles out in release; never return a dangling reference
}

GameObjectBase* GameObject::TryFind(Scene& scene, EntityId entityId)
{
	for (const auto* list : { &scene.m_gameObjects, &scene.m_pendingAdded, &scene.m_pendingRemoved })
		for (auto* gameObj : *list)
			if (gameObj && gameObj->GetEntity().GetId() == entityId)
				return gameObj;
	return nullptr;
}

GameObjectBase& GameObject::Duplicate(const GameObjectBase& gameObj)
{
	String name = gameObj.GetName();
	Entity entity = gameObj.GetEntity();

	auto& copy = GameObject::New(Scene::GetCurrent(), gameObj.GetClassName());
	copy.SetName(name);
	copy.SetAsset(gameObj.GetAsset());
	copy.m_properties = gameObj.GetProperties();
	copy.m_folder = gameObj.GetFolder();

	const auto& cmps = entity.GetComponents();
	const auto& copyCmps = copy.GetEntity().GetComponents();
	for (SizeType i = 0; i < cmps.size(); ++i)
	{
		copyCmps[i]->Copy(*cmps[i]);
	}
	return copy;
}

static HashMap<String, ScenePayloadHandler>& PayloadHandlers()
{
	static HashMap<String, ScenePayloadHandler> handlers;
	return handlers;
}

void Scene::RegisterPayload(const String& name, const ScenePayloadHandler& handler)
{
	PayloadHandlers()[name] = handler;
}

// Hands each registered system its payload from the scene just loaded.
static void LoadPayloads(const HashMap<String, List<u8>>& payloads)
{
	for (const auto& [name, handler] : PayloadHandlers())
	{
		if (!handler.load)
			continue;
		const auto it = payloads.find(name);
		handler.load(it != payloads.end() ? &it->second : nullptr);
	}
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

// Destroy every object of the current level. The EntityDestroyed receiver
// removes each one from m_gameObjects, so iterate copies.
static void DestroyAllObjects(Scene& scene, List<GameObjectBase*> objects, const List<GameObjectBase*>& pendingRemoved)
{
	objects.insert(objects.end(), pendingRemoved.begin(), pendingRemoved.end());
	for (auto* gameObj : objects)
	{
		Entity entity = gameObj->GetEntity();
		if (entity.IsValid())
			entity.Destroy();
	}
	Particles::Clear();
}

String Scene::SaveToString()
{
	std::ostringstream stream;
	Serial<Scene>::writeBounds = false;
	Serial<Scene>::writePayloads = false;
	try
	{
		cereal::JSONOutputArchive ar(stream);
		ar(cereal::make_nvp("scene", g_currentScene));
	}
	catch (cereal::Exception& e)
	{
		GAUNTLET_LOGW("Failed to save the scene to text: {}", e.what());
	}
	Serial<Scene>::writeBounds = true;
	Serial<Scene>::writePayloads = true;
	// Objects placed from assets as asset + overrides, and with the scene's inline resources,
	// so editing one is a scene change (undo, unsaved changes).
	String text = PlacedObjects::Compact(stream.str());
	AddInlineResources(text, g_currentScenePath);
	return text;
}

void Scene::LoadFromString(const String& text)
{
	DestroyAllObjects(g_currentScene, g_currentScene.m_gameObjects, g_currentScene.m_pendingRemoved);

	g_currentScene.m_gameObjects.clear();
	g_currentScene.m_pendingAdded.clear();
	g_currentScene.m_pendingRemoved.clear();
	try
	{
		ResourceOwnerScope owner("Scene " + g_currentScenePath);
		RestoreInlineResources(text, g_currentScenePath);
		std::istringstream stream(PlacedObjects::Expand(text));
		cereal::JSONInputArchive ar(stream);
		ar(cereal::make_nvp("scene", g_currentScene));
	}
	catch (cereal::Exception& e)
	{
		GAUNTLET_LOGW("Failed to load the scene from text: {}", e.what());
	}
}

bool Scene::ApplyPendingLoad()
{
	if (g_pendingScenePath.empty())
		return false;

	const String filename = g_pendingScenePath;
	g_pendingScenePath.clear();

	DestroyAllObjects(g_currentScene, g_currentScene.m_gameObjects, g_currentScene.m_pendingRemoved);
	Load(filename);
	return true;
}

const String& Scene::GetCurrentPath()
{
	return g_currentScenePath;
}

void Scene::Save(const String& filename)
{
	// Systems save what they built from the scene (the navigation mesh from its colliders), so
	// physics has to match it first, even when nothing has drawn or played it yet.
	if (!PayloadHandlers().empty())
		Dynamics::SyncWithScene();
	for (const auto& [name, handler] : PayloadHandlers())
	{
		if (!handler.save)
			continue;
		List<u8> bytes;
		if (handler.save(bytes))
			g_currentScene.m_payloads[name] = std::move(bytes);
		else
			g_currentScene.m_payloads.erase(name);
	}
	Save(g_currentScene, filename);
}

void Scene::Load(Scene& scene, const String& filename)
{
	if (!File::Exists(filename))
	{
		GAUNTLET_LOGW("Failed to load non-existent scene: {}", filename);
		scene.m_payloads.clear();
		LoadPayloads(scene.m_payloads);
		return;
	}

	scene.m_gameObjects.clear();
	scene.m_pendingAdded.clear();
	scene.m_pendingRemoved.clear();
	scene.m_payloads.clear();
	scene.m_byNetId.clear();
	scene.m_synced.clear();

	const auto start = std::chrono::steady_clock::now();
	try
	{
		ResourceOwnerScope owner("Scene " + filename);
		const String text = ReadFileText(filename);
		RestoreInlineResources(text, filename);
		// Objects placed from assets start from the assets as they are now.
		std::istringstream stream(PlacedObjects::Expand(text));
		cereal::JSONInputArchive ar(stream);
		ar(cereal::make_nvp("scene", scene));
	}
	catch (cereal::Exception& e)
	{
		GAUNTLET_LOGW("Failed to load scene ({}): {}", filename, e.what());
		LoadPayloads(scene.m_payloads);
		return;
	}
	LoadPayloads(scene.m_payloads);
	scene.NumberNetObjects(filename);
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
	GAUNTLET_LOGI("Loaded {}: {} objects in {:.0f} ms", filename, scene.m_gameObjects.size(), ms);
}

void Scene::Save(const Scene& scene, const String& filename)
{
	const AssetHeader header = AssetRegistry::HeaderForSave(filename, "Scene");
	try
	{
		std::ostringstream stream;
		{
			cereal::JSONOutputArchive ar(stream);
			ar(cereal::make_nvp("meta", AssetHeaderNvp{ header }));
			ar(cereal::make_nvp("scene", scene));
		}
		// Objects placed from assets keep only what they change (framework/placed_objects.hpp).
		String text = PlacedObjects::Compact(stream.str());
		AddInlineResources(text, filename);
		WriteFileText(filename, text);
	}
	catch (cereal::Exception& e)
	{
		GAUNTLET_LOGW("Failed to save scene ({}): {}", filename, e.what());
	}
	AssetRegistry::NotifySaved(filename);
}

void Scene::OnAssetMoved(const String& from, const String& to)
{
	if (g_currentScenePath == from)
		g_currentScenePath = to;
	g_assetCache.clear();
	PlacedObjects::InvalidateAsset("");
	for (GameObjectBase* gameObj : g_currentScene.m_gameObjects)
	{
		if (gameObj->GetAsset() == from)
			gameObj->SetAsset(to);
		for (GameObjectProperty prop : gameObj->GetProperties())
		{
			if (prop.text == from)
			{
				prop.text = to;
				gameObj->SetProperty(prop);
			}
		}
	}
}

Scene& Scene::GetCurrent()
{
	return g_currentScene;
}

void Scene::Update()
{
	PROFILE_SCOPE("GameObjects", ProfileCategory::SCRIPTS);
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