#include "Engine/Modules/Script.hpp"

#include "Engine/Core/Time.hpp"
#include "Engine/Core/Input.hpp"
#include "Engine/Core/Data.hpp"
#include "Engine/Core/Profiler.hpp"
#include "Engine/Core/File.hpp"
#include "Engine/Core/Math.hpp"
#include "Engine/Core/Ecs.hpp"

#include "Engine/Modules/Window.hpp"
#include "Engine/Modules/Graphics.hpp"
#include "Engine/Modules/GameObject.hpp"

#include "Engine/Containers/String.hpp"
#include "Engine/Containers/HashMap.hpp"

#include "Framework/Systems/Renderer.hpp"
#include "Framework/Components/Transform.hpp"
#include "Framework/Components/Camera.hpp"
#include "Framework/Components/MeshFilter.hpp"
#include "Framework/Components/MeshRenderer.hpp"

#include <cstdio>
#include <cstring>
#include <functional>

extern "C" {
#include <wren.h>
#include <wren_vm.h>
#include <wren_opt_meta.h>
#include <wren_opt_random.h>
}

#define WREN_MODULE_SRC(module) wren ## module ## Source()

#ifdef DEBUG_BUILD
#define ENGINE_MODULE_SRC(module) File::ReadTextFile(ENGINE_PATH"/wren/"#module".wren").c_str()

#else
extern "C" {
#include "core_wren.h"
#include "device_wren.h"
#include "math_wren.h"
#include "graphics_wren.h"
#include "physics_wren.h"
#include "audio_wren.h"
#include "ecs_wren.h"
#include "framework_wren.h"
}

#define ENGINE_MODULE_SRC(module) module##_wren_data
#endif

// TODO: wrenEnsureSlots is not being used correctly, assumption was that the function would
// throw an error if num slots wasn't correct, should use ENGINE_ASSERT and wrenGetSlotCount.

// Wren VM state handles
static WrenVM* s_vm;
static WrenHandle* s_gameClass = nullptr;
static WrenHandle* s_configMethod = nullptr;
static WrenHandle* s_initMethod = nullptr;
static WrenHandle* s_updateMethod = nullptr;
static WrenHandle* s_renderMethod = nullptr;

static WrenHandle* s_goNewMethod = nullptr;
static WrenHandle* s_goSetupMethod = nullptr;
static WrenHandle* s_goStartMethod = nullptr;
static WrenHandle* s_goUpdateMethod = nullptr;
static WrenHandle* s_goBaseMember = nullptr;

static bool s_initialized = false;
static bool s_error = false;

// Wren binding context state
static const char* s_moduleName = nullptr;
static const char* s_className = nullptr;

// Wren storage for module code sources
static HashMap<String, String> s_wrenModulesSource;

// Reflection mappings utility
static HashMap<SizeType, WrenForeignMethodFn> s_foreignMethods;
static HashMap<SizeType, WrenForeignMethodFn> s_foreignConstructors;
static HashMap<SizeType, WrenFinalizerFn> s_foreignDestructors;

static HashMap<TypeId, ScriptClassInfo> s_foreignClassRegistry;
static HashMap<u32, TypeId> s_wrenTypeIdMap;

// Extra mappings for specialized template classes
static HashMap<TypeId, ResourceClassWrapper> s_resourceClassWrappers;
static HashMap<TypeId, ComponentClassWrapper> s_componentClassWrappers;

// Helper functions and Wren callbacks
static SizeType GetClassHash(const char* moduleName, const char* className)
{
	static std::hash<String> s_strHash;
	return s_strHash(moduleName)
		^ s_strHash(className);
}

static SizeType GetMethodHash(const char* moduleName, const char* className, bool isStatic, const char* signature)
{
	static std::hash<String> s_strHash;
	return s_strHash(moduleName)
		^ s_strHash(className)
		^ s_strHash(isStatic ? "s" : "")
		^ s_strHash(signature);
}

static WrenForeignMethodFn WrenBindForeignMethod(WrenVM* vm, const char* moduleName, const char* className, bool isStatic, const char* signature)
{
	if (std::strcmp(moduleName, "random") == 0)
		return nullptr;
	if (std::strcmp(moduleName, "meta") == 0)
		return nullptr;

	const SizeType hash = GetMethodHash(moduleName, className, isStatic, signature);
	const auto it = s_foreignMethods.Find(hash);
	if (it == s_foreignMethods.end())
		return nullptr;
	return it->value;
}

static WrenForeignMethodFn WrenAllocate(const SizeType classHash)
{
	const auto it = s_foreignConstructors.Find(classHash);
	if (it != s_foreignConstructors.end())
		return it->value;
	return nullptr;
}

static WrenFinalizerFn WrenFinalizer(const SizeType classHash)
{
	const auto it = s_foreignDestructors.Find(classHash);
	if (it != s_foreignDestructors.end())
		return it->value;
	return nullptr;
}

static WrenForeignClassMethods WrenBindForeignClass(WrenVM* vm, const char* moduleName, const char* className)
{
	WrenForeignClassMethods methods{};
	methods.allocate = nullptr;
	methods.finalize = nullptr;

	if (std::strcmp(moduleName, "random") == 0) return methods;
	if (std::strcmp(moduleName, "meta") == 0) return methods;

	const SizeType classHash = GetClassHash(moduleName, className);
	methods.allocate = WrenAllocate(classHash);
	methods.finalize = WrenFinalizer(classHash);

	return methods;
}

#define LOAD_WREN_MODULE(module, src) if (strcmp(name, #module) == 0) { res.source = src; return res; }

static WrenLoadModuleResult WrenLoadModule(WrenVM* vm, const char* name)
{
	WrenLoadModuleResult res{};

	LOAD_WREN_MODULE(meta, WREN_MODULE_SRC(Meta));
	LOAD_WREN_MODULE(random, WREN_MODULE_SRC(Random));

	LOAD_WREN_MODULE(core, ENGINE_MODULE_SRC(core));
	LOAD_WREN_MODULE(device, ENGINE_MODULE_SRC(device));
	LOAD_WREN_MODULE(math, ENGINE_MODULE_SRC(math));
	LOAD_WREN_MODULE(graphics, ENGINE_MODULE_SRC(graphics));
	LOAD_WREN_MODULE(physics, ENGINE_MODULE_SRC(physics));
	LOAD_WREN_MODULE(audio, ENGINE_MODULE_SRC(audio));
	LOAD_WREN_MODULE(ecs, ENGINE_MODULE_SRC(ecs));
	LOAD_WREN_MODULE(framework, ENGINE_MODULE_SRC(framework));

	String moduleName = name;
	if (s_wrenModulesSource.Find(moduleName) == s_wrenModulesSource.end())
	{
		String filepath;
		if (!File::Find("[assets]", String(name) + ".wren", filepath))
		{
			Log::Error("Module '{}' can not be found!", name);
			return res;
		}

		String moduleSrc = File::ReadTextFile(filepath);
		s_wrenModulesSource.Insert(moduleName, moduleSrc);
	}

	res.source = s_wrenModulesSource[moduleName].c_str();
	return res;
}

