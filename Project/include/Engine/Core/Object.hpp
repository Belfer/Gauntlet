#pragma once

#include "Engine/Core/Type.hpp"
#include "Engine/Core/Guard.hpp"

#include <utility>

// Goal for ObjectRef and Object<T> is to serve as complete wrappers for pointers and types.
// They are similar to what smart pointers provide with the addition of an indirection layer between
// the pointer (where the memory resides) and an abstract interface (ObjectRef) which can be passed around without a type.
// Both these classes are ref counted and will free the memory once all references are deleted.

// Points for improvements:
// - Unit testing.
// - Optimizations (see: http://bitsquid.blogspot.com/2011/09/managing-decoupling-part-4-id-lookup.html).
// - Integration with memory allocators (to control where memory resides).
// - Unique ownership (akin to unique_ptr)

using ObjectHandle = u64;
constexpr ObjectHandle INVALID_OBJECT_HANDLE = 0;

template <typename T>
class Object;

class ObjectRef
{
public:
	static ObjectRef Invalid() { return ObjectRef(INVALID_OBJECT_HANDLE); }

	explicit ObjectRef(ObjectHandle handle)
		: m_handle(handle)
	{}

	virtual ~ObjectRef() {}

	// Move constructor
	ObjectRef(ObjectRef&& other) noexcept
		: m_handle(other.m_handle)
	{
		other.m_handle = INVALID_OBJECT_HANDLE;
	}

	// Copy constructor
	ObjectRef(const ObjectRef& other)
		: m_handle(other.m_handle)
	{
		if (m_handle != INVALID_OBJECT_HANDLE)
		{
			GetObjRefCount(m_handle)++;
		}
	}

	// Move assignment operator
	ObjectRef& operator=(ObjectRef&& other) noexcept
	{
		m_handle = other.m_handle;
		other.m_handle = INVALID_OBJECT_HANDLE;
		return *this;
	}

	// Copy assignment operator
	ObjectRef& operator=(const ObjectRef& other)
	{
		if (m_handle != INVALID_OBJECT_HANDLE)
		{
			GetObjRefCount(m_handle)--;
		}

		if (m_handle != other.m_handle)
		{
			m_handle = other.m_handle;
			GetObjRefCount(m_handle)++;
		}
		
		return *this;
	}

	inline const ObjectHandle GetHandle() const { return m_handle; }
	inline const TypeId GetTypeId() const { return GetObjTypeId(m_handle); }

	template <typename T>
	inline bool Is() const;

	template <typename T>
	inline Object<T> As() const;

private:
	template <typename T>
	friend class Object;

	template <typename T, typename... Args>
	static ObjectHandle New(Args&&... args);
	
	template <typename T>
	static void Delete(ObjectHandle handle);

	template <typename T>
	static T* Get(ObjectHandle handle);
	
	static ObjectHandle NewObj(TypeId typeId, SizeType size, SizeType align);
	static void DeleteObj(ObjectHandle handle);
	static void* GetObj(ObjectHandle handle);

	static SizeType& GetObjRefCount(ObjectHandle handle);
	static const TypeId GetObjTypeId(ObjectHandle handle);

private:
	ObjectHandle m_handle;
};

template <typename T>
class Object : public ObjectRef
{
public:
	template <typename... Args>
	explicit Object(Args&&... args)
		: ObjectRef(New<T, Args...>(std::forward<Args>(args)...))
	{}

	~Object()
	{
		if (m_handle != INVALID_OBJECT_HANDLE)
		{
			auto refCount = --GetObjRefCount(m_handle);
			if (refCount == 0)
			{
				Delete<T>(m_handle);
			}
		}
	}

	Object(ObjectRef&& other) noexcept : ObjectRef(other) {}
	Object(const ObjectRef& other) : ObjectRef(other) {}

	Object(Object&& other) = default;
	Object(const Object& other) = default;
	
	Object& operator=(Object&& other) = default;
	Object& operator=(const Object& other) = default;

	inline T* operator->() { return Get<T>(m_handle); }
	inline T& operator*() { return *Get<T>(m_handle); }

	inline const T* operator->() const { return Get<T>(m_handle); }
	inline const T& operator*() const { return *Get<T>(m_handle); }

	inline T* Ptr() { return Get<T>(m_handle); }
	inline const T* Ptr() const { return Get<T>(m_handle); }
};

template <typename T>
inline bool ObjectRef::Is() const
{
	if (m_handle == INVALID_OBJECT_HANDLE)
		return false;

	return GetTypeId() == Type<T>::Id();
}

template <typename T>
inline Object<T> ObjectRef::As() const
{
	return Object<T>(*this);
}

template <typename T, typename... Args>
ObjectHandle ObjectRef::New(Args&&... args)
{
	ObjectHandle handle = NewObj(Type<T>::Id(), sizeof(T), alignof(T));
	auto ptr = new (GetObj(handle)) T(std::forward<Args>(args)...);

	return handle;
}

template <typename T>
void ObjectRef::Delete(ObjectHandle handle)
{
	auto ptr = Get<T>(handle);

	if (ptr != nullptr)
		delete ptr;

	DeleteObj(handle);
}

template <typename T>
T* ObjectRef::Get(ObjectHandle handle)
{
	return static_cast<T*>(GetObj(handle));
}