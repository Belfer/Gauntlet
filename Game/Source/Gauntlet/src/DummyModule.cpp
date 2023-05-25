#include "DummyModule.hpp"

#include "Engine/Log.hpp"
#include "Engine/Script.hpp"

using namespace Engine;
using namespace Gauntlet;

class TestCpp
{
public:
	static void Test()
	{
		Log::Info("Test");
	}
};

void DummyModule::Initialize()
{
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