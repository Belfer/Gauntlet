#include "Engine/Core/Object.hpp"

#include "Engine/Containers/List.hpp"

// See: http://bitsquid.blogspot.com/2011/09/managing-decoupling-part-4-id-lookup.html

struct ObjectInfo
{
	void* pStorage = nullptr;
	TypeId typeId = INVALID_TYPEID;
};

static List<ObjectInfo> s_objects;

ObjectHandle ObjectRef::NewObj(TypeId typeId, SizeType size, SizeType align)
{
	static ObjectHandle s_handleCounter = 0;

	void* ptr = Memory::DefaultAllocator().Allocate(size, align);
	auto handle = ++s_handleCounter;

	ObjectInfo info;
	info.pStorage = ptr;
	info.typeId = typeId;

	s_objects.Add(info);

	return handle;
}

void ObjectRef::DeleteObj(ObjectHandle handle)
{
	//auto it = s_objects.Find(handle);
	//ENGINE_ASSERT(it != s_objects.end());
	//s_objects.Remove(it);
	
	s_objects.Remove(handle);
}

void* ObjectRef::GetObj(ObjectHandle handle)
{
	//auto it = s_objects.Find(handle);
	//ENGINE_ASSERT(it != s_objects.end());
	//return it->value;
	
	return s_objects[handle].pStorage;
}