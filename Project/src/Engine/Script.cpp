#include "Engine/Script.hpp"
#include "Engine/Time.hpp"
#include "Engine/Window.hpp"
#include "Engine/Input.hpp"
#include "Engine/Data.hpp"
#include "Engine/Graphics.hpp"
#include "Engine/Profiler.hpp"
#include "Engine/File.hpp"
#include "Engine/Math.hpp"
#include "Engine/Ecs.hpp"
#include "Engine/Systems/Renderer.hpp"
#include "Engine/Components/Transform.hpp"
#include "Engine/Components/Material.hpp"

#include <wren.hpp>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <functional>

extern "C" {
#include "wren_opt_meta.h"
#include "wren_opt_random.h"
}

extern "C" {
#include "core_wren.h"
#include "device_wren.h"
#include "math_wren.h"
#include "ecs_wren.h"
#include "audio_wren.h"
#include "graphics_wren.h"
#include "physics_wren.h"
}

using namespace Engine;

static WrenVM* s_vm;
static WrenHandle* s_gameClass = nullptr;
static WrenHandle* s_configMethod = nullptr;
static WrenHandle* s_initMethod = nullptr;
static WrenHandle* s_updateMethod = nullptr;
static WrenHandle* s_renderMethod = nullptr;

static bool s_initialized = false;
static bool s_error = false;

static const char* s_moduleName = nullptr;
static const char* s_className = nullptr;

static std::unordered_map<std::size_t, WrenForeignMethodFn> s_foreignMethods;
static std::unordered_map<std::size_t, WrenForeignMethodFn> s_foreignConstructors;
static std::unordered_map<std::size_t, WrenFinalizerFn> s_foreignDestructors;
static std::unordered_map<std::string, std::string> s_modules;

static std::size_t GetClassHash(const char* moduleName, const char* className)
{
	static std::hash<std::string> s_strHash;
	return s_strHash(moduleName)
		^ s_strHash(className);
}

static std::size_t GetMethodHash(const char* moduleName, const char* className, bool isStatic, const char* signature)
{
	static std::hash<std::string> s_strHash;
	return s_strHash(moduleName)
		^ s_strHash(className)
		^ s_strHash(isStatic ? "s" : "")
		^ s_strHash(signature);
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

static WrenForeignMethodFn WrenBindForeignMethod(WrenVM* vm, const char* moduleName, const char* className, bool isStatic, const char* signature)
{
	if (std::strcmp(moduleName, "random") == 0)
		return nullptr;
	if (std::strcmp(moduleName, "meta") == 0)
		return nullptr;

	const std::size_t hash = GetMethodHash(moduleName, className, isStatic, signature);
	const auto it = s_foreignMethods.find(hash);
	if (it == s_foreignMethods.end())
		return nullptr;
	return it->second;
}

static WrenForeignClassMethods WrenBindForeignClass(WrenVM* vm, const char* moduleName, const char* className)
{
	if (std::strcmp(moduleName, "random") == 0)
		return WrenForeignClassMethods { nullptr, nullptr };
	if (std::strcmp(moduleName, "meta") == 0)
		return WrenForeignClassMethods{ nullptr, nullptr };

	WrenForeignClassMethods methods;
	methods.allocate = nullptr;
	methods.finalize = nullptr;

	const std::size_t hash = GetClassHash(moduleName, className);
	{
		const auto it = s_foreignConstructors.find(hash);
		if (it != s_foreignConstructors.end())
			methods.allocate = it->second;
	}
	{
		const auto it = s_foreignDestructors.find(hash);
		if (it != s_foreignDestructors.end())
			methods.finalize = it->second;
	}

	return methods;
}

#define WREN_MODULE(module, func) if (strcmp(name, #module) == 0) { res.source = func; return res; }
#define ENGINE_MODULE(module) if (strcmp(name, #module) == 0) { res.source = module##_wren_data; return res; }

static WrenLoadModuleResult WrenLoadModule(WrenVM* vm, const char* name)
{
	WrenLoadModuleResult res{};

	WREN_MODULE(meta, wrenMetaSource());
	WREN_MODULE(random, wrenRandomSource());

	ENGINE_MODULE(core);
	ENGINE_MODULE(device);
	ENGINE_MODULE(math);
	ENGINE_MODULE(ecs);
	ENGINE_MODULE(audio);
	ENGINE_MODULE(graphics);
	ENGINE_MODULE(physics);

	std::string moduleName = name;
	if (s_modules.find(moduleName) == s_modules.end())
	{
		std::string filepath;
		if (!File::Find("[assets]", std::string(name) + ".wren", filepath))
		{
			Log::Error("Module '{}' can not be found!", name);
			return res;
		}

		std::string moduleSrc = File::ReadTextFile(filepath);
		s_modules.insert(std::make_pair(moduleName, moduleSrc));
	}

	res.source = s_modules[moduleName].c_str();
	return res;
}

void Script::CreateVm()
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

		s_error = true;
	};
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

	s_foreignMethods.clear();
}

