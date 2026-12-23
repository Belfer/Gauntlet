#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>

#include <functional>

struct GameObjectData;
class GameObjectBase;
class GameObject;
class Scene;

using GameObjectBindClassFn = std::function<void()>;
using GameObjectConstructFn = std::function<bool(const GameObjectData&)>;

using GameObjectBindObjectFn = std::function<void()>;
using GameObjectStartFn = std::function<void()>;
using GameObjectUpdateFn = std::function<void()>;

// Editable values a script class declares with attributes on its getters:
//   #!property(type = "float", default = 3, min = 0, max = 10)
//   speed { property("speed") }
// Types: float, int, bool, string, color ("r, g, b, a"), vec3 ("x, y, z") and asset (a path; ext = "gameobject").
enum class GameObjectPropertyType : i32 { FLOAT, INT, BOOL, STRING, COLOR, VEC3, ASSET };

// A value: numbers live in `value`, strings and asset paths in `text`.
struct GameObjectProperty
{
	String name;
	Vec4 value = Vec4(0, 0, 0, 0);
	String text;
};

struct GameObjectPropertyDecl
{
	GameObjectPropertyType type = GameObjectPropertyType::FLOAT;
	GameObjectProperty defaultValue;
	f32 min = 0.0f;
	f32 max = 0.0f;			// min == max: no range
	String ext;				// asset type accepted by an asset property
	String tip;
};

// A method other machines can call (networking), declared with an attribute:
//   #!rpc(mode = "authority", reliability = "reliable", callLocal = true, channel = 0)
//   pickUp(item) { ... }
// mode: "authority" (only the object's authority may call it, the default) or "any".
// reliability: "reliable" (ordered, the default), "reliable_unordered" or "unreliable".
struct GameObjectRpcDecl
{
	enum class Mode : u8 { AUTHORITY, ANY };
	enum class Delivery : u8 { RELIABLE, RELIABLE_UNORDERED, UNRELIABLE };

	String signature;     // "pickUp(_)"; static ones start "static "
	Mode mode = Mode::AUTHORITY;
	Delivery delivery = Delivery::RELIABLE;
	bool callLocal = false;
	u8 channel = 0;       // 0..5
	// The host keeps its reliable calls to everyone for the scene, to send again to a client
	// that loads it late (Network::Replay).
	bool replay = false;
};

struct GameObjectMetaData
{
	GameObjectBindClassFn bindClassFn;
	GameObjectConstructFn constructFn;
	List<GameObjectPropertyDecl> properties;
	// Sorted by signature: an RPC's index is its place here, the same on every machine.
	List<GameObjectRpcDecl> rpcs;

	// Components the class declares on itself and its base classes, by name, in component order:
	//   #!components(Transform, MeshFilter, MeshRenderer)   every object of the class has them
	//   #!optional(Light)                                   the script uses one if its asset adds it
	// Declared components are added, with the object's saved values, before the constructor runs.
	List<String> components;
	List<String> optional;
};

struct GameObjectData
{
	String name;
	String className;
	Entity entity;
	List<std::shared_ptr<ComponentBase>> components;

	// The .gameobject asset this object was made from. Properties it doesn't set itself come
	// from there (and from the asset that one was made from), then from the script default.
	String asset;
	List<GameObjectProperty> properties;

	// The hierarchy folder the object is listed in, '/' between nested folders ("Level/Walls"),
	// empty at the top. Only for organising the editor's hierarchy; it doesn't move anything.
	String folder;

	// World-space boxes around the object's meshes and its collision shape, in metres.
	// Written when saving so tools (and people reading the file) can see where things are
	// and how much space they take; never read back. Both are all zero when there is none.
	Box3 bounds;
	Box3 colliderBounds;

	static GameObjectData Load(const String& filepath);
	static void Save(const String& filepath, const GameObjectData& data);
	// The object as the JSON it is saved as (without its header or built-in resources), to compare.
	static String ToText(const GameObjectData& data);
	// Reads what ToText wrote; throws if it doesn't parse.
	static GameObjectData FromText(const String& text);
};

class GameObjectBase
{
public:
	GameObjectBase(Scene& scene, const GameObjectData& data, GameObjectBindObjectFn bindObjFn, GameObjectStartFn startFn, GameObjectUpdateFn updateFn);
	~GameObjectBase();

	void Initialize(const GameObjectData& data);
	void Destroy();

	inline const String& GetClassName() const { return m_className; }

