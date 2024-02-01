#include "DummyModule.hpp"

#include "Engine/Core/Log.hpp"

#include "Engine/Modules/Window.hpp"
#include "Engine/Modules/Graphics.hpp"
#include "Engine/Modules/Script.hpp"

#include "Engine/Core/Object.hpp"

CLASS(Example) : std::string
{
	DEFINE(Example)
public:
	static void Test() {}
};

class TestCpp
{
public:
	static void Test()
	{
		//Log::Info("Test");
		//Log::Info(TypeInfo<Example>::Info());
		//Log::Info(TypeName_Example);
	}
};

struct Foo
{
};

struct Bar
{
	Bar(int i, int j) : a(i), b(j) {}
	int a;
	int b;
};

void DummyModule::Initialize()
{
	Log::Info("DummyModule Initialized");

	ObjectRef obj(Type<Bar>::Id(), 0);

	//auto fooObj = Object<Bar>(obj);
	//auto& foo = *fooObj;

	auto bar = Object<Bar>(10, 20);
	//auto& bar = *barObj;

	Log::Info("A: {}", bar->a);
}

void DummyModule::BindApi()
{
	Script::BeginModule("testcpp");
	{
		Script::BeginClass("TestCpp");
		{
			Script::BindFunction<decltype(&TestCpp::Test), &TestCpp::Test>(true, "test()");
		}
		Script::EndClass();
	}
	Script::EndModule();
}

void DummyModule::Reload()
{
}

void DummyModule::Shutdown()
{
}