void Script::Configure()
{
	const std::string gameSrc = File::ReadTextFile("[assets]/game.wren");
	switch (wrenInterpret(s_vm, "game", gameSrc.c_str()))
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

void Script::BindApi()
{
	Script::BeginModule("core");
	{
		Script::BeginClass<DataTarget, int>("DataTarget");

		Script::BeginClass("Data");
		{
			Script::BindFunction<decltype(&Data::GetBool), &Data::GetBool>(true, "getBool(_,_)");
			Script::BindFunction<decltype(&Data::GetInt), &Data::GetInt>(true, "getInt(_,_)");
			Script::BindFunction<decltype(&Data::GetUInt), &Data::GetUInt>(true, "getUInt(_,_)");
			Script::BindFunction<decltype(&Data::GetFloat), &Data::GetFloat>(true, "getFloat(_,_)");
			Script::BindFunction<decltype(&Data::GetDouble), &Data::GetDouble>(true, "getDouble(_,_)");
			Script::BindFunction<decltype(&Data::GetString), &Data::GetString>(true, "getString(_,_)");

			Script::BindFunction<decltype(&Data::GetSetBool), &Data::GetSetBool>(true, "getSetBool(_,_,_)");
			Script::BindFunction<decltype(&Data::GetSetInt), &Data::GetSetInt>(true, "getSetInt(_,_,_)");
			Script::BindFunction<decltype(&Data::GetSetUInt), &Data::GetSetUInt>(true, "getSetUInt(_,_,_)");
			Script::BindFunction<decltype(&Data::GetSetFloat), &Data::GetSetFloat>(true, "getSetFloat(_,_,_)");
			Script::BindFunction<decltype(&Data::GetSetDouble), &Data::GetSetDouble>(true, "getSetDouble(_,_,_)");
			Script::BindFunction<decltype(&Data::GetSetString), &Data::GetSetString>(true, "getSetString(_,_,_)");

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

		Script::BeginClass("Time");
		{
			Script::BindFunction<decltype(&Time::GetDeltaTime), &Time::GetDeltaTime>(true, "deltaTime");
			Script::BindFunction<decltype(&Time::GetTime), &Time::GetTime>(true, "time");
		}
		Script::EndClass();

		Script::BeginClass("File");
		{
			Script::BindFunction<decltype(&File::ReadTextFile), &File::ReadTextFile>(true, "readTextFile(_)");
			Script::BindFunction<decltype(&File::WriteTextFile), &File::WriteTextFile>(true, "writeTextFile(_,_)");
			Script::BindFunction<decltype(&File::Exists), &File::Exists>(true, "exists(_)");
		}
		Script::EndClass();
	}
	Script::EndModule();

	Script::BeginModule("device");
	{

		Script::BeginClass<GamepadButton, int>("GamepadButton");
		Script::BeginClass<GamepadAxis, int>("GamepadAxis");
		Script::BeginClass<MouseButton, int>("MouseButton");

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
			Script::BindFunction<decltype(&Mat4::LookAt), &Mat4::LookAt>(true, "lookAt(_,_,_)");
			Script::BindFunction<decltype(&Mat4::Ortho), &Mat4::Ortho>(true, "ortho(_,_,_,_,_,_)");
			Script::BindFunction<decltype(&Mat4::Perspective), &Mat4::Perspective>(true, "perspective(_,_,_,_)");
			Script::BindFunction<decltype(&Mat4::TRS), &Mat4::TRS>(true, "trs(_,_,_)");
		}
		Script::EndClass();
	}
	Script::EndModule();

	Script::BeginModule("ecs");
	{
		Script::BeginClass<Entity>("Entity");
		{
			//Script::BindFunction<decltype(&Entity::GetId), &Entity::GetId>(false, "id");
			Script::BindFunction<decltype(&Entity::IsValid), &Entity::IsValid>(false, "isValid");
			Script::BindFunction<decltype(&Entity::Destroy), &Entity::Destroy>(false, "destroy()");
		}
		Script::EndClass();
	}
	Script::EndModule();

	Script::BeginModule("graphics");
	{
		Script::BeginClass<Resource<ShaderData>, const std::string&>("ShaderResource");
		{
			Script::BindFunction<decltype(&Resource<ShaderData>::GetFilename), &Resource<ShaderData>::GetFilename>(false, "filename");
			//Script::BindFunction<decltype(&Resource<ShaderData>::GetHash), &Resource<ShaderData>::GetHash>(false, "hash");
			Script::BindFunction<decltype(&Resource<ShaderData>::IsValid), &Resource<ShaderData>::IsValid>(false, "isValid");
			Script::BindFunction<decltype(&Resource<ShaderData>::IsLoaded), &Resource<ShaderData>::IsLoaded>(false, "isLoaded");
			//Script::BindFunction<decltype(&Resource<ShaderData>::GetData), &Resource<ShaderData>::GetData>(false, "data");
			Script::BindFunction<decltype(&Resource<ShaderData>::Load), &Resource<ShaderData>::Load>(false, "load()");
			Script::BindFunction<decltype(&Resource<ShaderData>::Unload), &Resource<ShaderData>::Unload>(false, "unload()");
		}
		Script::EndClass();

		Script::BeginClass<Resource<TextureData>, const std::string&>("TextureResource");
		{
			Script::BindFunction<decltype(&Resource<TextureData>::GetFilename), &Resource<TextureData>::GetFilename>(false, "filename");
			//Script::BindFunction<decltype(&Resource<TextureData>::GetHash), &Resource<TextureData>::GetHash>(false, "hash");
			Script::BindFunction<decltype(&Resource<TextureData>::IsValid), &Resource<TextureData>::IsValid>(false, "isValid");
			Script::BindFunction<decltype(&Resource<TextureData>::IsLoaded), &Resource<TextureData>::IsLoaded>(false, "isLoaded");
			//Script::BindFunction<decltype(&Resource<TextureData>::GetData), &Resource<TextureData>::GetData>(false, "data");
			Script::BindFunction<decltype(&Resource<TextureData>::Load), &Resource<TextureData>::Load>(false, "load()");
			Script::BindFunction<decltype(&Resource<TextureData>::Unload), &Resource<TextureData>::Unload>(false, "unload()");
		}
		Script::EndClass();

		Script::BeginClass<Resource<ModelData>, const std::string&>("ModelResource");
		{
			Script::BindFunction<decltype(&Resource<ModelData>::GetFilename), &Resource<ModelData>::GetFilename>(false, "filename");
			//Script::BindFunction<decltype(&Resource<ModelData>::GetHash), &Resource<ModelData>::GetHash>(false, "hash");
			Script::BindFunction<decltype(&Resource<ModelData>::IsValid), &Resource<ModelData>::IsValid>(false, "isValid");
			Script::BindFunction<decltype(&Resource<ModelData>::IsLoaded), &Resource<ModelData>::IsLoaded>(false, "isLoaded");
			//Script::BindFunction<decltype(&Resource<ModelData>::GetData), &Resource<ModelData>::GetData>(false, "data");
			Script::BindFunction<decltype(&Resource<ModelData>::Load), &Resource<ModelData>::Load>(false, "load()");
			Script::BindFunction<decltype(&Resource<ModelData>::Unload), &Resource<ModelData>::Unload>(false, "unload()");
		}
		Script::EndClass();

		Script::BeginClass<Primitive, int>("Primitive");

		Script::EndClass();

		Script::BeginClass("Graphics");
		{
			Script::BindFunction<decltype(&Graphics::LoadShader), &Graphics::LoadShader>(true, "loadShader(_)");
			Script::BindFunction<decltype(&Graphics::LoadTexture), &Graphics::LoadTexture>(true, "loadTexture(_)");
			Script::BindFunction<decltype(&Graphics::LoadModel), &Graphics::LoadModel>(true, "loadModel(_)");

			Script::BindFunction<decltype(&Graphics::BatchBegin), &Graphics::BatchBegin>(true, "batchBegin()");
			Script::BindFunction<decltype(&Graphics::BatchInstance), &Graphics::BatchInstance>(true, "batchInstance(_,_)");
			Script::BindFunction<decltype(&Graphics::BatchDraw), &Graphics::BatchDraw>(true, "batchDraw(_,_)");
			Script::BindFunction<decltype(&Graphics::BatchEnd), &Graphics::BatchEnd>(true, "batchEnd()");
			
			Script::BindFunction<decltype(&Graphics::DrawBegin), &Graphics::DrawBegin>(true, "drawBegin(_)");
			Script::BindFunction<decltype(&Graphics::DrawSetFloat), &Graphics::DrawSetFloat>(true, "drawSetFloat(_,_)");
			Script::BindFunction<decltype(&Graphics::DrawSetVec2), &Graphics::DrawSetVec2>(true, "drawSetVec2(_,_)");
			Script::BindFunction<decltype(&Graphics::DrawSetVec3), &Graphics::DrawSetVec3>(true, "drawSetVec3(_,_)");
			Script::BindFunction<decltype(&Graphics::DrawSetVec4), &Graphics::DrawSetVec4>(true, "drawSetVec4(_,_)");
			Script::BindFunction<decltype(&Graphics::DrawSetMat4), &Graphics::DrawSetMat4>(true, "drawSetMat4(_,_)");
			Script::BindFunction<decltype(&Graphics::DrawEnd), &Graphics::DrawEnd>(true, "drawEnd(_)");
		}
		Script::EndClass();
	}
	Script::EndModule();
}

static std::unordered_map<std::size_t, std::pair<const char*, const char*>> s_classRegistry;

void Script::RegisterClass(std::size_t classId)
{
	if (s_classRegistry.find(classId) == s_classRegistry.end())
		s_classRegistry.insert(std::make_pair(classId, std::make_pair(s_moduleName, s_className)));
}

const std::pair<const char*, const char*>& Script::GetClassInfo(std::size_t classId)
{
	auto it = s_classRegistry.find(classId);
	ASSERT(it != s_classRegistry.end(), "Class is not registered!");
	return it->second;
}

void Script::SetClass(WrenVM* vm, int slot, std::size_t classId)
{
	const auto& info = Script::GetClassInfo(classId);

	wrenEnsureSlots(vm, slot + 1);
	wrenGetVariable(vm, info.first, info.second, slot);
}

void Script::RegisterConstructor(std::size_t arity, const char* signature, WrenForeignMethodFn func)
{
	const std::size_t hash = GetClassHash(s_moduleName, s_className);
	s_foreignConstructors.insert(std::make_pair(hash, func));
}

void Script::RegisterDestructor(WrenFinalizerFn func)
{
	const std::size_t hash = GetClassHash(s_moduleName, s_className);
	s_foreignDestructors.insert(std::make_pair(hash, func));
}

void Script::RegisterFunction(bool isStatic, const char* signature, WrenForeignMethodFn func)
{
	const std::size_t hash = GetMethodHash(s_moduleName, s_className, isStatic, signature);
	s_foreignMethods.insert(std::make_pair(hash, func));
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

std::string ScriptArg<std::string>::Get(WrenVM* vm, int slot) { return std::string(wrenGetSlotString(vm, slot)); }
void ScriptArg<std::string>::Set(WrenVM* vm, int slot, const std::string& val) { wrenSetSlotString(vm, slot, val.c_str()); }

std::string ScriptArg<std::string&>::Get(WrenVM* vm, int slot) { return std::string(wrenGetSlotString(vm, slot)); }
void ScriptArg<std::string&>::Set(WrenVM* vm, int slot, const std::string& val) { wrenSetSlotString(vm, slot, val.c_str()); }

std::string ScriptArg<const std::string&>::Get(WrenVM* vm, int slot) { return std::string(wrenGetSlotString(vm, slot)); }
void ScriptArg<const std::string&>::Set(WrenVM* vm, int slot, const std::string& val) { wrenSetSlotString(vm, slot, val.c_str()); }

void* ScriptArg<void*>::Get(WrenVM* vm, int slot) { return wrenGetSlotForeign(vm, slot); }
void* ScriptArg<void*>::Set(WrenVM* vm, int slot, int classSlot, std::size_t size) { return wrenSetSlotNewForeign(vm, slot, classSlot, size); }
int ScriptArg<void*>::GetListCount(WrenVM* vm, int slot) { return wrenGetListCount(vm, slot); }
void ScriptArg<void*>::GetListElement(WrenVM* vm, int listSlot, int index, int elementSlot) { wrenGetListElement(vm, listSlot, index, elementSlot); }