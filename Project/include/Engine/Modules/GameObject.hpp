#pragma once

#include "Engine/Core/Math.hpp"
#include "Engine/Core/Ecs.hpp"
#include "Engine/Core/Serial.hpp"
#include "Engine/Containers/String.hpp"
#include "Engine/Containers/List.hpp"

#include <functional>

class GameObjectBase
{
public:
	using StartCallback = std::function<void()>;
	using UpdateCallback = std::function<void()>;

	GameObjectBase(const String& className, Entity entity,
		StartCallback startFn, UpdateCallback updateFn);

	inline const String& GetClassName() const { return m_className; }
	inline Entity GetEntity() const { return m_entity; }

	inline void Start()
	{
		ENGINE_ASSERT(m_startFn, "Start callback is null!");
		m_startFn();

		m_started = true;
	}

	inline void Update()
	{
		if (!m_started)
			Start();

		ENGINE_ASSERT(m_updateFn, "Update callback is null!");
		m_updateFn();
	}

private:
	String m_className;
	Entity m_entity;

	bool m_started = false;
	StartCallback m_startFn;
	UpdateCallback m_updateFn;
};

class GameObject
{
public:
	using ConstructCallback = std::function<GameObjectBase*()>;

	static void Initialize();
	static void Shutdown();

	static void Register(const String& className, ConstructCallback construct);
	static const List<String>& GetClasses();

	static GameObjectBase* New(const String& name);

	static const List<GameObjectBase*>& GetGameObjects();
};

class Scene
{
public:
	static void Load(const String& filename);
	static void Save(const String& filename);

	static void Update();
};