#pragma once

#include <bx/engine/core/math.hpp>
#include <bx/engine/core/ecs.hpp>
#include <bx/engine/containers/string.hpp>
#include <bx/engine/containers/list.hpp>
#include <bx/engine/containers/hash_map.hpp>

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

struct GameObjectMetaData
{
	GameObjectBindClassFn bindClassFn;
	GameObjectConstructFn constructFn;
	List<GameObjectPropertyDecl> properties;
};

struct GameObjectData
{
	String name;
	String className;
	Entity entity;
	List<std::shared_ptr<ComponentBase>> components;

	// The .gameobject asset this object was made from. Properties it doesn't set itself
	// come from there (and from that asset's own blueprint), then from the script default.
	String blueprint;
	List<GameObjectProperty> properties;

	static GameObjectData Load(const String& filepath);
	static void Save(const String& filepath, const GameObjectData& data);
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

	inline const String& GetBlueprint() const { return m_blueprint; }
	inline void SetBlueprint(const String& path) { m_blueprint = path; }

	// Values set on this object itself (overrides).
	inline const List<GameObjectProperty>& GetProperties() const { return m_properties; }
	const GameObjectProperty* FindOwnProperty(const String& name) const;
	void SetProperty(const GameObjectProperty& prop);
	void ClearProperty(const String& name);

	// The value in effect: own value, then the blueprint chain, then the script default.
	const GameObjectProperty* GetProperty(const String& name) const;
	const GameObjectPropertyDecl* GetPropertyDecl(const String& name) const;

	inline void Bind() const
	{
		BX_ASSERT(m_bindObjFn, "No bind function bound!");
		m_bindObjFn();
	}

	inline void Start()
	{
		BX_ENSURE(m_started == false);
		m_started = true;

		BX_ASSERT(m_startFn, "No start function bound!");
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
		BX_ASSERT(m_updateFn, "No update function bound!");
		m_updateFn();
	}

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;

	friend class GameObject;

	bool m_started = false;

	Scene& m_scene;
	Entity m_entity;

	String m_name;
	String m_className;
	String m_blueprint;
	List<GameObjectProperty> m_properties;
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

	// Resolves a property through a blueprint chain (own values, then its blueprint, ...).
	static const GameObjectProperty* ResolveProperty(const String& className, const String& blueprint, const List<GameObjectProperty>& own, const String& name);

	// .gameobject assets are cached for property lookups; drop the cache after editing one.
	static const GameObjectData* GetBlueprintData(const String& filepath);
	static void InvalidateBlueprint(const String& filepath);

	static GameObjectBase& New(Scene& scene, const String& className);
	static GameObjectBase& NewFromData(Scene& scene, const GameObjectData& data);

	static GameObjectBase& Load(Scene& scene, const String& filepath);
	static void Save(const GameObjectBase& gameObj, const String& filepath);

	static GameObjectBase& Find(Scene& scene, EntityId entityId);
	static GameObjectBase& Duplicate(const GameObjectBase& gameObj);
};

class Scene
{
public:
	// TODO: Split these static function into a SceneManager?
	static void Create(const String& filename);
	static void Load(const String& filename);
	static void Save(const String& filename);

	static Scene& GetCurrent();

	// Level changes requested from gameplay code (e.g. a script walking through a door)
	// can't happen mid-update, so they are queued and applied between frames.
	static void RequestLoad(const String& filename);
	static bool ApplyPendingLoad();
	static const String& GetCurrentPath();

	void Update();

private:
	static void Load(Scene& scene, const String& filename);
	static void Save(const Scene& scene, const String& filename);

public:
	inline const List<GameObjectBase*>& GetGameObjects() const { return m_gameObjects; }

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
	}

private:
	friend class GameObject;
	friend class GameObjectBase;
	friend class GameObjectReceiver;

	template <typename T>
	friend class Serial;

	List<GameObjectBase*> m_pendingAdded;
	List<GameObjectBase*> m_pendingRemoved;
	List<GameObjectBase*> m_gameObjects;
};