static void WrenWrite(WrenVM* vm, const char* text)
{
	printf("%s", text);
}

static void WrenError(WrenVM* vm, WrenErrorType errorType, const char* module, const int line, const char* msg)
{
	switch (errorType)
	{
	case WREN_ERROR_COMPILE:
		Log::Error("[{} line {}] {}", module, line, msg); break;
	case WREN_ERROR_STACK_TRACE:
		Log::Error("[{} line {}] in {}", module, line, msg); break;
	case WREN_ERROR_RUNTIME:
		Log::Error("[Runtime] {}", msg); break;
	}

	s_error = true;
}

void Script::CreateVm()
{
	s_initialized = false;
	s_error = false;

	WrenConfiguration config;
	wrenInitConfiguration(&config);
	config.writeFn = WrenWrite;
	config.errorFn = WrenError;
	config.bindForeignClassFn = WrenBindForeignClass;
	config.bindForeignMethodFn = WrenBindForeignMethod;
	config.bindForeignClassFn = WrenBindForeignClass;
	config.loadModuleFn = WrenLoadModule;
	//config.initialHeapSize = 1024 * 1024 * 32;
	//config.minHeapSize = 1024 * 1024 * 16;
	//config.heapGrowthPercent = 80;
	s_vm = wrenNewVM(&config);
}

void Script::DestroyVm()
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

	s_wrenModulesSource.Clear();
	
	s_foreignMethods.Clear();
	s_foreignConstructors.Clear();
	s_foreignDestructors.Clear();

	s_foreignClassRegistry.Clear();
	s_wrenTypeIdMap.Clear();

	s_resourceClassWrappers.Clear();
	s_componentClassWrappers.Clear();
}

static void WrenCompile(WrenVM* vm, const char* name, const char* src)
{
	String moduleName = name;
	if (s_wrenModulesSource.Find(moduleName) == s_wrenModulesSource.end())
	{
		switch (wrenInterpret(vm, name, src))
		{
		case WREN_RESULT_COMPILE_ERROR:
			s_error = true;
			//Log::Error("Wren compilation error on module: {}", moduleName);
			break;

		case WREN_RESULT_RUNTIME_ERROR:
			s_error = true;
			//Log::Error("Wren runtime error on module: {}", moduleName);
			break;

		case WREN_RESULT_SUCCESS:
			s_initialized = true;
			//Log::Info("Wren successfully compiled module: {}", moduleName);
			break;
		}

		String moduleSrc = src;
		s_wrenModulesSource.Insert(moduleName, moduleSrc);
	}
}

void Script::Configure()
{
	WrenCompile(s_vm, "core", ENGINE_MODULE_SRC(core));
	WrenCompile(s_vm, "device", ENGINE_MODULE_SRC(device));
	WrenCompile(s_vm, "math", ENGINE_MODULE_SRC(math));
	WrenCompile(s_vm, "graphics", ENGINE_MODULE_SRC(graphics));
	WrenCompile(s_vm, "physics", ENGINE_MODULE_SRC(physics));
	WrenCompile(s_vm, "audio", ENGINE_MODULE_SRC(audio));
	WrenCompile(s_vm, "ecs", ENGINE_MODULE_SRC(ecs));
	WrenCompile(s_vm, "framework", ENGINE_MODULE_SRC(framework));

	File::FindEach("[assets]", ".wren",
		[](const auto& path, const auto& name)
		{
			WrenCompile(s_vm, name.c_str(), File::ReadTextFile(path).c_str());
		});

	for (auto& it : s_foreignClassRegistry)
	{
		auto& info = it.value;

		wrenEnsureSlots(s_vm, 1);
		wrenGetVariable(s_vm, info.moduleName, info.className, 0);
		info.handle = wrenGetSlotHandle(s_vm, 0);
		auto objClass = wrenGetClass(s_vm, info.handle->value);

		s_wrenTypeIdMap.Insert(objClass->name->hash, info.typeId);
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

		s_goNewMethod = wrenMakeCallHandle(s_vm, "new()");
		s_goSetupMethod = wrenMakeCallHandle(s_vm, "setup(_)");
		s_goStartMethod = wrenMakeCallHandle(s_vm, "start()");
		s_goUpdateMethod = wrenMakeCallHandle(s_vm, "update()");
		s_goBaseMember = wrenMakeCallHandle(s_vm, "base");

		wrenCall(s_vm, s_configMethod);
	}
}

void Script::Initialize()
{
	if (s_initialized && !s_error)
	{
		wrenEnsureSlots(s_vm, 1);
		wrenSetSlotHandle(s_vm, 0, s_gameClass);
		wrenCall(s_vm, s_initMethod);
	}
}

void Script::Shutdown()
{
	DestroyVm();
}

void Script::Update()
{
	PROFILE_FUNCTION();

	if (s_initialized && !s_error)
	{
		wrenEnsureSlots(s_vm, 1);
		wrenSetSlotHandle(s_vm, 0, s_gameClass);
		wrenCall(s_vm, s_updateMethod);
	}
}

void Script::Render()
{
	PROFILE_FUNCTION();

	if (s_initialized && !s_error)
	{
		wrenEnsureSlots(s_vm, 1);
		wrenSetSlotHandle(s_vm, 0, s_gameClass);
		wrenCall(s_vm, s_renderMethod);
	}
}

void Script::CollectGarbage()
{
	PROFILE_FUNCTION();
	wrenCollectGarbage(s_vm);
}

bool Script::HasError()
{
	return s_error;
}

void Script::ClearError()
{
	s_error = false;
}

void Script::BeginModule(const char* moduleName)
{
	s_moduleName = moduleName;
}

void Script::EndModule()
{
	s_moduleName = nullptr;
}

void Script::BeginClass(const char* className)
{
	s_className = className;
}

void Script::EndClass()
{
	s_className = nullptr;
}

void Script::RegisterResourceClass(TypeId typeId, const ResourceClassWrapper& wrapper)
{
	s_resourceClassWrappers.Insert(typeId, wrapper);
}

static void GetResourceCallInfo(WrenVM* vm, ResourceClassWrapper& wrapper)
{
	WrenHandle* handle = wrenGetSlotHandle(vm, 1);
	ObjClass* objClass = wrenGetClass(vm, handle->value);

	auto it = s_wrenTypeIdMap.Find(objClass->name->hash);
	ENGINE_ASSERT(it != s_wrenTypeIdMap.end(), "Class is not registered!");
	const auto& typeId = it->value;

	auto it2 = s_resourceClassWrappers.Find(typeId);
	ENGINE_ASSERT(it2 != s_resourceClassWrappers.end(), "Resource is not registered!");
	wrapper = it2->value;
}

static void ResourceCreate(WrenVM* vm)
{
	ResourceClassWrapper wrapper;
	GetResourceCallInfo(vm, wrapper);
	wrapper.createFn(vm);
}