	inline const String& GetName() const { return m_name; }
	inline void SetName(const String& name) { m_name = name; }

	inline Entity GetEntity() const { return m_entity; }

	inline const String& GetAsset() const { return m_asset; }

	inline const String& GetFolder() const { return m_folder; }
	inline void SetFolder(const String& folder) { m_folder = folder; }
	inline void SetAsset(const String& path) { m_asset = path; }

	// Values set on this object itself (overrides).
	inline const List<GameObjectProperty>& GetProperties() const { return m_properties; }
	const GameObjectProperty* FindOwnProperty(const String& name) const;
	void SetProperty(const GameObjectProperty& prop);
	void ClearProperty(const String& name);

	// The value in effect: own value, then its .gameobject asset(s), then the script default.
	const GameObjectProperty* GetProperty(const String& name) const;
	const GameObjectPropertyDecl* GetPropertyDecl(const String& name) const;

	// Networking (see modules/network.hpp). The network id names the object on every machine:
	// a scene file's objects get 1, 2, 3... in file order when it loads; objects made during
	// play have 0 until the game gives them one the host reserved (Network.reserveId).
	inline u32 GetNetId() const { return m_netId; }
	void SetNetId(u32 id);
	// The machine whose word counts for the object (1: the host, the default).
	inline u32 GetAuthority() const { return m_authority; }
	inline void SetAuthority(u32 peer) { m_authority = peer; }
	// Its authority sends where it is to everyone else, who follow it.
	inline bool GetSyncTransform() const { return m_syncTransform; }
	void SetSyncTransform(bool sync);

	// Fills the world-space bounds written into saved files (see GameObjectData::bounds).
	void ComputeBounds(Box3& meshBounds, Box3& colliderBounds) const;

	// The collision shape as a box in its own frame (position and rotation, no scale, as physics
	// uses it): world = frame * local point in [mn, mx]. False when the entity has no collider.
	static bool GetColliderBox(Entity entity, Mat4& frame, Vec3& mn, Vec3& mx);

	// True when the entity has at least one mesh to draw (and so to click in the scene view).
	static bool HasVisibleMesh(Entity entity);

	inline void Bind() const
	{
		GAUNTLET_ASSERT(m_bindObjFn, "No bind function bound!");
		m_bindObjFn();
	}

	inline void Start()
	{
		GAUNTLET_ENSURE(m_started == false);
		m_started = true;

		GAUNTLET_ASSERT(m_startFn, "No start function bound!");
		try
		{
			m_startFn();
		}
		catch (std::exception& e)
		{
		}
	}

	inline void Update() const
	{
		GAUNTLET_ASSERT(m_updateFn, "No update function bound!");
		m_updateFn();
	}

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;

	friend class GameObject;
	friend class Scene;

	void AddComponents(const GameObjectData& data);

	bool m_started = false;
	u32 m_netId = 0;
	u32 m_authority = 1;
	bool m_syncTransform = false;

	Scene& m_scene;
	Entity m_entity;

	String m_name;
	String m_className;
	String m_asset;
	List<GameObjectProperty> m_properties;
	String m_folder;
	GameObjectBindObjectFn m_bindObjFn;
	GameObjectStartFn m_startFn;
	GameObjectUpdateFn m_updateFn;
};

// Wrapper around script object
class GameObject
{
public:
	// TODO: Split these static function into a GameObjectManager?
	static void Initialize();
	static void Shutdown();

	static void Register(const String& className, const GameObjectMetaData& metaData);
	static const List<String>& GetClasses();
	static const GameObjectMetaData& GetClassMetaData(const String& className);
	static bool IsRegistered(const String& className);
	static const GameObjectPropertyDecl* FindPropertyDecl(const String& className, const String& name);

	// Whether the class declares the component (#!components), so no asset or object can do without it.
	static bool IsRequiredComponent(const String& className, const String& component);
	// Gives [data] a default component for each one its class declares and it lacks, and puts its
	// components in component order. Returns whether it changed.
	static bool AddDeclaredComponents(GameObjectData& data);

	// Resolves a property through a chain of .gameobject assets (own values, then its asset, ...).
	static const GameObjectProperty* ResolveProperty(const String& className, const String& asset, const List<GameObjectProperty>& own, const String& name);

	// .gameobject assets are cached for property lookups; drop the cache after editing one.
	static const GameObjectData* GetAssetData(const String& filepath);
	static void InvalidateAsset(const String& filepath);

