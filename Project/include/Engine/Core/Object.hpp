#pragma once

#include "Engine/Core/Type.hpp"
#include "Engine/Core/Guard.hpp"
#include "Engine/Containers/HashMap.hpp"

#include <utility>

using ObjectHandle = u64;

class ObjectRef
{
public:
	ObjectRef(TypeId typeId, ObjectHandle handle)
		: m_typeId(typeId)
		, m_handle(handle)
	{}

	virtual ~ObjectRef() {}

	inline TypeId GetTypeId() const { return m_typeId; }
	inline ObjectHandle GetHandle() const { return m_handle; }

private:
	template <typename T>
	friend class Object;

	static ObjectHandle GetNewHandle()
	{
		static ObjectHandle counter = 0;
		return ++counter;
	}

	template <typename T, typename... Args>
	static ObjectHandle New(Args&&... args)
	{
		ObjectHandle handle = GetNewHandle();
		auto ptr = new T(std::forward<Args>(args)...);
		
		auto& map = GetMap();
		map.Insert(handle, ptr);
		
		return handle;
	}
	
	template <typename T>
	static void Delete(ObjectHandle handle)
	{
		auto& map = GetMap();
		auto it = map.Find(handle);

		if (it != map.end() && it->value)
		{
			auto ptr = it->value;
			delete static_cast<T*>(ptr);
			
			map.Remove(it);
		}
	}
	
	static void* GetPtr(ObjectHandle handle)
	{
		auto& map = GetMap();
		return map[handle];
	}

	static HashMap<ObjectHandle, void*>& GetMap()
	{
		static HashMap<ObjectHandle, void*> map;
		return map;
	}

	TypeId m_typeId;
	ObjectHandle m_handle;
};

template <typename T>
class Object : public ObjectRef
{
public:
	template <typename... Args>
	Object(Args&&... args)
		: ObjectRef(
			Type<T>::Id(),
			ObjectRef::New<T, Args...>(std::forward<Args>(args)...))
	{}
	
	~Object()
	{
		ObjectRef::Delete<T>(m_handle);
	}

	// TODO: Implement rule of 5 properly

	// Move constructor
	Object(Object&& other)
		: ObjectRef(
			other.m_typeId,
			other.m_handle)
	{
	}

	// Copy constructor
	Object(const Object& other)
		: ObjectRef(
			other.m_typeId,
			other.m_handle)
	{
	}

	//Object(const ObjectRef& obj)
	//	: ObjectRef(obj.GetTypeId(), obj.GetHandle())
	//{
	//	ENGINE_ASSERT(obj.GetTypeId() == Type<T>::Id());
	//}
	
	// Move assignment operator
	Object& operator=(Object&& other)
	{
		return *this;
	}

	// Copy assignment operator
	Object& operator=(const Object& other)
	{
		return *this;
	}

	template <typename... Args>
	static Object<T> New(Args&&... args)
	{
		return Object(ObjectRef(Type<T>::Id(), ObjectRef::New<T, Args...>(std::forward<Args>(args)...)));
	}

	inline T* operator->() { return Get(); }
	inline T& operator*() { return *Get(); }

	inline const T* operator->() const { return Get(); }
	inline const T& operator*() const { return *Get(); }

private:
	inline T* Get() const { return static_cast<T*>(ObjectRef::GetPtr(m_handle)); }
};