static void GetResourceCallInfo(WrenVM* vm, Resource& res, ResourceClassWrapper& wrapper)
{
	wrenEnsureSlots(vm, 2);
	res = ScriptArg<Resource&>::Get(vm, 0);

	WrenHandle* handle = wrenGetSlotHandle(vm, 1);
	ObjClass* objClass = wrenGetClass(vm, handle->value);

	auto it = s_wrenTypeIdMap.Find(objClass->name->hash);
	ENGINE_ASSERT(it != s_wrenTypeIdMap.end(), "Class is not registered!");
	const auto& typeId = it->value;

	auto it2 = s_resourceClassWrappers.Find(typeId);
	ENGINE_ASSERT(it2 != s_resourceClassWrappers.end(), "Resource is not registered!");
	wrapper = it2->value;
}

static void ResourceGetData(WrenVM* vm)
{
	Resource res;
	ResourceClassWrapper wrapper;
	GetResourceCallInfo(vm, res, wrapper);
	wrapper.getDataFn(vm, res);
}

void Script::RegisterComponentClass(TypeId typeId, const ComponentClassWrapper& wrapper)
{
	s_componentClassWrappers.Insert(typeId, wrapper);
}

static void GetComponentCallInfo(WrenVM* vm, Entity& entity, ComponentClassWrapper& wrapper)
{
	wrenEnsureSlots(vm, 2);
	entity = ScriptArg<Entity&>::Get(vm, 0);

	WrenHandle* handle = wrenGetSlotHandle(vm, 1);
	ObjClass* objClass = wrenGetClass(vm, handle->value);

	auto it = s_wrenTypeIdMap.Find(objClass->name->hash);
	ENGINE_ASSERT(it != s_wrenTypeIdMap.end(), "Class is not registered!");
	const auto& typeId = it->value;

	auto it2 = s_componentClassWrappers.Find(typeId);
	ENGINE_ASSERT(it2 != s_componentClassWrappers.end(), "Component is not registered!");
	wrapper = it2->value;
}

static void EntityHasComponent(WrenVM* vm)
{
	Entity entity;
	ComponentClassWrapper wrapper;
	GetComponentCallInfo(vm, entity, wrapper);
	wrapper.hasComponentFn(vm, entity);
}

static void EntityAddComponent(WrenVM* vm)
{
	Entity entity;
	ComponentClassWrapper wrapper;
	GetComponentCallInfo(vm, entity, wrapper);
	wrapper.addComponentFn(vm, entity);
}

static void EntityGetComponent(WrenVM* vm)
{
	Entity entity;
	ComponentClassWrapper wrapper;
	GetComponentCallInfo(vm, entity, wrapper);
	wrapper.getComponentFn(vm, entity);
}

static void EntityRemoveComponent(WrenVM* vm)
{
	Entity entity;
	ComponentClassWrapper wrapper;
	GetComponentCallInfo(vm, entity, wrapper);
	wrapper.removeComponentFn(vm, entity);
}

static void GameObjectBaseConstruct(WrenVM* vm)
{
	WrenHandle* objHandle = wrenGetSlotHandle(vm, 1);
	ObjClass* classObj = wrenGetClass(vm, objHandle->value);

	String className = classObj->name->value;

	void* memory = ScriptArg<void*>::Set(vm, 0, 0, sizeof(ScriptObjVal<GameObjectBase>));
	ScriptObjVal<GameObjectBase>* obj = new (memory) ScriptObjVal<GameObjectBase>{};

	new (obj->Ptr()) GameObjectBase(className, EntityManager::CreateEntity(),
		[vm, objHandle]()
		{
			wrenSetSlotHandle(vm, 0, objHandle);
			wrenCall(vm, s_goStartMethod);
		},
		[vm, objHandle]()
		{
			wrenSetSlotHandle(vm, 0, objHandle);
			wrenCall(vm, s_goUpdateMethod);
		});
}

static void GameObjectBaseFinalize(void* data)
{
	ScriptObj* obj = static_cast<ScriptObj*>(data);
	obj->~ScriptObj();
}

static void RegisterGameObject(WrenVM* vm)
{
	WrenHandle* classHandle = wrenGetSlotHandle(vm, 1);
	ObjClass* classObj = wrenGetClass(vm, classHandle->value);

	String className = classObj->name->value;
	className = className.substr(0, className.find(" "));

	GameObject::Register(className,
		[vm, className, classHandle]()
		{
			wrenSetSlotHandle(vm, 0, classHandle);
			wrenCall(vm, s_goNewMethod);

			WrenHandle* objHandle = wrenGetSlotHandle(vm, 0);

			wrenSetSlotHandle(vm, 0, objHandle);
			wrenCall(vm, s_goBaseMember);

			return ScriptArg<GameObjectBase*>::Get(vm, 0);
		});
}

