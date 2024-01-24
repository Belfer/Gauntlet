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
	Bar(int i) : a(i) {}
	int a;
};

void DummyModule::Initialize()
{
	Log::Info("DummyModule Initialized");

	auto fooObj = Object<Foo>();
	auto& foo = *fooObj;

	auto barObj = Object<Bar>(0);
	auto& bar = *barObj;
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