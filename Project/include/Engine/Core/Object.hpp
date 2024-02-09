#pragma once

#include "Engine/Core/Type.hpp"
#include "Engine/Core/Guard.hpp"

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

	template <typename T, typename... Args>
	static ObjectHandle New(Args&&... args)
	{
		ObjectHandle handle = NewObj(Type<T>::Id(), sizeof(T), alignof(T));
		auto ptr = new (GetObj(handle)) T(std::forward<Args>(args)...);
		
		return handle;
	}
	
	template <typename T>
	static void Delete(ObjectHandle handle)
	{
		auto ptr = Get<T>(handle);

		if (ptr != nullptr)
			delete ptr;

		DeleteObj(handle);
	}

	template <typename T>
	static T* Get(ObjectHandle handle)
	{
		return static_cast<T*>(GetObj(handle));
	}
	
	static ObjectHandle NewObj(TypeId typeId, SizeType size, SizeType align);
	static void DeleteObj(ObjectHandle handle);
	static void* GetObj(ObjectHandle handle);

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

	Object(const ObjectRef& other)
		: ObjectRef(obj.GetTypeId(), obj.GetHandle())
	{
		ENGINE_ASSERT(obj.GetTypeId() == Type<T>::Id());
	}
	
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

	inline T* operator->() { return ObjectRef::Get<T>(m_handle); }
	inline T& operator*() { return *ObjectRef::Get<T>(m_handle); }

	inline const T* operator->() const { return ObjectRef::Get<T>(m_handle); }
	inline const T& operator*() const { return *ObjectRef::Get<T>(m_handle); }

	inline T* Ptr() { return ObjectRef::Get<T>(m_handle); }
	inline const T* Ptr() const { return ObjectRef::Get<T>(m_handle); }
};