void Script::BindApi()
{
	Script::BeginModule("core");
	{
		Script::BeginClass("Time");
		{
			Script::BindFunction<decltype(&Time::GetTime), &Time::GetTime>(true, "time");
			Script::BindFunction<decltype(&Time::GetDeltaTime), &Time::GetDeltaTime>(true, "deltaTime");
		}
		Script::EndClass();

		Script::BeginClass<DataTarget, int>("DataTarget");
		{
			Script::BindEnumVal<DataTarget, int, DataTarget::NONE>("none");
			Script::BindEnumVal<DataTarget, int, DataTarget::SYSTEM>("system");
			Script::BindEnumVal<DataTarget, int, DataTarget::DEBUG>("debug");
			Script::BindEnumVal<DataTarget, int, DataTarget::GAME>("game");
			Script::BindEnumVal<DataTarget, int, DataTarget::PLAYER>("player");
		}
		Script::EndClass();

		Script::BeginClass("Data");
		{
			Script::BindFunction<decltype(&Data::GetBool), &Data::GetBool>(true, "getBool(_,_,_)");
			Script::BindFunction<decltype(&Data::GetInt), &Data::GetInt>(true, "getInt(_,_,_)");
			Script::BindFunction<decltype(&Data::GetUInt), &Data::GetUInt>(true, "getUInt(_,_,_)");
			Script::BindFunction<decltype(&Data::GetFloat), &Data::GetFloat>(true, "getFloat(_,_,_)");
			Script::BindFunction<decltype(&Data::GetDouble), &Data::GetDouble>(true, "getDouble(_,_,_)");
			Script::BindFunction<decltype(&Data::GetString), &Data::GetString>(true, "getString(_,_,_)");

			Script::BindFunction<decltype(&Data::SetBool), &Data::SetBool>(true, "setBool(_,_,_)");
			Script::BindFunction<decltype(&Data::SetInt), &Data::SetInt>(true, "setInt(_,_,_)");
			Script::BindFunction<decltype(&Data::SetUInt), &Data::SetUInt>(true, "setUInt(_,_,_)");
			Script::BindFunction<decltype(&Data::SetFloat), &Data::SetFloat>(true, "setFloat(_,_,_)");
			Script::BindFunction<decltype(&Data::SetDouble), &Data::SetDouble>(true, "setDouble(_,_,_)");
			Script::BindFunction<decltype(&Data::SetString), &Data::SetString>(true, "setString(_,_,_)");
		}
		Script::EndClass();

		Script::BeginClass<Timer>("Timer");
		{
			Script::BindFunction<decltype(&Timer::Start), &Timer::Start>(false, "start()");
			Script::BindFunction<decltype(&Timer::Elapsed), &Timer::Elapsed>(false, "elapsed()");
		}
		Script::EndClass();

		Script::BeginClass("File");
		{
			Script::BindFunction<decltype(&File::ReadTextFile), &File::ReadTextFile>(true, "readTextFile(_)");
			Script::BindFunction<decltype(&File::WriteTextFile), &File::WriteTextFile>(true, "writeTextFile(_,_)");
			Script::BindFunction<decltype(&File::Exists), &File::Exists>(true, "exists(_)");
		}
		Script::EndClass();

		Script::BeginClass<Resource>("Resource");
		{
			Script::BindCFunction(true, "create(_,_)", ResourceCreate);
			Script::BindCFunction(false, "getData(_)", ResourceGetData);

			Script::BindFunction<decltype(&Resource::GetHash), &Resource::GetHash>(false, "hash");
			Script::BindFunction<decltype(&Resource::IsValid), &Resource::IsValid>(false, "isValid");
			Script::BindFunction<decltype(&Resource::IsLoaded), &Resource::IsLoaded>(false, "isLoaded");
			//Script::BindFunction<decltype(&Resource::Load), &Resource::Load>(false, "load(_)");
			//Script::BindFunction<decltype(&Resource::Save), &Resource::Save>(false, "save(_)");
			Script::BindFunction<decltype(&Resource::Unload), &Resource::Unload>(false, "unload()");
		}
		Script::EndClass();
	}
	Script::EndModule();

	Script::BeginModule("device");
	{
		Script::BeginClass<GamepadButton, int>("GamepadButton");
		{
			Script::BindEnumVal<GamepadButton, int, GamepadButton::BUTTON_SOUTH>("south");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::BUTTON_EAST>("east");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::BUTTON_WEST>("west");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::BUTTON_NORTH>("north");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::SHOULDER_LEFT>("shoulderLeft");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::SHOULDER_RIGHT>("shoulderRight");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::BUTTON_SELECT>("select");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::BUTTON_START>("start");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::STICK_LEFT>("leftStickPress");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::STICK_RIGHT>("rightStickPress");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::DPAD_UP>("dPadUp");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::DPAD_RIGHT>("dPadRight");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::DPAD_DOWN>("dPadDown");
			Script::BindEnumVal<GamepadButton, int, GamepadButton::DPAD_LEFT>("dPadLeft");
		}
		Script::EndClass();

		Script::BeginClass<GamepadAxis, int>("GamepadAxis");
		{
			Script::BindEnumVal<GamepadAxis, int, GamepadAxis::STICK_LEFT_X>("leftStickX");
			Script::BindEnumVal<GamepadAxis, int, GamepadAxis::STICK_LEFT_Y>("leftStickY");
			Script::BindEnumVal<GamepadAxis, int, GamepadAxis::STICK_RIGHT_X>("rightStickX");
			Script::BindEnumVal<GamepadAxis, int, GamepadAxis::STICK_RIGHT_Y>("rightStickY");
			Script::BindEnumVal<GamepadAxis, int, GamepadAxis::TRIGGER_LEFT>("leftTrigger");
			Script::BindEnumVal<GamepadAxis, int, GamepadAxis::TRIGGER_RIGHT>("rightTrigger");
		}
		Script::EndClass();

		Script::BeginClass<MouseButton, int>("MouseButton");
		{
			Script::BindEnumVal<MouseButton, int, MouseButton::MOUSE_BUTTON_LEFT>("left");
			Script::BindEnumVal<MouseButton, int, MouseButton::MOUSE_BUTTON_RIGHT>("right");
			Script::BindEnumVal<MouseButton, int, MouseButton::MOUSE_BUTTON_MIDDLE>("middle");
		}
		Script::EndClass();

		Script::BeginClass<Key, int>("Key");
		{
			Script::BindEnumVal<Key, int, Key::RIGHT>("right");
			Script::BindEnumVal<Key, int, Key::LEFT>("left");
			Script::BindEnumVal<Key, int, Key::DOWN>("down");
			Script::BindEnumVal<Key, int, Key::UP>("up");
			Script::BindEnumVal<Key, int, Key::SPACE>("space");
			Script::BindEnumVal<Key, int, Key::ESCAPE>("escape");
			Script::BindEnumVal<Key, int, Key::ENTER>("enter");

			Script::BindEnumVal<Key, int, Key::A>("a");
			Script::BindEnumVal<Key, int, Key::B>("b");
			Script::BindEnumVal<Key, int, Key::C>("c");
			Script::BindEnumVal<Key, int, Key::D>("d");
			Script::BindEnumVal<Key, int, Key::E>("e");
			Script::BindEnumVal<Key, int, Key::F>("f");
			Script::BindEnumVal<Key, int, Key::G>("g");
			Script::BindEnumVal<Key, int, Key::H>("h");
			Script::BindEnumVal<Key, int, Key::I>("i");
			Script::BindEnumVal<Key, int, Key::J>("j");
			Script::BindEnumVal<Key, int, Key::K>("k");
			Script::BindEnumVal<Key, int, Key::L>("l");
			Script::BindEnumVal<Key, int, Key::M>("m");
			Script::BindEnumVal<Key, int, Key::N>("n");
			Script::BindEnumVal<Key, int, Key::O>("o");
			Script::BindEnumVal<Key, int, Key::P>("p");
			Script::BindEnumVal<Key, int, Key::Q>("q");
			Script::BindEnumVal<Key, int, Key::R>("r");
			Script::BindEnumVal<Key, int, Key::S>("s");
			Script::BindEnumVal<Key, int, Key::T>("t");
			Script::BindEnumVal<Key, int, Key::U>("u");
			Script::BindEnumVal<Key, int, Key::V>("v");
			Script::BindEnumVal<Key, int, Key::W>("w");
			Script::BindEnumVal<Key, int, Key::X>("x");
			Script::BindEnumVal<Key, int, Key::Y>("y");
			Script::BindEnumVal<Key, int, Key::Z>("z");
		}
		Script::EndClass();

		Script::BeginClass("Input");
		{
			Script::BindFunction<decltype(&Input::GetAxis), &Input::GetAxis>(true, "getAxis(_)");
			Script::BindFunction<decltype(&Input::GetButton), &Input::GetButton>(true, "getButton(_)");
			Script::BindFunction<decltype(&Input::GetButtonOnce), &Input::GetButtonOnce>(true, "getButtonOnce(_)");

			Script::BindFunction<decltype(&Input::GetKey), &Input::GetKey>(true, "getKey(_)");
			Script::BindFunction<decltype(&Input::GetKeyOnce), &Input::GetKeyOnce>(true, "getKeyOnce(_)");

			Script::BindFunction<decltype(&Input::GetMouse), &Input::GetMouse>(true, "getMouse()");
			Script::BindFunction<decltype(&Input::GetMouseButton), &Input::GetMouseButton>(true, "getMouseButton(_)");
			Script::BindFunction<decltype(&Input::GetMouseButtonOnce), &Input::GetMouseButtonOnce>(true, "getMouseButtonOnce(_)");
			Script::BindFunction<decltype(&Input::GetMouseX), &Input::GetMouseX>(true, "getMouseX()");
			Script::BindFunction<decltype(&Input::GetMouseY), &Input::GetMouseY>(true, "getMouseY()");

			Script::BindFunction<decltype(&Input::GetNumTouches), &Input::GetNumTouches>(true, "getNumTouches()");
			Script::BindFunction<decltype(&Input::GetTouchId), &Input::GetTouchId>(true, "getTouchId(_)");
			Script::BindFunction<decltype(&Input::GetTouchX), &Input::GetTouchX>(true, "getTouchX(_)");
			Script::BindFunction<decltype(&Input::GetTouchY), &Input::GetTouchY>(true, "getTouchY(_)");

			Script::BindFunction<decltype(&Input::SetPadVibration), &Input::SetPadVibration>(true, "setPadVibration(_,_)");
			Script::BindFunction<decltype(&Input::SetPadLightbarColor), &Input::SetPadLightbarColor>(true, "setPadLightbarColor(_,_,_)");
			Script::BindFunction<decltype(&Input::ResetPadLightbarColor), &Input::ResetPadLightbarColor>(true, "resetPadLightbarColor()");
		}
		Script::EndClass();

		Script::BeginClass("Screen");
		{
			Script::BindFunction<decltype(&Screen::GetWidth), &Screen::GetWidth>(true, "width");
			Script::BindFunction<decltype(&Screen::GetHeight), &Screen::GetHeight>(true, "height");
		}
		Script::EndClass();
	}
	Script::EndModule();

	Script::BeginModule("math");
	{
		Script::BeginClass<Vec2, float, float>("Vec2");
		{
			Script::BindGetter<Vec2, decltype(Vec2::x), &Vec2::x>("x");
			Script::BindSetter<Vec2, decltype(Vec2::x), &Vec2::x>("x=(_)");
			Script::BindGetter<Vec2, decltype(Vec2::y), &Vec2::y>("y");
			Script::BindSetter<Vec2, decltype(Vec2::y), &Vec2::y>("y=(_)");
		}

		Script::BeginClass<Vec3, float, float, float>("Vec3");
		{
			Script::BindGetter<Vec3, decltype(Vec3::x), &Vec3::x>("x");
			Script::BindSetter<Vec3, decltype(Vec3::x), &Vec3::x>("x=(_)");
			Script::BindGetter<Vec3, decltype(Vec3::y), &Vec3::y>("y");
			Script::BindSetter<Vec3, decltype(Vec3::y), &Vec3::y>("y=(_)");
			Script::BindGetter<Vec3, decltype(Vec3::z), &Vec3::z>("z");
			Script::BindSetter<Vec3, decltype(Vec3::z), &Vec3::z>("z=(_)");
			Script::BindFunction<decltype(&Vec3::SqrMagnitude), &Vec3::SqrMagnitude>(false, "sqrMagnitude");
			Script::BindFunction<decltype(&Vec3::Magnitude), &Vec3::Magnitude>(false, "magnitude");
			Script::BindFunction<decltype(&Vec3::Normalized), &Vec3::Normalized>(false, "normalized");
			Script::BindFunction<decltype(&Vec3::At), &Vec3::At>(false, "at(_)");
			Script::BindFunction<decltype(&Vec3::Set), &Vec3::Set>(false, "set(_,_,_)");
			Script::BindFunction<decltype(&Vec3::Plus), &Vec3::Plus>(false, "+(_)");
			Script::BindFunction<decltype(&Vec3::Negate), &Vec3::Negate>(false, "negate");
			Script::BindFunction<decltype(&Vec3::Minus), &Vec3::Minus>(false, "-(_)");
			Script::BindFunction<decltype(&Vec3::Mul), &Vec3::Mul>(false, "*(_)");
			Script::BindFunction<decltype(&Vec3::Div), &Vec3::Div>(false, "/(_)");
			Script::BindFunction<decltype(&Vec3::Dot), &Vec3::Dot>(true, "dot(_,_)");
			Script::BindFunction<decltype(&Vec3::Normalize), &Vec3::Normalize>(true, "normalize(_)");
			Script::BindFunction<decltype(&Vec3::Cross), &Vec3::Cross>(true, "cross(_,_)");
		}
		Script::EndClass();

		Script::BeginClass<Vec4, float, float, float, float>("Vec4");
		{
			Script::BindGetter<Vec4, decltype(Vec4::x), &Vec4::x>("x");
			Script::BindSetter<Vec4, decltype(Vec4::x), &Vec4::x>("x=(_)");
			Script::BindGetter<Vec4, decltype(Vec4::y), &Vec4::y>("y");
			Script::BindSetter<Vec4, decltype(Vec4::y), &Vec4::y>("y=(_)");
			Script::BindGetter<Vec4, decltype(Vec4::z), &Vec4::z>("z");
			Script::BindSetter<Vec4, decltype(Vec4::z), &Vec4::z>("z=(_)");
			Script::BindGetter<Vec4, decltype(Vec4::w), &Vec4::w>("w");
			Script::BindSetter<Vec4, decltype(Vec4::w), &Vec4::w>("w=(_)");
		}
		Script::EndClass();

		Script::BeginClass<Vec4i, int, int, int, int>("Vec4i");
		{
			Script::BindGetter<Vec4i, decltype(Vec4i::x), &Vec4i::x>("x");
			Script::BindSetter<Vec4i, decltype(Vec4i::x), &Vec4i::x>("x=(_)");
			Script::BindGetter<Vec4i, decltype(Vec4i::y), &Vec4i::y>("y");
			Script::BindSetter<Vec4i, decltype(Vec4i::y), &Vec4i::y>("y=(_)");
			Script::BindGetter<Vec4i, decltype(Vec4i::z), &Vec4i::z>("z");
			Script::BindSetter<Vec4i, decltype(Vec4i::z), &Vec4i::z>("z=(_)");
			Script::BindGetter<Vec4i, decltype(Vec4i::w), &Vec4i::w>("w");
			Script::BindSetter<Vec4i, decltype(Vec4i::w), &Vec4i::w>("w=(_)");
		}
		Script::EndClass();

		Script::BeginClass<Quat, float, float, float, float>("Quat");
		{
			Script::BindGetter<Quat, decltype(Quat::x), &Quat::x>("x");
			Script::BindSetter<Quat, decltype(Quat::x), &Quat::x>("x=(_)");
			Script::BindGetter<Quat, decltype(Quat::y), &Quat::y>("y");
			Script::BindSetter<Quat, decltype(Quat::y), &Quat::y>("y=(_)");
			Script::BindGetter<Quat, decltype(Quat::z), &Quat::z>("z");
			Script::BindSetter<Quat, decltype(Quat::z), &Quat::z>("z=(_)");
			Script::BindGetter<Quat, decltype(Quat::w), &Quat::w>("w");
			Script::BindSetter<Quat, decltype(Quat::w), &Quat::w>("w=(_)");
			Script::BindFunction<decltype(&Quat::MulQuat), &Quat::MulQuat>(false, "mulQuat(_)");
			Script::BindFunction<decltype(&Quat::MulVec3), &Quat::MulVec3>(false, "mulVec3(_)");
			Script::BindFunction<decltype(&Quat::EulerAngles), &Quat::EulerAngles>(false, "eulerAngles");
			Script::BindFunction<decltype(&Quat::Euler), &Quat::Euler>(true, "euler(_,_,_)");
		}
		Script::EndClass();

		Script::BeginClass<Mat4, Vec4, Vec4, Vec4, Vec4>("Mat4");
		{
			//Script::BindGetter<Mat4, decltype(Mat4::x), &Mat4::x>("x");
			//Script::BindSetter<Mat4, decltype(Mat4::x), &Mat4::x>("x=(_)");
			//Script::BindGetter<Mat4, decltype(Mat4::y), &Mat4::y>("y");
			//Script::BindSetter<Mat4, decltype(Mat4::y), &Mat4::y>("y=(_)");
			//Script::BindGetter<Mat4, decltype(Mat4::z), &Mat4::z>("z");
			//Script::BindSetter<Mat4, decltype(Mat4::z), &Mat4::z>("z=(_)");
			//Script::BindGetter<Mat4, decltype(Mat4::w), &Mat4::w>("w");
			//Script::BindSetter<Mat4, decltype(Mat4::w), &Mat4::w>("w=(_)");
			Script::BindFunction<decltype(&Mat4::Mul), &Mat4::Mul>(false, "mulMat4(_)");
			Script::BindFunction<decltype(&Mat4::LookAt), &Mat4::LookAt>(true, "lookAt(_,_,_)");
			Script::BindFunction<decltype(&Mat4::Ortho), &Mat4::Ortho>(true, "ortho(_,_,_,_,_,_)");
			Script::BindFunction<decltype(&Mat4::Perspective), &Mat4::Perspective>(true, "perspective(_,_,_,_)");
			Script::BindFunction<decltype(&Mat4::TRS), &Mat4::TRS>(true, "trs(_,_,_)");
		}
		Script::EndClass();
	}
	Script::EndModule();

	Script::BeginModule("graphics");
	{
		Script::BeginClass<TextureFormat, int>("TextureFormat");
		{
			Script::BindEnumVal<TextureFormat, int, TextureFormat::UNKNOWN>("unknown");
			Script::BindEnumVal<TextureFormat, int, TextureFormat::RGBA8_UNORM>("rgba8_unorm");
		}
		Script::EndClass();

		Script::BeginClass<GeomTopology, int>("GeomTopology");
		{
			Script::BindEnumVal<GeomTopology, int, GeomTopology::UNDEFINED>("undefined");
			Script::BindEnumVal<GeomTopology, int, GeomTopology::POINTS>("points");
			Script::BindEnumVal<GeomTopology, int, GeomTopology::LINES>("lines");
			Script::BindEnumVal<GeomTopology, int, GeomTopology::TRIANGLES>("triangles");
		}
		Script::EndClass();

		Script::BeginClass<FaceCull, int>("FaceCull");
		{
			Script::BindEnumVal<FaceCull, int, FaceCull::NONE>("none");
			Script::BindEnumVal<FaceCull, int, FaceCull::CW>("cw");
			Script::BindEnumVal<FaceCull, int, FaceCull::CCW>("ccw");
		}
		Script::EndClass();

		Script::BeginClass<ShaderType, int>("ShaderType");
		{
			Script::BindEnumVal<ShaderType, int, ShaderType::UNKNOWN>("none");
			Script::BindEnumVal<ShaderType, int, ShaderType::VERTEX>("vertex");
			Script::BindEnumVal<ShaderType, int, ShaderType::PIXEL>("pixel");
			Script::BindEnumVal<ShaderType, int, ShaderType::GEOMETRY>("geometry");
			Script::BindEnumVal<ShaderType, int, ShaderType::COMPUTE>("compute");
		}
		Script::EndClass();

		Script::BeginClass<ClearFlags, int>("ClearFlags");
		{
			Script::BindEnumVal<ClearFlags, int, ClearFlags::NONE>("none");
			Script::BindEnumVal<ClearFlags, int, ClearFlags::DEPTH>("depth");
			Script::BindEnumVal<ClearFlags, int, ClearFlags::STENCIL>("stencil");
		}
		Script::EndClass();

		Script::BeginClass<ValueType, int>("ValueType");
		{
			Script::BindEnumVal<ValueType, int, ValueType::UNDEFINED>("undefined");
			Script::BindEnumVal<ValueType, int, ValueType::INT8>("int8");
			Script::BindEnumVal<ValueType, int, ValueType::INT16>("int16");
			Script::BindEnumVal<ValueType, int, ValueType::INT32>("int32");
			Script::BindEnumVal<ValueType, int, ValueType::UINT8>("uint8");
			Script::BindEnumVal<ValueType, int, ValueType::UINT16>("uint16");
			Script::BindEnumVal<ValueType, int, ValueType::UINT32>("uint32");
			Script::BindEnumVal<ValueType, int, ValueType::FLOAT16>("float16");
			Script::BindEnumVal<ValueType, int, ValueType::FLOAT32>("float32");
		}
		Script::EndClass();

		Script::BeginClass<UsageFlags, int>("UsageFlags");
		{
			Script::BindEnumVal<UsageFlags, int, UsageFlags::IMMUTABLE>("immutable");
			Script::BindEnumVal<UsageFlags, int, UsageFlags::DEFAULT>("default");
			Script::BindEnumVal<UsageFlags, int, UsageFlags::DYNAMIC>("dynamic");
		}
		Script::EndClass();

		Script::BeginClass<BindFlags, int>("BindFlags");
		{
			Script::BindEnumVal<BindFlags, int, BindFlags::VERTEX_BUFFER>("vertex");
			Script::BindEnumVal<BindFlags, int, BindFlags::INDEX_BUFFER>("index");
			Script::BindEnumVal<BindFlags, int, BindFlags::UNIFORM_BUFFER>("uniform");
		}
		Script::EndClass();

		Script::BeginClass<CpuAccessFlags, int>("CpuAccessFlags");
		{
			Script::BindEnumVal<CpuAccessFlags, int, CpuAccessFlags::NONE>("none");
			Script::BindEnumVal<CpuAccessFlags, int, CpuAccessFlags::READ>("read");
			Script::BindEnumVal<CpuAccessFlags, int, CpuAccessFlags::WRITE>("write");
		}
		Script::EndClass();

		Script::BeginClass("Graphics");
		{
			Script::BindFunction<decltype(&Graphics::GetColorBufferFormat), &Graphics::GetColorBufferFormat>(true, "getColorBufferFormat()");
			Script::BindFunction<decltype(&Graphics::GetDepthBufferFormat), &Graphics::GetDepthBufferFormat>(true, "getDepthBufferFormat()");

			//Script::BindFunction<decltype(&Graphics::CreateCubemap), &Graphics::CreateCubemap>(true, "createCubemap(_)");
			//Script::BindFunction<decltype(&Graphics::CreateMesh), &Graphics::CreateMesh>(true, "createMesh(_)");
			//
			//Script::BindFunction<decltype(&Graphics::BatchBegin), &Graphics::BatchBegin>(true, "batchBegin()");
			//Script::BindFunction<decltype(&Graphics::BatchInstance), &Graphics::BatchInstance>(true, "batchInstance(_,_)");
			//Script::BindFunction<decltype(&Graphics::BatchDraw), &Graphics::BatchDraw>(true, "batchDraw(_,_)");
			//Script::BindFunction<decltype(&Graphics::BatchEnd), &Graphics::BatchEnd>(true, "batchEnd()");
			//
			//Script::BindFunction<decltype(&Graphics::DrawBegin), &Graphics::DrawBegin>(true, "drawBegin(_)");
			//Script::BindFunction<decltype(&Graphics::DrawSetFloat), &Graphics::DrawSetFloat>(true, "drawSetFloat(_,_)");
			//Script::BindFunction<decltype(&Graphics::DrawSetVec2), &Graphics::DrawSetVec2>(true, "drawSetVec2(_,_)");
			//Script::BindFunction<decltype(&Graphics::DrawSetVec3), &Graphics::DrawSetVec3>(true, "drawSetVec3(_,_)");
			//Script::BindFunction<decltype(&Graphics::DrawSetVec4), &Graphics::DrawSetVec4>(true, "drawSetVec4(_,_)");
			//Script::BindFunction<decltype(&Graphics::DrawSetMat4), &Graphics::DrawSetMat4>(true, "drawSetMat4(_,_)");
			//Script::BindFunction<decltype(&Graphics::DrawBindTexture2D), &Graphics::DrawBindTexture2D>(true, "drawBindTexture(_,_,_)");
			//Script::BindFunction<decltype(&Graphics::DrawBindCubemap), &Graphics::DrawBindCubemap>(true, "drawBindCubemap(_,_,_)");
			//Script::BindFunction<decltype(&Graphics::DrawEnd), &Graphics::DrawEnd>(true, "drawEnd(_)");
			//
			//Script::BindFunction<decltype(&Graphics::ConvoluteEnvMap), &Graphics::ConvoluteEnvMap>(true, "convoluteEnvMap(_,_,_)");
			//Script::BindFunction<decltype(&Graphics::PrefilterEnvMap), &Graphics::PrefilterEnvMap>(true, "prefilterEnvMap(_,_,_)");
			//Script::BindFunction<decltype(&Graphics::GenBrdfLut), &Graphics::GenBrdfLut>(true, "genBrdfLut(_,_)");
			//
			//Script::BindFunction<decltype(&Graphics::DrawScreen), &Graphics::DrawScreen>(true, "drawScreen(_,_)");
			//Script::BindFunction<decltype(&Graphics::DrawSkybox), &Graphics::DrawSkybox>(true, "drawSkybox(_,_,_,_)");
		}
		Script::EndClass();

		Script::BeginResourceClass<Shader>("Shader");
		{
			Script::BindFunction<decltype(&Shader::GetSource), &Shader::GetSource>(false, "source");
		}
		Script::EndClass();

		Script::BeginResourceClass<Texture>("Texture");
		{
		}
		Script::EndClass();

		Script::BeginResourceClass<Material>("Material");
		{
		}
		Script::EndClass();

		Script::BeginResourceClass<Mesh>("Mesh");
		{
		}
		Script::EndClass();
	}
	Script::EndModule();

	Script::BeginModule("ecs");
	{
		// Disable constructor from wren
		Script::BeginClass<Entity>("Entity");
		{
			// This is commented as it should never be allowed to be called
			// from wren, this functionality is wrapped around GameObjectBase.
			//Script::BindFunction<decltype(&EntityManager::CreateEntity), &EntityManager::CreateEntity>(true, "create()");
			
			Script::BindFunction<decltype(&Entity::Invalid), &Entity::Invalid>(true, "invalid");

			//Script::BindFunction<decltype(&Entity::GetId), &Entity::GetId>(false, "id");
			Script::BindFunction<decltype(&Entity::IsValid), &Entity::IsValid>(false, "isValid");
			//Script::BindFunction<decltype(&Entity::GetComponentMask), &Entity::GetComponentMask>(false, "getComponentMask()");
			//Script::BindFunction<decltype(&Entity::HasComponents), &Entity::HasComponents>(false, "hasComponents()");
			Script::BindCFunction(false, "hasComponent(_)", EntityHasComponent);
			Script::BindCFunction(false, "addComponent(_)", EntityAddComponent);
			Script::BindCFunction(false, "getComponent(_)", EntityGetComponent);
			Script::BindCFunction(false, "removeComponent(_)", EntityRemoveComponent);
			Script::BindFunction<decltype(&Entity::Destroy), &Entity::Destroy>(false, "destroy()");
		}
		Script::EndClass();
	}
	Script::EndModule();

	Script::BeginModule("framework");
	{
		Script::BeginClass<GameObjectBase>("GameObjectBase", GameObjectBaseConstruct, GameObjectBaseFinalize);
		{
			Script::BindFunction<decltype(&GameObjectBase::GetEntity), &GameObjectBase::GetEntity>(false, "entity");
		}
		Script::EndClass();

		Script::BeginClass("GameObject");
		{
			Script::BindCFunction(true, "register(_)", RegisterGameObject);
		}
		Script::EndClass();

		Script::BeginComponentClass<Transform>("Transform");
		{
			Script::BindFunction<decltype(&Transform::GetName), &Transform::GetName>(false, "name");
			Script::BindFunction<decltype(&Transform::SetName), &Transform::SetName>(false, "name=(_)");
			Script::BindFunction<decltype(&Transform::GetPosition), &Transform::GetPosition>(false, "position");
			Script::BindFunction<decltype(&Transform::SetPosition), &Transform::SetPosition>(false, "position=(_)");
			Script::BindFunction<decltype(&Transform::GetRotation), &Transform::GetRotation>(false, "rotation");
			Script::BindFunction<decltype(&Transform::SetRotation), &Transform::SetRotation>(false, "rotation=(_)");
			Script::BindFunction<decltype(&Transform::GetScale), &Transform::GetScale>(false, "scale");
			Script::BindFunction<decltype(&Transform::SetScale), &Transform::SetScale>(false, "scale=(_)");
		}
		Script::EndClass();

		Script::BeginComponentClass<Camera>("Camera");
		{
			Script::BindFunction<decltype(&Camera::GetFov), &Camera::GetFov>(false, "fov");
			Script::BindFunction<decltype(&Camera::SetFov), &Camera::SetFov>(false, "fov=(_)");
			Script::BindFunction<decltype(&Camera::GetAspect), &Camera::GetAspect>(false, "aspect");
			Script::BindFunction<decltype(&Camera::SetAspect), &Camera::SetAspect>(false, "aspect=(_)");
			Script::BindFunction<decltype(&Camera::GetZNear), &Camera::GetZNear>(false, "near");
			Script::BindFunction<decltype(&Camera::SetZNear), &Camera::SetZNear>(false, "near=(_)");
			Script::BindFunction<decltype(&Camera::GetZFar), &Camera::GetZFar>(false, "far");
			Script::BindFunction<decltype(&Camera::SetZFar), &Camera::SetZFar>(false, "far=(_)");
		}
		Script::EndClass();

		Script::BeginComponentClass<MeshFilter>("MeshFilter");
		{
			Script::BindFunction<decltype(&MeshFilter::GetMesh), &MeshFilter::GetMesh>(false, "mesh");
			Script::BindFunction<decltype(&MeshFilter::SetMesh), &MeshFilter::SetMesh>(false, "mesh=(_)");
		}
		Script::EndClass();

		Script::BeginComponentClass<MeshRenderer>("MeshRenderer");
		{
			Script::BindFunction<decltype(&MeshRenderer::GetMaterial), &MeshRenderer::GetMaterial>(false, "material");
			Script::BindFunction<decltype(&MeshRenderer::SetMaterial), &MeshRenderer::SetMaterial>(false, "material=(_)");
		}
		Script::EndClass();
	}
	Script::EndModule();
}