	static GameObjectBase& New(Scene& scene, const String& className);
	static GameObjectBase& NewFromData(Scene& scene, const GameObjectData& data);

	static GameObjectBase& Load(Scene& scene, const String& filepath);
	static void Save(const GameObjectBase& gameObj, const String& filepath);

	static GameObjectBase& Find(Scene& scene, EntityId entityId);
	// The object of an entity, including one added or removed this frame; null if none.
	static GameObjectBase* TryFind(Scene& scene, EntityId entityId);
	static GameObjectBase& Duplicate(const GameObjectBase& gameObj);
};

// Data a system keeps in the scene file beside the objects, such as a baked navigation mesh
// or light probes. Each kind is a named payload that the system registering it writes when the
// scene is saved and reads when it's loaded; a payload no running system knows is kept as it
// is, so saving doesn't lose it.
struct ScenePayloadHandler
{
	// Fills the payload's bytes when the current scene is saved to its file; false for none.
	std::function<bool(List<u8>& bytes)> save;
	// Called after a scene file's objects are loaded, with its payload, or null without one.
	std::function<void(const List<u8>* bytes)> load;
};

class Scene
{
public:
	static void RegisterPayload(const String& name, const ScenePayloadHandler& handler);

	// TODO: Split these static function into a SceneManager?
	static void Create(const String& filename);
	static void Load(const String& filename);
	static void Save(const String& filename);

	static Scene& GetCurrent();

	// An asset was moved in the editor: the open scene's path, and the objects' links to their
	// .gameobject asset and asset properties, follow it.
	static void OnAssetMoved(const String& from, const String& to);

	// Level changes requested from gameplay code (e.g. a script walking through a door)
	// can't happen mid-update, so they are queued and applied between frames.
	static void RequestLoad(const String& filename);
	static bool ApplyPendingLoad();
	static const String& GetCurrentPath();

	// The current scene as text, and back: the editor's undo history keeps these.
	static String SaveToString();
	static void LoadFromString(const String& text);

	void Update();

private:
	static void Load(Scene& scene, const String& filename);
	static void Save(const Scene& scene, const String& filename);

public:
	inline const List<GameObjectBase*>& GetGameObjects() const { return m_gameObjects; }

	// Networking: the object with a network id, or null; the objects whose transform is synced;
	// and a hash of the loaded scene file (its path and object count), so machines can tell
	// whether they have the same one.
	GameObjectBase* FindByNetId(u32 id) const;
	inline const List<GameObjectBase*>& GetSyncedObjects() const { return m_synced; }
	inline u16 GetNetHash() const { return m_netHash; }
	// Counts scene loads, so what was kept for one load (Network::Replay) isn't sent for the next,
	// even of the same file.
	inline u32 GetLoadSerial() const { return m_loadSerial; }

	// Hierarchy folders that hold no objects (those with objects come from the objects' paths),
	// kept so an empty folder survives saving.
	inline List<String>& GetEmptyFolders() { return m_emptyFolders; }

private:
	inline void Add(GameObjectBase* gameObj)
	{
		m_pendingAdded.emplace_back(gameObj);
		m_gameObjects.emplace_back(gameObj);
	}

	inline void Remove(GameObjectBase* gameObj)
	{
		auto it = std::find_if(m_gameObjects.begin(), m_gameObjects.end(),
			[gameObj](const GameObjectBase* i)
			{
				return i->GetEntity() == gameObj->GetEntity();
			});

		// Destroying twice (e.g. a hit and a timeout in the same frame) is a no-op.
		if (it == m_gameObjects.end())
			return;

		m_gameObjects.erase(it);
		m_pendingRemoved.emplace_back(gameObj);
		ForgetNet(gameObj);
	}

	void ForgetNet(GameObjectBase* gameObj);
	void NumberNetObjects(const String& filename);

private:
	friend class GameObject;
	friend class GameObjectBase;
	friend class GameObjectReceiver;

	template <typename T>
	friend class Serial;

	List<GameObjectBase*> m_pendingAdded;
	List<GameObjectBase*> m_pendingRemoved;
	List<GameObjectBase*> m_gameObjects;
	List<String> m_emptyFolders;
	HashMap<String, List<u8>> m_payloads;
	HashMap<u32, GameObjectBase*> m_byNetId;
	List<GameObjectBase*> m_synced;
	u16 m_netHash = 0;
	u32 m_loadSerial = 0;
};