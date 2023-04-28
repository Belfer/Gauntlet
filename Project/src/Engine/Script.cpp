#include "Engine/Script.hpp"
#include "Engine/Time.hpp"
#include "Engine/File.hpp"

#include <wren.hpp>
#include <cstdio>
#include <cstring>
#include <unordered_map>

extern "C" {
#include "wren_opt_meta.h"
#include "wren_opt_random.h"
}

#include "engine.wren"
#include "audio.wren"
#include "graphics.wren"
#include "physics.wren"

using namespace Engine;

static WrenVM* s_vm;
static WrenHandle* s_gameClass = nullptr;
static WrenHandle* s_configMethod = nullptr;
static WrenHandle* s_initMethod = nullptr;
static WrenHandle* s_updateMethod = nullptr;
static WrenHandle* s_renderMethod = nullptr;

static bool s_initialized = false;
static bool s_error = false;

static std::unordered_map<std::size_t, WrenForeignMethodFn> s_foreignMethods;

static std::size_t GetMethodKey(const char* moduleName, const char* className, bool isStatic, const char* signature)
{
	static std::hash<std::string> s_strHash;
	return s_strHash(moduleName)
		^ s_strHash(className)
		^ s_strHash(isStatic ? "s" : "")
		^ s_strHash(signature);
}

void Script::RegisterFunction(const char* moduleName, const char* className, bool isStatic, const char* signature, WrenForeignMethodFn func)
{
	const std::size_t hash = GetMethodKey(moduleName, className, isStatic, signature);
	s_foreignMethods.insert(std::make_pair(hash, func));
}

static WrenForeignMethodFn WrenBindForeignMethod(WrenVM* vm, const char* moduleName, const char* className, bool isStatic, const char* signature)
{
	const std::size_t hash = GetMethodKey(moduleName, className, isStatic, signature);
	const auto it = s_foreignMethods.find(hash);
	if (it == s_foreignMethods.end())
		return nullptr;
	return it->second;
}

static WrenForeignClassMethods WrenBindForeignClass(WrenVM* vm, const char* moduleName, const char* className)
{
	if (std::strcmp(moduleName, "random") == 0)
		return wrenRandomBindForeignClass(vm, moduleName, className);

	WrenForeignClassMethods res{};
	return res;
}

#define WREN_MODULE(module, func) if (strcmp(name, #module) == 0) { res.source = func; return res; }
#define ENGINE_MODULE(module) if (strcmp(name, #module) == 0) { res.source = module##Src; return res; }

static WrenLoadModuleResult WrenLoadModule(WrenVM* vm, const char* name)
{
	WrenLoadModuleResult res{};

	WREN_MODULE(meta, wrenMetaSource());
	WREN_MODULE(random, wrenRandomSource());

	ENGINE_MODULE(engine);
	ENGINE_MODULE(audio);
	ENGINE_MODULE(graphics);
	ENGINE_MODULE(physics);

	//auto filename = "[games]/shared/modules/" + string(name) + ".wren";
	//if (!xs::fileio::exists(filename))
	//{
	//	auto mstring = string(main);
	//	auto i = mstring.find_last_of('/');
	//	filename = mstring.erase(i) + '/' + string(name) + ".wren";
	//	if (!xs::fileio::exists(filename))
	//	{
	//		log::warn("Module '{}' can not be found!", name);
	//	}
	//}
	//static std::hash<std::string> s_hash;
	//const auto id = s_hash(filename);
	//modules[id] = xs::fileio::read_text_file(filename);
	//res.source = modules[id].c_str();
	return res;
}

static void BindEngineApi();