void Script::RegisterClass(TypeId typeId)
{
	if (s_foreignClassRegistry.Find(typeId) == s_foreignClassRegistry.end())
	{
		ScriptClassInfo info;
		info.moduleName = s_moduleName;
		info.className = s_className;
		info.typeId = typeId;

		s_foreignClassRegistry.Insert(typeId, info);
	}
}

const ScriptClassInfo& Script::GetClassInfo(TypeId typeId)
{
	auto it = s_foreignClassRegistry.Find(typeId);
	ENGINE_ASSERT(it != s_foreignClassRegistry.end(), "Class is not registered!");
	return it->value;
}

void Script::SetClass(WrenVM* vm, int slot, TypeId typeId)
{
	const auto& info = Script::GetClassInfo(typeId);

	wrenEnsureSlots(vm, slot + 1);
	wrenGetVariable(vm, info.moduleName, info.className, slot);

	// TODO: Test this
	//auto it = s_foreignClassRegistry.find(typeId);
	//ENGINE_ASSERT(it != s_foreignClassRegistry.end(), "Class is not registered!");
	//const auto& info = it->second;
	//wrenSetSlotHandle(vm, slot, info.handle);
}

void Script::RegisterConstructor(SizeType arity, const char* signature, WrenForeignMethodFn func)
{
	const SizeType hash = GetClassHash(s_moduleName, s_className);
	s_foreignConstructors.Insert(hash, func);
}

