#pragma once

#include "Engine/Core/Math.hpp"
#include "Engine/Core/Ecs.hpp"
#include "Engine/Core/Serial.hpp"
#include "Engine/Containers/String.hpp"
#include "Engine/Containers/List.hpp"

#include <functional>

class GameObject
{
public:
	using ConstructorCallback = std::function<void()>;
	using StartCallback = std::function<void()>;
	using UpdateCallback = std::function<void()>;

public:
	static void Initialize();
	static void Shutdown();

	static void Register(const String& name, ConstructorCallback constructor);
	static const List<String>& GetClasses();

	static void New(const String& name);

public:
	GameObject()
		: m_className("Invalid")
		, m_entity(Entity::Invalid())
		, m_start(nullptr)
		, m_update(nullptr)
	{}

	GameObject(const String& className, Entity entity, StartCallback start, UpdateCallback update)
		: m_className(className)
		, m_entity(entity)
		, m_start(start)
		, m_update(update)
	{}

	inline Entity GetEntity() const { return m_entity; }

	inline void Start() const
	{
		ENGINE_ASSERT(m_start, "Start callback is null!");
		m_start();
	}

	inline void Update() const
	{
		ENGINE_ASSERT(m_update, "Update callback is null!");
		m_update();
	}

private:
	friend class Serial<GameObject>;
	friend class Scene;

	String m_className;

	Entity m_entity;
	StartCallback m_start;
	UpdateCallback m_update;
};

class Scene
{
public:
	static void Load(const String& filename);
	static void Save(const String& filename);

	static void Add(const GameObject& gameObject);
	static void Remove(const GameObject& gameObject);

	static const List<GameObject>& GetGameObjects();

	static void Update();
};