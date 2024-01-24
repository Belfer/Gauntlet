#pragma once

#include "Engine/Core/Type.hpp"
#include "Engine/Core/Guard.hpp"
#include "Engine/Containers/HashMap.hpp"

#include <utility>

using ObjectHandle = u64;

template <typename T>
class Object;

class IObject
{
public:
	inline TypeId GetTypeId() const { return m_typeId; }
	inline ObjectHandle GetHandle() const { return m_handle; }

	//template <typename T>
	//inline Object<T> As() const { return Object<T>(*this); }

protected:
	IObject(TypeId typeId, ObjectHandle handle)
		: m_typeId(typeId)
		, m_handle(handle)
	{}

	TypeId m_typeId;
	ObjectHandle m_handle;

private:
	template <typename T>
	friend class Object;

	template <typename T, typename... Args>
	static ObjectHandle New(Args&&... args)
	{
		static ObjectHandle counter = 1;

		auto& map = GetMap();
		
		ObjectHandle handle = counter++;
		T* obj = new T(std::forward<Args>(args)...);
		map.Insert(handle, obj);
		
		return handle;
	}

	template <typename T>
	static void Delete(ObjectHandle handle)
	{

	}

	static void* Get(ObjectHandle handle)
	{
		auto& map = GetMap();
		return map[handle];
	}

	static HashMap<ObjectHandle, void*>& GetMap()
	{
		static HashMap<ObjectHandle, void*> map;
		return map;
	}
};

template <typename T>
class Object : public IObject
{
public:
	template <typename... Args>
	Object(Args&&... args)
		: IObject(Type<T>::Id(), IObject::New<T, Args...>(std::forward<Args>(args)...))
	{}

	Object(const IObject& obj)
		: IObject(obj.GetTypeId(), obj.GetHandle())
	{
		ENGINE_ASSERT(obj.GetTypeId() == Type<T>::Id());
	}

	~Object() { IObject::Delete<T>(m_handle); }

	inline T* operator->() const { return Get(); }
	inline T& operator*() const { return *Get(); }

	//inline const T* operator->() const { return Get(); }
	//inline const T& operator*() const { return *Get(); }

private:
	inline T* Get() const { return static_cast<T*>(IObject::Get(m_handle)); }

	ObjectHandle m_handle = 0;
};