void Script::RegisterDestructor(WrenFinalizerFn func)
{
	const SizeType hash = GetClassHash(s_moduleName, s_className);
	s_foreignDestructors.Insert(hash, func);
}

void Script::RegisterFunction(bool isStatic, const char* signature, WrenForeignMethodFn func)
{
	const SizeType hash = GetMethodHash(s_moduleName, s_className, isStatic, signature);
	s_foreignMethods.Insert(hash, func);
}

void Script::EnsureSlots(WrenVM* vm, int numSlots)
{
	wrenEnsureSlots(vm, numSlots);
}

bool ScriptArg<bool>::Get(WrenVM* vm, int slot) { return wrenGetSlotBool(vm, slot); }
void ScriptArg<bool>::Set(WrenVM* vm, int slot, bool val) { wrenSetSlotBool(vm, slot, val); }

int ScriptArg<int>::Get(WrenVM* vm, int slot) { return static_cast<int>(wrenGetSlotDouble(vm, slot)); }
void ScriptArg<int>::Set(WrenVM* vm, int slot, int val) { wrenSetSlotDouble(vm, slot, static_cast<double>(val)); }

unsigned ScriptArg<unsigned>::Get(WrenVM* vm, int slot) { return static_cast<unsigned>(wrenGetSlotDouble(vm, slot)); }
void ScriptArg<unsigned>::Set(WrenVM* vm, int slot, unsigned val) { wrenSetSlotDouble(vm, slot, static_cast<double>(val)); }