void Script::Configure()
{
	s_initialized = false;
	s_error = false;

	WrenConfiguration config;
	wrenInitConfiguration(&config);
	config.writeFn = [](WrenVM* vm, const char* text)
	{
		printf("%s", text);
	};
	config.errorFn = [](WrenVM* vm, WrenErrorType errorType, const char* module, const int line, const char* msg)
	{
		switch (errorType)
		{
		case WREN_ERROR_COMPILE:
			printf("[%s line %d] [Error] %s\n", module, line, msg); break;
		case WREN_ERROR_STACK_TRACE:
			printf("[%s line %d] in %s\n", module, line, msg); break;
		case WREN_ERROR_RUNTIME:
			printf("[Runtime Error] %s\n", msg); break;
		}
	};
	config.bindForeignClassFn = WrenBindForeignClass;
	config.bindForeignMethodFn = WrenBindForeignMethod;
	config.bindForeignClassFn = WrenBindForeignClass;
	config.loadModuleFn = WrenLoadModule;
	//config.initialHeapSize = 1024 * 1024 * 32;
	//config.minHeapSize = 1024 * 1024 * 16;
	//config.heapGrowthPercent = 80;
	s_vm = wrenNewVM(&config);

	BindEngineApi();

	const std::string gameSrc = File::ReadTextFile("[game]/game.wren");
	WrenInterpretResult result = wrenInterpret(s_vm, "game", gameSrc.c_str());
	switch (result)
	{
	case WREN_RESULT_COMPILE_ERROR:
		s_error = true;
		printf("Compile Error!\n"); break;
	case WREN_RESULT_RUNTIME_ERROR:
		s_error = true;
		printf("Runtime Error!\n"); break;
	case WREN_RESULT_SUCCESS:
		s_initialized = true;
		printf("Success!\n");
		break;
	}

	if (s_initialized && !s_error)
	{
		wrenEnsureSlots(s_vm, 1);
		wrenGetVariable(s_vm, "game", "Game", 0);
		s_gameClass = wrenGetSlotHandle(s_vm, 0);
		wrenSetSlotHandle(s_vm, 0, s_gameClass);
		s_configMethod = wrenMakeCallHandle(s_vm, "config()");
		s_initMethod = wrenMakeCallHandle(s_vm, "init()");
		s_updateMethod = wrenMakeCallHandle(s_vm, "update()");
		s_renderMethod = wrenMakeCallHandle(s_vm, "render()");
		wrenCall(s_vm, s_configMethod);
	}
}

void Script::Initialize()
{
	if (s_initialized)
	{
		wrenEnsureSlots(s_vm, 1);
		wrenSetSlotHandle(s_vm, 0, s_gameClass);
		wrenCall(s_vm, s_initMethod);
	}
}

void Script::Shutdown()
{
	if (s_vm)
	{
		if (s_gameClass)
		{
			wrenReleaseHandle(s_vm, s_gameClass);
			s_gameClass = nullptr;
		}
		if (s_configMethod)
		{
			wrenReleaseHandle(s_vm, s_configMethod);
			s_configMethod = nullptr;
		}
		if (s_initMethod)
		{
			wrenReleaseHandle(s_vm, s_initMethod);
			s_initMethod = nullptr;
		}
		if (s_updateMethod)
		{
			wrenReleaseHandle(s_vm, s_updateMethod);
			s_updateMethod = nullptr;
		}
		if (s_renderMethod)
		{
			wrenReleaseHandle(s_vm, s_renderMethod);
			s_renderMethod = nullptr;
		}
		wrenFreeVM(s_vm);
		s_vm = nullptr;
	}

	s_foreignMethods.clear();
	wrenFreeVM(s_vm);
}

void Script::Update()
{
	if (s_initialized)
	{
		wrenEnsureSlots(s_vm, 1);
		wrenSetSlotHandle(s_vm, 0, s_gameClass);
		wrenCall(s_vm, s_updateMethod);
	}
}

void Script::Render()
{
	if (s_initialized)
	{
		wrenEnsureSlots(s_vm, 1);
		wrenSetSlotHandle(s_vm, 0, s_gameClass);
		wrenCall(s_vm, s_renderMethod);
	}
}

