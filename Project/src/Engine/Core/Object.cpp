#include "Engine/Core/Object.hpp"

#include "Engine/Containers/List.hpp"
#include "Engine/Containers/HashMap.hpp"

// See: http://bitsquid.blogspot.com/2011/09/managing-decoupling-part-4-id-lookup.html

struct ObjectInfo
{
	void* pStorage = nullptr;
	SizeType refCount = 0;
	TypeId typeId = INVALID_TYPEID;
};

static HashMap<ObjectHandle, ObjectInfo> s_objects;

ObjectHandle ObjectRef::NewObj(TypeId typeId, SizeType size, SizeType align)
{
	static ObjectHandle s_handleCounter = 0;

	void* ptr = Memory::DefaultAllocator().Allocate(size, align);
	auto handle = ++s_handleCounter;

	ObjectInfo info;
	info.pStorage = ptr;
	info.refCount = 1;
	info.typeId = typeId;

	s_objects.Insert(handle, info);
	//s_objects.Add(info);

	return handle;
}

void ObjectRef::DeleteObj(ObjectHandle handle)
{
	auto it = s_objects.Find(handle);
	ENGINE_ASSERT(it != s_objects.end());
	s_objects.Remove(it);
	
	//s_objects.Remove(handle);
}

void* ObjectRef::GetObj(ObjectHandle handle)
{
	auto it = s_objects.Find(handle);
	ENGINE_ASSERT(it != s_objects.end());
	return it->value.pStorage;
	
	//return s_objects[handle].pStorage;
}

SizeType& ObjectRef::GetObjRefCount(ObjectHandle handle)
{
	auto it = s_objects.Find(handle);
	ENGINE_ASSERT(it != s_objects.end());
	return it->value.refCount;
}

const TypeId ObjectRef::GetObjTypeId(ObjectHandle handle)
{
	auto it = s_objects.Find(handle);
	ENGINE_ASSERT(it != s_objects.end());
	return it->value.typeId;
}