float ScriptArg<float>::Get(WrenVM* vm, int slot) { return static_cast<float>(wrenGetSlotDouble(vm, slot)); }
void ScriptArg<float>::Set(WrenVM* vm, int slot, float val) { wrenSetSlotDouble(vm, slot, static_cast<double>(val)); }

double ScriptArg<double>::Get(WrenVM* vm, int slot) { return wrenGetSlotDouble(vm, slot); }
void ScriptArg<double>::Set(WrenVM* vm, int slot, double val) { wrenSetSlotDouble(vm, slot, val); }

const char* ScriptArg<const char*>::Get(WrenVM* vm, int slot) { return wrenGetSlotString(vm, slot); }
void ScriptArg<const char*>::Set(WrenVM* vm, int slot, const char* val) { wrenSetSlotString(vm, slot, val); }

String ScriptArg<String>::Get(WrenVM* vm, int slot) { return String(wrenGetSlotString(vm, slot)); }
void ScriptArg<String>::Set(WrenVM* vm, int slot, const String& val) { wrenSetSlotString(vm, slot, val.c_str()); }

String ScriptArg<String&>::Get(WrenVM* vm, int slot) { return String(wrenGetSlotString(vm, slot)); }
void ScriptArg<String&>::Set(WrenVM* vm, int slot, const String& val) { wrenSetSlotString(vm, slot, val.c_str()); }

String ScriptArg<const String&>::Get(WrenVM* vm, int slot) { return String(wrenGetSlotString(vm, slot)); }
void ScriptArg<const String&>::Set(WrenVM* vm, int slot, const String& val) { wrenSetSlotString(vm, slot, val.c_str()); }

void* ScriptArg<void*>::Get(WrenVM* vm, int slot) { return wrenGetSlotForeign(vm, slot); }
void* ScriptArg<void*>::Set(WrenVM* vm, int slot, int classSlot, SizeType size) { return wrenSetSlotNewForeign(vm, slot, classSlot, size); }
int ScriptArg<void*>::GetListCount(WrenVM* vm, int slot) { return wrenGetListCount(vm, slot); }
void ScriptArg<void*>::GetListElement(WrenVM* vm, int listSlot, int index, int elementSlot) { wrenGetListElement(vm, listSlot, index, elementSlot); }