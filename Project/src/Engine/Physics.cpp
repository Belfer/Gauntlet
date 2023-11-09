#include "Engine/Physics.hpp"
#include "Engine/Log.hpp"

#include "Engine/Containers/List.hpp"
#include "Engine/Containers/HashMap.hpp"

using namespace Engine;

struct Obj
{
	int value;
};

void Physics::Initialize()
{
	List<int> list;
	list.Add(0);
	list.Add(1);
	for (auto i : list)
	{
		Log::Info("value: {}", i);
	}

	//Log::Info("Alloc size: {}", Memory::AllocatedSize(list.Data()));

	HashMap<std::size_t, Obj> map;
	map.Insert(2993814777,	Obj{ 0 });
	map.Insert(2981729547,	Obj{ 1 });
	map.Insert(63744526,	Obj{ 2 });
	map.Insert(760714087,	Obj{ 3 });
	map.Insert(124537607,	Obj{ 4 });
	map.Insert(1191772152,	Obj{ 5 });
	map.Insert(1040320451,	Obj{ 6 });
	map.Insert(2134273110,	Obj{ 7 });
	map.Insert(1060893808,	Obj{ 8 });
	map.Insert(2279658525,	Obj{ 9 });

	Log::Info("Contains: {}", map.Contains(2993814777));
	Log::Info("Contains: {}", map.Contains(123));

	auto& v = map.Get(2993814777);
	v.value = 10;
	Log::Info("Contains: {}", map.Get(2993814777).value);
}

void Physics::Shutdown()
{
}