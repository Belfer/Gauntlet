#include "DummyModule.hpp"

#include "Engine/Log.hpp"
#include "Engine/Script.hpp"

#include "Engine/Window.hpp"
#include "Engine/Graphics.hpp"

using namespace Engine;
using namespace Gauntlet;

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
		Log::Info("Test");

		Log::Info(TypeInfo<Example>::Info());
		Log::Info(TypeName_Example);
	}
};

void DummyModule::Initialize()
{
	Log::Info("Client Initialized");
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