static void BindEngineApi()
{
	Script::BindFunction<decltype(&Timer::Start), &Timer::Start>("engine", "Timer", false, "start()");
	Script::BindFunction<decltype(&Timer::Elapsed), &Timer::Elapsed>("engine", "Timer", false, "elapsed()");

	Script::BindFunction<decltype(&Time::GetDeltaTime), &Time::GetDeltaTime>("engine", "Time", true, "deltaTime");
	Script::BindFunction<decltype(&Time::GetTime), &Time::GetTime>("engine", "Time", true, "time");

	Script::BindFunction<decltype(&File::ReadTextFile), &File::ReadTextFile>("engine", "File", true, "readTextFile(_)");
	Script::BindFunction<decltype(&File::WriteTextFile), &File::WriteTextFile>("engine", "File", true, "writeTextFile(_,_)");
	Script::BindFunction<decltype(&File::Exists), &File::Exists>("engine", "File", true, "exists(_)");
}

using namespace Engine::script::detail;

double InvokeArg<double>::Get(WrenVM* vm, int slot) { return wrenGetSlotDouble(vm, slot); }
void InvokeArg<double>::Set(WrenVM* vm, int slot, double val) { wrenSetSlotDouble(vm, slot, val); }

float InvokeArg<float>::Get(WrenVM* vm, int slot) { return static_cast<float>(wrenGetSlotDouble(vm, slot)); }
void InvokeArg<float>::Set(WrenVM* vm, int slot, float val) { wrenSetSlotDouble(vm, slot, static_cast<double>(val)); }

int InvokeArg<int>::Get(WrenVM* vm, int slot) { return static_cast<int>(wrenGetSlotDouble(vm, slot)); }
void InvokeArg<int>::Set(WrenVM* vm, int slot, int val) { wrenSetSlotDouble(vm, slot, static_cast<double>(val)); }

unsigned InvokeArg<unsigned>::Get(WrenVM* vm, int slot) { return static_cast<unsigned>(wrenGetSlotDouble(vm, slot)); }
void InvokeArg<unsigned>::Set(WrenVM* vm, int slot, unsigned val) { wrenSetSlotDouble(vm, slot, static_cast<double>(val)); }

bool InvokeArg<bool>::Get(WrenVM* vm, int slot) { return wrenGetSlotBool(vm, slot); }
void InvokeArg<bool>::Set(WrenVM* vm, int slot, bool val) { wrenSetSlotBool(vm, slot, val); }

const char* InvokeArg<const char*>::Get(WrenVM* vm, int slot) { return wrenGetSlotString(vm, slot); }
void InvokeArg<const char*>::Set(WrenVM* vm, int slot, const char* val) { wrenSetSlotString(vm, slot, val); }

std::string InvokeArg<std::string>::Get(WrenVM* vm, int slot) { return std::string(wrenGetSlotString(vm, slot)); }
void InvokeArg<std::string>::Set(WrenVM* vm, int slot, const std::string& val) { wrenSetSlotString(vm, slot, val.c_str()); }

std::string InvokeArg<std::string&>::Get(WrenVM* vm, int slot) { return std::string(wrenGetSlotString(vm, slot)); }
void InvokeArg<std::string&>::Set(WrenVM* vm, int slot, const std::string& val) { wrenSetSlotString(vm, slot, val.c_str()); }

std::string InvokeArg<const std::string&>::Get(WrenVM* vm, int slot) { return std::string(wrenGetSlotString(vm, slot)); }
void InvokeArg<const std::string&>::Set(WrenVM* vm, int slot, const std::string& val) { wrenSetSlotString(vm, slot, val.c_str()); }

void* InvokeArg<void*>::Get(WrenVM* vm, int slot) { return wrenGetSlotForeign(vm, slot); }
//void InvokeArg<void*>::Set(WrenVM* vm, int slot, void* val) { wrenSetSlotDouble(vm, slot, val); }