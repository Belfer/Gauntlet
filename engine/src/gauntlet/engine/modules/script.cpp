#include "gauntlet/engine/modules/script.hpp"
#include "gauntlet/engine/modules/script_debug.hpp"
#include "gauntlet/engine/modules/network_script.hpp"

#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/time.hpp"
#include "gauntlet/engine/core/input.hpp"
#include "gauntlet/engine/core/input_map.hpp"
#include "gauntlet/engine/core/data.hpp"
#include "gauntlet/engine/core/profiler.hpp"
#include "gauntlet/engine/core/benchmark.hpp"
#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/math.hpp"
#include "gauntlet/engine/core/ecs.hpp"
#include "gauntlet/engine/containers/string.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"

#include "gauntlet/engine/modules/audio.hpp"
#include "gauntlet/engine/modules/graphics.hpp"
#include "gauntlet/engine/modules/physics.hpp"
#include "gauntlet/engine/modules/navigation.hpp"
#include "gauntlet/engine/modules/window.hpp"

// TODO: Framework bindings should be handled outside of Engine
#include <chrono>
#include <gauntlet/framework/components/animator.hpp>
#include <gauntlet/framework/components/attributes.hpp>
#include <gauntlet/framework/components/audio_listener.hpp>
#include <gauntlet/framework/components/audio_source.hpp>
#include <gauntlet/framework/components/camera.hpp>
#include <gauntlet/framework/components/character_controller.hpp>
#include <gauntlet/framework/components/collider.hpp>
#include <gauntlet/framework/components/light.hpp>
#include <gauntlet/framework/components/mesh_filter.hpp>
#include <gauntlet/framework/components/mesh_renderer.hpp>
#include <gauntlet/framework/components/rigidbody.hpp>
#include <gauntlet/framework/components/spline.hpp>
#include <gauntlet/framework/components/transform.hpp>
#include <gauntlet/framework/systems/renderer.hpp>
#include <gauntlet/framework/systems/render_context.hpp>
#include <gauntlet/framework/resources/material.hpp>
#include <gauntlet/framework/resources/data_asset.hpp>
#include <gauntlet/framework/systems/dynamics.hpp>
#include <gauntlet/framework/systems/acoustics.hpp>
#include <gauntlet/framework/systems/particles.hpp>
#include <gauntlet/framework/components/particle_system.hpp>
#include <gauntlet/framework/systems/ui.hpp>
#include <gauntlet/framework/gameobject.hpp>

#include <cstdio>
#include <cstring>
#include <algorithm>
#include <functional>

extern "C" {
#include <wren.h>
#include <wren_vm.h>

#include <wren_opt_meta.h>
#include <wren_opt_random.h>
}

// A material made or loaded from Wren. Materials made with Material.new(shader) live only in memory.
struct ScriptMaterial
{
	ScriptMaterial() = default;
	explicit ScriptMaterial(const String& shaderPath)
	{
		static u32 s_count = 0;
		ResourceOwnerScope owner("Scripts");	// for the editor's resource view
		Material material;
		material.SetShader(Resource<Shader>(shaderPath));
		res = Resource<Material>::Create(material, "Script material " + std::to_string(++s_count) + " (" + shaderPath + ")");
	}
	Resource<Material> res;
};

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
static WrenHandle* s_goEntityMethod = nullptr;
static WrenHandle* s_goStartMethod = nullptr;
static WrenHandle* s_goUpdateMethod = nullptr;

// Render pipelines: Wren classes extending RenderPipeline, by name.
static HashMap<String, WrenHandle*> s_pipelineClasses;
static HashMap<String, WrenHandle*> s_dataAssetClasses;	// DataAsset subclasses by name
static WrenHandle* s_pipelineInstance = nullptr;
static String s_pipelineInstanceName;
static WrenHandle* s_pipelineNewMethod = nullptr;
static WrenHandle* s_pipelineRenderMethod = nullptr;
static WrenHandle* s_renderContextClass = nullptr;
static String s_pipelineMissingWarned;

static bool s_initialized = false;
static bool s_error = false;

// Wren binding context state
static const char* s_moduleName = nullptr;
static const char* s_className = nullptr;

struct NativeBase
{
	String name;
	NativeSubclassFn onSubclass;
	List<String> subclasses;
	List<const void*> seen; // a class imported by other modules is found once per module
};
static List<NativeBase> s_nativeBases;

// Wren storage for module code sources
static HashMap<String, String> s_wrenModulesSource;

// Reflection mappings utility
static HashMap<SizeType, WrenForeignMethodFn> s_foreignMethods;
static HashMap<SizeType, WrenForeignMethodFn> s_foreignConstructors;
static HashMap<SizeType, WrenFinalizerFn> s_foreignDestructors;

static HashMap<TypeId, ScriptClassInfo> s_foreignClassRegistry;
static HashMap<u32, TypeId> s_wrenTypeIdMap;

// Extra mappings for specialized template classes
//static HashMap<TypeId, ResourceClassWrapper> s_resourceClassWrappers;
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
	const auto it = s_foreignMethods.find(hash);
	if (it == s_foreignMethods.end())
		return nullptr;
	return it->second;
}

static WrenForeignMethodFn WrenAllocate(const SizeType classHash)
{
	const auto it = s_foreignConstructors.find(classHash);
	if (it != s_foreignConstructors.end())
		return it->second;
	return nullptr;
}

static WrenFinalizerFn WrenFinalizer(const SizeType classHash)
{
	const auto it = s_foreignDestructors.find(classHash);
	if (it != s_foreignDestructors.end())
		return it->second;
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

static WrenLoadModuleResult WrenLoadModule(WrenVM* vm, const char* name)
{
	WrenLoadModuleResult res{};

	if (strcmp(name, "meta") == 0)
		return res;
	if (strcmp(name, "random") == 0)
		return res;

	String moduleName = name;
	if (s_wrenModulesSource.find(moduleName) == s_wrenModulesSource.end())
	{
		String filepath;
		if (!File::Find("[assets]", String(name) + ".wren", filepath))
		{
			GAUNTLET_LOGE("Module '{}' can not be found!", name);
			return res;
		}

		String moduleSrc = File::ReadTextFile(filepath);
		s_wrenModulesSource.insert(std::make_pair(moduleName, moduleSrc));
		ScriptDebug::NoteModule(name, filepath, true);
	}

	res.source = s_wrenModulesSource[moduleName].c_str();
	return res;
}

static void WrenWrite(WrenVM* vm, const char* text)
{
	if (strcmp(text, "\n") == 0)
		return;

	Log::Print(LogLevel::LOG_INFO, text);
}

static void WrenError(WrenVM* vm, WrenErrorType errorType, const char* module, const i32 line, const char* msg)
{
	ScriptDebug::OnError((int)errorType, module, line, msg);

	switch (errorType)
	{
	case WREN_ERROR_COMPILE:
		GAUNTLET_LOGE("[Compile: {} line {}] {}", module, line, msg); break;
	case WREN_ERROR_STACK_TRACE:
		GAUNTLET_LOGE("[StackTrace: {} line {}] in {}", module, line, msg); break;
	case WREN_ERROR_RUNTIME:
		GAUNTLET_LOGE("[Runtime] {}", msg); break;
	}

	s_error = true;
}

// Wren's allocator. Scripts make many small, short-lived objects (a Vec3 from each maths
// operation), and every collection frees them all; the C allocator made both slow. Blocks up to
// 256 bytes come from free lists of 16-byte size classes, carved from 64 KB chunks that are kept
// for reuse. A 16-byte header holds the class (and the size of larger blocks, which go to malloc).
namespace WrenHeap
{
	constexpr size_t HEADER = 16;
	constexpr size_t STEP = 16;
	constexpr u32 CLASSES = 16;
	constexpr u8 LARGE = 0xFF;
	constexpr size_t CHUNK = 64 * 1024;

	struct FreeBlock { FreeBlock* next; };
	FreeBlock* s_free[CLASSES] = {};

	void* AllocSmall(u32 c)
	{
		if (!s_free[c])
		{
			const size_t block = HEADER + (c + 1) * STEP;
			u8* chunk = static_cast<u8*>(malloc(CHUNK));
			if (!chunk)
				return nullptr;
			for (size_t at = 0; at + block <= CHUNK; at += block)
			{
				FreeBlock* b = reinterpret_cast<FreeBlock*>(chunk + at);
				b->next = s_free[c];
				s_free[c] = b;
			}
		}
		FreeBlock* b = s_free[c];
		s_free[c] = b->next;
		u8* base = reinterpret_cast<u8*>(b);
		base[0] = (u8)c;
		return base + HEADER;
	}

	size_t Usable(void* p)
	{
		const u8* base = static_cast<u8*>(p) - HEADER;
		if (base[0] == LARGE)
			return *reinterpret_cast<const size_t*>(base + 8);
		return (base[0] + 1) * STEP;
	}

	void Free(void* p)
	{
		u8* base = static_cast<u8*>(p) - HEADER;
		if (base[0] == LARGE)
		{
			free(base);
			return;
		}
		const u8 c = base[0]; // read before the link below overwrites it
		FreeBlock* b = reinterpret_cast<FreeBlock*>(base);
		b->next = s_free[c];
		s_free[c] = b;
	}

	void* Reallocate(void* ptr, size_t newSize, void*)
	{
		if (newSize == 0)
		{
			if (ptr)
				Free(ptr);
			return nullptr;
		}

		size_t usable = 0;
		if (ptr)
		{
			usable = Usable(ptr);
			if (newSize <= usable)
				return ptr;
			u8* base = static_cast<u8*>(ptr) - HEADER;
			if (base[0] == LARGE)
			{
				u8* grown = static_cast<u8*>(realloc(base, HEADER + newSize));
				if (!grown)
					return nullptr;
				*reinterpret_cast<size_t*>(grown + 8) = newSize;
				return grown + HEADER;
			}
		}

		void* q = nullptr;
		if (newSize <= CLASSES * STEP)
			q = AllocSmall((u32)((newSize - 1) / STEP));
		else
		{
			u8* base = static_cast<u8*>(malloc(HEADER + newSize));
			if (!base)
				return nullptr;
			base[0] = LARGE;
			*reinterpret_cast<size_t*>(base + 8) = newSize;
			q = base + HEADER;
		}
		if (ptr && q)
		{
			memcpy(q, ptr, usable < newSize ? usable : newSize);
			Free(ptr);
		}
		return q;
	}
}

void Script::CreateVm()
{
	s_nativeBases.clear();
	s_initialized = false;
	s_error = false;

	WrenConfiguration config;
	wrenInitConfiguration(&config);
	config.writeFn = WrenWrite;
	config.errorFn = WrenError;
	config.bindForeignClassFn = WrenBindForeignClass;
	config.bindForeignMethodFn = WrenBindForeignMethod;
	config.loadModuleFn = WrenLoadModule;
	config.reallocateFn = WrenHeap::Reallocate;
	config.initialHeapSize = 1024LL * 1024 * 32;
	config.minHeapSize = 1024LL * 1024 * 16;
	config.heapGrowthPercent = 80;
	ScriptDebug::ConfigureVm(&config);
	s_vm = wrenNewVM(&config);
	ScriptDebug::OnVmCreated(s_vm);
}

static List<std::function<void(WrenVM*)>> s_vmShutdownHooks;

WrenVM* Script::GetVM()
{
	return s_vm;
}

void Script::AddVmShutdownHook(std::function<void(WrenVM*)> hook)
{
	s_vmShutdownHooks.push_back(std::move(hook));
}

void Script::DestroyVm()
{
	if (s_vm)
	{
		for (auto& hook : s_vmShutdownHooks)
			hook(s_vm);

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

		for (auto& entry : s_dataAssetClasses)
			wrenReleaseHandle(s_vm, entry.second);
		s_dataAssetClasses.clear();
		DataAsset::ClearClasses();
		for (auto& entry : s_pipelineClasses)
			wrenReleaseHandle(s_vm, entry.second);
		s_pipelineClasses.clear();
		s_pipelineInstanceName.clear();
		s_pipelineMissingWarned.clear();

		for (WrenHandle** handle : { &s_goNewMethod, &s_goEntityMethod, &s_goStartMethod, &s_goUpdateMethod,
			&s_pipelineInstance, &s_pipelineNewMethod, &s_pipelineRenderMethod, &s_renderContextClass })
		{
			if (*handle)
			{
				wrenReleaseHandle(s_vm, *handle);
				*handle = nullptr;
			}
		}

		for (auto& it : s_foreignClassRegistry)
		{
			if (it.second.handle)
			{
				wrenReleaseHandle(s_vm, it.second.handle);
				it.second.handle = nullptr;
			}
		}

		wrenFreeVM(s_vm);
		s_vm = nullptr;
		ScriptDebug::OnVmDestroyed();
	}

	s_wrenModulesSource.clear();
	
	s_foreignMethods.clear();
	s_foreignConstructors.clear();
	s_foreignDestructors.clear();

	s_foreignClassRegistry.clear();
	s_wrenTypeIdMap.clear();

	//s_resourceClassWrappers.clear();
	s_componentClassWrappers.clear();
}

static int s_compiledModules = 0; // since the last Configure, for its summary line

static void WrenCompile(WrenVM* vm, const char* name, const char* src)
{
	String moduleName = name;
	if (s_wrenModulesSource.find(moduleName) == s_wrenModulesSource.end())
	{
		switch (wrenInterpret(vm, name, src))
		{
		case WREN_RESULT_COMPILE_ERROR:
			s_error = true;
			GAUNTLET_LOGE("Wren compilation error on module: {}", moduleName);
			break;

		case WREN_RESULT_RUNTIME_ERROR:
			s_error = true;
			GAUNTLET_LOGE("Wren runtime error on module: {}", moduleName);
			break;

		case WREN_RESULT_SUCCESS:
			s_initialized = true;
			++s_compiledModules;
			break;
		}

		String moduleSrc = src;
		s_wrenModulesSource.insert(std::make_pair(moduleName, moduleSrc));
	}
}

#if defined GAUNTLET_DEBUG_BUILD || defined GAUNTLET_EDITOR_BUILD
#define LOAD_ENGINE_MODULE(ModuleName) { const String path = File::GetEngineDir() + "/wren/" #ModuleName ".wren"; ScriptDebug::NoteModule(#ModuleName, path, false); String src = File::ReadTextFile(path); WrenCompile(s_vm, #ModuleName, src.c_str()); }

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
#include "network_wren.h"
}

#define LOAD_ENGINE_MODULE(ModuleName) { WrenCompile(s_vm, #ModuleName, ModuleName##_wren_data); }
#endif

void Script::RegisterNativeBase(const char* baseClassName, NativeSubclassFn onSubclass)
{
	s_nativeBases.push_back({ baseClassName, std::move(onSubclass) });
}

static String ClassName(ObjClass* classObj)
{
	// Metaclass-style names look like "Player metaclass"; keep the first word.
	String name = classObj->name->value;
	return name.substr(0, name.find(' '));
}

// `static isAbstract { true }` marks a base class that shouldn't be registered itself.
// Wren doesn't inherit static methods, so subclasses are unaffected.
static bool IsAbstract(WrenVM* vm, ObjClass* classObj)
{
	static const char* name = "isAbstract";
	const int symbol = wrenSymbolTableFind(&vm->methodNames, name, strlen(name));
	ObjClass* metaclass = classObj->obj.classObj;
	return symbol >= 0 && metaclass != nullptr && symbol < metaclass->methods.count
		&& metaclass->methods.data[symbol].type != METHOD_NONE;
}

// Whether a class was declared in this module, rather than imported into it: some of its
// methods' code belongs to the module that declared it (the rest is inherited).
static bool DeclaredIn(ObjClass* classObj, ObjModule* module)
{
	bool anyBlock = false;
	for (int i = 0; i < classObj->methods.count; i++)
	{
		const Method& method = classObj->methods.data[i];
		if (method.type != METHOD_BLOCK || method.as.closure == nullptr)
			continue;
		anyBlock = true;
		if (method.as.closure->fn->module == module)
			return true;
	}
	return !anyBlock;
}

// Finds every top-level class in every loaded module that extends a native base, and hands it over.
static void RegisterScriptSubclasses(WrenVM* vm)
{
	if (s_nativeBases.empty() || vm->modules == nullptr)
		return;

	ObjMap* modules = vm->modules;
	for (uint32_t m = 0; m < modules->capacity; m++)
	{
		const MapEntry& entry = modules->entries[m];
		if (IS_UNDEFINED(entry.key) || !IS_STRING(entry.key) || !IS_OBJ(entry.value) || AS_OBJ(entry.value)->type != OBJ_MODULE)
			continue;

		ObjModule* module = AS_MODULE(entry.value);
		const String moduleName = AS_STRING(entry.key)->value;

		for (int v = 0; v < module->variables.count; v++)
		{
			const Value value = module->variables.data[v];
			if (!IS_CLASS(value))
				continue;

			ObjClass* classObj = AS_CLASS(value);
			const String className = ClassName(classObj);
			if (IsAbstract(vm, classObj))
				continue;

			for (auto& base : s_nativeBases)
			{
				if (className == base.name)
					continue;

				bool extends = false;
				for (ObjClass* super = classObj->superclass; super != nullptr; super = super->superclass)
				{
					if (ClassName(super) == base.name)
					{
						extends = true;
						break;
					}
				}
				if (!extends)
					continue;

				wrenEnsureSlots(vm, 1);
				wrenSetSlotNull(vm, 0);
				vm->apiStack[0] = value;
				WrenHandle* handle = wrenGetSlotHandle(vm, 0);
				if (DeclaredIn(classObj, module) && std::find(base.seen.begin(), base.seen.end(), (const void*)classObj) == base.seen.end())
				{
					base.seen.push_back(classObj);
					base.subclasses.push_back(moduleName + "." + className);
				}
				base.onSubclass(vm, handle, moduleName, className);
			}
		}
	}
}

void Script::Configure()
{
	const auto compileStart = std::chrono::steady_clock::now();
	s_compiledModules = 0;

	LOAD_ENGINE_MODULE(core);
	LOAD_ENGINE_MODULE(device);
	LOAD_ENGINE_MODULE(math);
	LOAD_ENGINE_MODULE(graphics);
	LOAD_ENGINE_MODULE(physics);
	LOAD_ENGINE_MODULE(audio);
	LOAD_ENGINE_MODULE(ecs);
	LOAD_ENGINE_MODULE(framework);
	LOAD_ENGINE_MODULE(network);

	File::FindEach("[assets]", ".wren",
		[](const String& path, const String& name)
		{
			ScriptDebug::NoteModule(name.c_str(), path, true);
			WrenCompile(s_vm, name.c_str(), File::ReadTextFile(path).c_str());
		});

	// One line for the lot; a module that fails says so itself.
	const double compileMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - compileStart).count();
	GAUNTLET_LOGI("Compiled {} Wren modules in {:.0f} ms", s_compiledModules, compileMs);

	RegisterScriptSubclasses(s_vm);

	for (auto& it : s_foreignClassRegistry)
	{
		auto& info = it.second;

		wrenEnsureSlots(s_vm, 1);
		wrenGetVariable(s_vm, info.moduleName, info.className, 0);
		info.handle = wrenGetSlotHandle(s_vm, 0);
		auto objClass = wrenGetClass(s_vm, info.handle->value);

		s_wrenTypeIdMap.insert(std::make_pair(objClass->name->hash, info.typeId));
	}

	if (s_initialized && !s_error)
	{
		// The project's Game class (game.wren) is optional: without one, only GameObjects run.
		wrenEnsureSlots(s_vm, 1);
		if (wrenHasModule(s_vm, "game") && wrenHasVariable(s_vm, "game", "Game"))
		{
			wrenGetVariable(s_vm, "game", "Game", 0);
			s_gameClass = wrenGetSlotHandle(s_vm, 0);
		}
		else
		{
			GAUNTLET_LOGW("No Game class: add one in game.wren to run code at start-up and every frame.");
		}

		s_configMethod = wrenMakeCallHandle(s_vm, "config()");
		s_initMethod = wrenMakeCallHandle(s_vm, "init()");
		s_updateMethod = wrenMakeCallHandle(s_vm, "update()");
		s_renderMethod = wrenMakeCallHandle(s_vm, "render()");

		s_goNewMethod = wrenMakeCallHandle(s_vm, "new(_)");
		s_goEntityMethod = wrenMakeCallHandle(s_vm, "entity");
		s_goStartMethod = wrenMakeCallHandle(s_vm, "start()");
		s_goUpdateMethod = wrenMakeCallHandle(s_vm, "update()");

		s_pipelineNewMethod = wrenMakeCallHandle(s_vm, "new()");
		s_pipelineRenderMethod = wrenMakeCallHandle(s_vm, "render(_,_)");
		wrenEnsureSlots(s_vm, 1);
		wrenGetVariable(s_vm, "graphics", "RenderContext", 0);
		s_renderContextClass = wrenGetSlotHandle(s_vm, 0);

		if (s_gameClass)
		{
			wrenSetSlotHandle(s_vm, 0, s_gameClass);
			ScriptDebug::Call(s_vm, s_configMethod, false);
		}
	}
}

void Script::Initialize()
{
	if (s_initialized && !s_error && s_gameClass && !ScriptDebug::IsPaused())
	{
		wrenEnsureSlots(s_vm, 1);
		wrenSetSlotHandle(s_vm, 0, s_gameClass);
		ScriptDebug::Call(s_vm, s_initMethod, true);
	}
}

void Script::Shutdown()
{
	DestroyVm();
}

void Script::Update()
{
	PROFILE_FUNCTION_IN(ProfileCategory::SCRIPTS);

	if (s_initialized && !s_error && s_gameClass && !ScriptDebug::IsPaused())
	{
		wrenEnsureSlots(s_vm, 1);
		wrenSetSlotHandle(s_vm, 0, s_gameClass);
		ScriptDebug::Call(s_vm, s_updateMethod, true);
	}
}

void Script::Render()
{
	PROFILE_FUNCTION_IN(ProfileCategory::SCRIPTS);

	if (s_initialized && !s_error && s_gameClass && !ScriptDebug::IsPaused())
	{
		wrenEnsureSlots(s_vm, 1);
		wrenSetSlotHandle(s_vm, 0, s_gameClass);
		ScriptDebug::Call(s_vm, s_renderMethod, true);
	}
}

void Script::CollectGarbage()
{
	PROFILE_FUNCTION_IN(ProfileCategory::SCRIPTS);
	if (!ScriptDebug::IsPaused())
		wrenCollectGarbage(s_vm);
}

bool Script::RenderPipeline(const String& className)
{
	PROFILE_SECTION("Render Pipeline");
	if (!s_vm || !s_initialized || s_error || ScriptDebug::IsPaused() || !s_pipelineRenderMethod || !s_renderContextClass)
		return false;

	auto it = s_pipelineClasses.find(className);
	if (it == s_pipelineClasses.end())
	{
		if (s_pipelineMissingWarned != className)
		{
			GAUNTLET_LOGW("Render pipeline '{}' not found: no Wren class extends RenderPipeline with that name. Using the built-in one.", className);
			s_pipelineMissingWarned = className;
		}
		return false;
	}

	if (!s_pipelineInstance || s_pipelineInstanceName != className)
	{
		if (s_pipelineInstance)
		{
			wrenReleaseHandle(s_vm, s_pipelineInstance);
			s_pipelineInstance = nullptr;
		}

		wrenEnsureSlots(s_vm, 1);
		wrenSetSlotHandle(s_vm, 0, it->second);
		if (!ScriptDebug::Call(s_vm, s_pipelineNewMethod, false) || s_error)
		{
			GAUNTLET_LOGE("Render pipeline '{}' could not be created: it needs a `construct new() {{}}`.", className);
			return false;
		}
		s_pipelineInstance = wrenGetSlotHandle(s_vm, 0);
		s_pipelineInstanceName = className;
		GAUNTLET_LOGI("Render pipeline: {}", className);
	}

	wrenEnsureSlots(s_vm, 3);
	wrenSetSlotHandle(s_vm, 0, s_pipelineInstance);
	wrenSetSlotHandle(s_vm, 1, s_renderContextClass);
	ScriptArg<RenderView&>::Set(s_vm, 2, const_cast<RenderView&>(RenderContext::GetView()));
	return ScriptDebug::Call(s_vm, s_pipelineRenderMethod, false) && !s_error;
}

bool Script::Run(const String& moduleName, const String& source)
{
	return s_vm && wrenInterpret(s_vm, moduleName.c_str(), source.c_str()) == WREN_RESULT_SUCCESS;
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

void Script::ForEachNativeBase(const std::function<void(const String& base, const List<String>& subclasses)>& fn)
{
	for (const auto& base : s_nativeBases)
		fn(base.name, base.subclasses);
}

List<String> Script::GetComponentClassNames()
{
	List<String> names;
	for (const auto& entry : s_componentClassWrappers)
		names.push_back(entry.second.name);
	std::sort(names.begin(), names.end());
	return names;
}

void Script::RegisterComponentClass(TypeId typeId, const ComponentClassWrapper& wrapper)
{
	s_componentClassWrappers.insert(std::make_pair(typeId, wrapper));
}

const ComponentClassWrapper* Script::FindComponentClass(const String& name)
{
	for (const auto& entry : s_componentClassWrappers)
		if (entry.second.name == name)
			return &entry.second;
	return nullptr;
}

const ComponentClassWrapper* Script::FindComponentClass(TypeId typeId)
{
	auto it = s_componentClassWrappers.find(typeId);
	return it != s_componentClassWrappers.end() ? &it->second : nullptr;
}

i32 Script::ComponentOrder(const String& name)
{
	// Where it sits, then what draws it, what moves it, what it gives off; the rest by name after.
	static const char* order[] = { "Transform", "MeshFilter", "MeshRenderer", "Animator", "CharacterController",
		"Collider", "RigidBody", "Attributes", "Light", "Camera", "AudioSource", "AudioListener", "ParticleSystem", "Spline" };
	for (i32 i = 0; i < (i32)(sizeof(order) / sizeof(order[0])); ++i)
		if (name == order[i])
			return i;
	return 1000;
}

static void GetComponentCallInfo(WrenVM* vm, Entity& entity, ComponentClassWrapper& wrapper)
{
	wrenEnsureSlots(vm, 2);
	entity = ScriptArg<Entity&>::Get(vm, 0);

	WrenHandle* handle = wrenGetSlotHandle(vm, 1);
	ObjClass* objClass = wrenGetClass(vm, handle->value);
	wrenReleaseHandle(vm, handle); // called every getComponent; don't leak handles

	auto it = s_wrenTypeIdMap.find(objClass->name->hash);
	GAUNTLET_ASSERT(it != s_wrenTypeIdMap.end(), "Class is not registered!");
	const auto& typeId = it->second;

	auto it2 = s_componentClassWrappers.find(typeId);
	GAUNTLET_ASSERT(it2 != s_componentClassWrappers.end(), "Component is not registered!");
	wrapper = it2->second;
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

// --- Property attributes ------------------------------------------------------------
// `#!property(type = "float", default = 3)` on a getter lands in the class's ClassAttributes:
// methods[signature]["property"][key] = [values]. Only literals are allowed, so read them directly.

static Value AttrFind(Value map, const char* key)
{
	if (!IS_MAP(map))
		return UNDEFINED_VAL;
	ObjMap* m = AS_MAP(map);
	for (uint32_t i = 0; i < m->capacity; i++)
	{
		const MapEntry& e = m->entries[i];
		if (!IS_UNDEFINED(e.key) && IS_STRING(e.key) && strcmp(AS_CSTRING(e.key), key) == 0)
			return e.value;
	}
	return UNDEFINED_VAL;
}

// The first value of a key (attribute values are lists, since a key may repeat).
static Value AttrValue(Value group, const char* key)
{
	Value list = AttrFind(group, key);
	if (!IS_LIST(list) || AS_LIST(list)->elements.count == 0)
		return UNDEFINED_VAL;
	return AS_LIST(list)->elements.data[0];
}

static String AttrString(Value group, const char* key)
{
	Value v = AttrValue(group, key);
	return IS_STRING(v) ? String(AS_CSTRING(v)) : String();
}

static Vec4 ParseVector(Value v, f32 fill)
{
	Vec4 out(fill, fill, fill, fill);
	if (IS_NUM(v))
		return Vec4((f32)AS_NUM(v), (f32)AS_NUM(v), (f32)AS_NUM(v), fill);
	if (!IS_STRING(v))
		return out;
	f32 c[4] = { fill, fill, fill, fill };
	const char* p = AS_CSTRING(v);
	for (i32 i = 0; i < 4 && *p; ++i)
	{
		char* end = nullptr;
		c[i] = strtof(p, &end);
		if (end == p)
			break;
		p = end;
		while (*p == ',' || *p == ' ')
			++p;
	}
	return Vec4(c[0], c[1], c[2], c[3]);
}

static void ReadPropertyDecls(WrenVM* vm, ObjClass* classObj, List<GameObjectPropertyDecl>& out)
{
	if (classObj == nullptr)
		return;
	ReadPropertyDecls(vm, classObj->superclass, out); // inherited first; a subclass can redeclare
	const SizeType firstNew = out.size();

	if (!IS_INSTANCE(classObj->attributes))
		return;
	ObjInstance* attrs = AS_INSTANCE(classObj->attributes);
	const Value methods = attrs->fields[1];
	if (!IS_MAP(methods))
		return;

	ObjMap* m = AS_MAP(methods);
	for (uint32_t i = 0; i < m->capacity; i++)
	{
		const MapEntry& e = m->entries[i];
		if (IS_UNDEFINED(e.key) || !IS_STRING(e.key))
			continue;
		const Value group = AttrFind(e.value, "property");
		if (!IS_MAP(group))
			continue;

		GameObjectPropertyDecl decl;
		decl.defaultValue.name = AS_CSTRING(e.key);
		const String type = AttrString(group, "type");
		const Value def = AttrValue(group, "default");
		if (type == "int") decl.type = GameObjectPropertyType::INT;
		else if (type == "bool") decl.type = GameObjectPropertyType::BOOL;
		else if (type == "string") decl.type = GameObjectPropertyType::STRING;
		else if (type == "color") decl.type = GameObjectPropertyType::COLOR;
		else if (type == "vec3") decl.type = GameObjectPropertyType::VEC3;
		else if (type == "asset") decl.type = GameObjectPropertyType::ASSET;
		else decl.type = GameObjectPropertyType::FLOAT;

		switch (decl.type)
		{
		case GameObjectPropertyType::FLOAT:
		case GameObjectPropertyType::INT:
			decl.defaultValue.value.x = IS_NUM(def) ? (f32)AS_NUM(def) : 0.0f;
			break;
		case GameObjectPropertyType::BOOL:
			decl.defaultValue.value.x = IS_BOOL(def) && AS_BOOL(def) ? 1.0f : 0.0f;
			break;
		case GameObjectPropertyType::STRING:
		case GameObjectPropertyType::ASSET:
			decl.defaultValue.text = IS_STRING(def) ? String(AS_CSTRING(def)) : String();
			break;
		case GameObjectPropertyType::COLOR:
			decl.defaultValue.value = ParseVector(def, 1.0f);
			break;
		case GameObjectPropertyType::VEC3:
			decl.defaultValue.value = ParseVector(def, 0.0f);
			break;
		}

		const Value mn = AttrValue(group, "min");
		const Value mx = AttrValue(group, "max");
		decl.min = IS_NUM(mn) ? (f32)AS_NUM(mn) : 0.0f;
		decl.max = IS_NUM(mx) ? (f32)AS_NUM(mx) : 0.0f;
		decl.ext = AttrString(group, "ext");
		decl.tip = AttrString(group, "tip");

		auto it = std::find_if(out.begin(), out.end(),
			[&decl](const GameObjectPropertyDecl& d) { return d.defaultValue.name == decl.defaultValue.name; });
		if (it != out.end())
			*it = decl;
		else
			out.emplace_back(decl);
	}

	// The attribute map has no order; method symbols are numbered as the compiler first meets
	// them, which keeps a class's new properties close to the order they're written in.
	auto symbol = [vm](const GameObjectPropertyDecl& d)
	{
		const String& n = d.defaultValue.name;
		return wrenSymbolTableFind(&vm->methodNames, n.c_str(), n.size());
	};
	std::stable_sort(out.begin() + firstNew, out.end(),
		[&symbol](const GameObjectPropertyDecl& a, const GameObjectPropertyDecl& b) { return symbol(a) < symbol(b); });
}

// `#!components(Transform, MeshFilter)` before a class lands in its ClassAttributes too, as
// self[group][key] = [null]: the keys are the names. Base classes' come first; a name the engine
// has no component class for is reported and left out.
static void ReadComponentDecls(ObjClass* classObj, const char* groupName, List<String>& out)
{
	if (classObj == nullptr)
		return;
	ReadComponentDecls(classObj->superclass, groupName, out);
	if (!IS_INSTANCE(classObj->attributes))
		return;
	const Value group = AttrFind(AS_INSTANCE(classObj->attributes)->fields[0], groupName);
	if (!IS_MAP(group))
		return;

	ObjMap* m = AS_MAP(group);
	for (uint32_t i = 0; i < m->capacity; i++)
	{
		const MapEntry& e = m->entries[i];
		if (IS_UNDEFINED(e.key) || !IS_STRING(e.key))
			continue;
		const String name = AS_CSTRING(e.key);
		if (Script::FindComponentClass(name) == nullptr)
		{
			GAUNTLET_LOGW("{}: #!{}({}): there is no component called {}", ClassName(classObj), groupName, name, name);
			continue;
		}
		if (std::find(out.begin(), out.end(), name) == out.end())
			out.emplace_back(name);
	}
}

static void SortComponentNames(List<String>& names)
{
	std::sort(names.begin(), names.end(), [](const String& a, const String& b)
		{
			const i32 oa = Script::ComponentOrder(a), ob = Script::ComponentOrder(b);
			return oa != ob ? oa < ob : a < b;
		});
}

// GameObjectBase.property(name): the value in effect for this object, typed as declared.
static void GameObjectBaseProperty(WrenVM* vm)
{
	const auto& obj = ScriptArg<GameObjectBase&>::Get(vm, 0);
	const String name = ScriptArg<String>::Get(vm, 1);
	const auto* decl = obj.GetPropertyDecl(name);
	const auto* prop = obj.GetProperty(name);
	if (!decl || !prop)
	{
		wrenSetSlotNull(vm, 0);
		return;
	}

	switch (decl->type)
	{
	case GameObjectPropertyType::FLOAT: ScriptArg<f64>::Set(vm, 0, prop->value.x); break;
	case GameObjectPropertyType::INT: ScriptArg<f64>::Set(vm, 0, std::round(prop->value.x)); break;
	case GameObjectPropertyType::BOOL: ScriptArg<bool>::Set(vm, 0, prop->value.x != 0.0f); break;
	case GameObjectPropertyType::STRING:
	case GameObjectPropertyType::ASSET: ScriptArg<String>::Set(vm, 0, prop->text); break;
	case GameObjectPropertyType::COLOR: ScriptArg<Vec4>::Set(vm, 0, prop->value); break;
	case GameObjectPropertyType::VEC3: ScriptArg<Vec3>::Set(vm, 0, Vec3(prop->value.x, prop->value.y, prop->value.z)); break;
	}
}

// GameObjectData.load(path): spawning from a .gameobject links the new object to that asset.
static void LoadGameObjectData(WrenVM* vm)
{
	const String path = ScriptArg<String>::Get(vm, 1);
	GameObjectData data = GameObjectData::Load(path);
	data.entity = Entity::Invalid();
	data.asset = path;
	data.properties.clear();
	ScriptArg<GameObjectData>::Set(vm, 0, data);
}

// --- Data assets ---------------------------------------------------------------------
// A DataAsset script object keeps its .data resource in a DataAssetBase (field _base), as a
// GameObject keeps its native half in a GameObjectBase.
struct DataAssetRef
{
	Resource<DataAsset> res;
};

static void DataAssetBaseProperty(WrenVM* vm)
{
	const auto& ref = ScriptArg<DataAssetRef&>::Get(vm, 0);
	const String name = ScriptArg<String>::Get(vm, 1);
	const DataAsset* data = ref.res ? &ref.res.GetData() : nullptr;
	const auto* decl = data ? DataAsset::FindDecl(data->className, name) : nullptr;
	const auto* prop = data ? data->Get(name) : nullptr;
	if (!decl || !prop)
	{
		wrenSetSlotNull(vm, 0);
		return;
	}

	switch (decl->type)
	{
	case GameObjectPropertyType::FLOAT: ScriptArg<f64>::Set(vm, 0, prop->value.x); break;
	case GameObjectPropertyType::INT: ScriptArg<f64>::Set(vm, 0, std::round(prop->value.x)); break;
	case GameObjectPropertyType::BOOL: ScriptArg<bool>::Set(vm, 0, prop->value.x != 0.0f); break;
	case GameObjectPropertyType::STRING:
	case GameObjectPropertyType::ASSET: ScriptArg<String>::Set(vm, 0, prop->text); break;
	case GameObjectPropertyType::COLOR: ScriptArg<Vec4>::Set(vm, 0, prop->value); break;
	case GameObjectPropertyType::VEC3: ScriptArg<Vec3>::Set(vm, 0, Vec3(prop->value.x, prop->value.y, prop->value.z)); break;
	}
}

// DataAssetBase.load_(path): the asset as an object of the script class it names, or null.
// The object is made without calling a constructor, so data classes need none.
static void LoadDataAsset(WrenVM* vm)
{
	const String path = ScriptArg<String>::Get(vm, 1);
	Resource<DataAsset> res;
	{
		ResourceOwnerScope owner("Scripts");
		res = Resource<DataAsset>(path);
	}
	if (!res)
	{
		GAUNTLET_LOGW("DataAsset.load: can't load {}", path);
		wrenSetSlotNull(vm, 0);
		return;
	}
	auto it = s_dataAssetClasses.find(res.GetData().className);
	if (it == s_dataAssetClasses.end() || !IS_CLASS(it->second->value))
	{
		GAUNTLET_LOGW("DataAsset.load: {} is a '{}', which no script declares (class {} is DataAsset)", path, res.GetData().className, res.GetData().className);
		wrenSetSlotNull(vm, 0);
		return;
	}

	ScriptArg<DataAssetRef>::Set(vm, 0, DataAssetRef{ res });	// slot 0 keeps it alive meanwhile
	ObjClass* classObj = AS_CLASS(it->second->value);
	const Value instance = wrenNewInstance(vm, classObj);
	if (classObj->numFields > 0)
		AS_INSTANCE(instance)->fields[0] = vm->apiStack[0];	// DataAsset's _base
	vm->apiStack[0] = instance;
}

static void RegisterDataAssetClass(WrenVM* vm, WrenHandle* classHandle, const String& className)
{
	List<GameObjectPropertyDecl> properties;
	ReadPropertyDecls(vm, IS_CLASS(classHandle->value) ? AS_CLASS(classHandle->value) : nullptr, properties);
	DataAsset::RegisterClass(className, properties);

	auto it = s_dataAssetClasses.find(className);
	if (it != s_dataAssetClasses.end())
		wrenReleaseHandle(vm, it->second);
	s_dataAssetClasses[className] = classHandle;
}

static void RegisterGameObjectClass(WrenVM* vm, WrenHandle* classHandle, const String& className)
{
	GameObjectMetaData metaData
	{
		[vm, classHandle]()
		{
			wrenSetSlotHandle(vm, 0, classHandle);
		},
		[vm](const GameObjectData& data)
		{
			if (ScriptDebug::IsPaused())
				return false;
			ScriptArg<const GameObjectData&>::Set(vm, 1, data);
			return ScriptDebug::Call(vm, s_goNewMethod, false);
		}
	};
	ObjClass* classObj = IS_CLASS(classHandle->value) ? AS_CLASS(classHandle->value) : nullptr;
	ReadPropertyDecls(vm, classObj, metaData.properties);
	NetworkScript::ReadRpcDecls(vm, classObj, metaData.rpcs);
	ReadComponentDecls(classObj, "components", metaData.components);
	ReadComponentDecls(classObj, "optional", metaData.optional);
	SortComponentNames(metaData.components);
	SortComponentNames(metaData.optional);
	metaData.optional.erase(std::remove_if(metaData.optional.begin(), metaData.optional.end(),
		[&metaData](const String& n) { return std::find(metaData.components.begin(), metaData.components.end(), n) != metaData.components.end(); }),
		metaData.optional.end());

	GameObject::Register(className, metaData);
}

// GameObject.register(type): no longer needed (subclasses register themselves), kept so old scripts still run.
static void RegisterGameObject(WrenVM* vm)
{
	WrenHandle* classHandle = wrenGetSlotHandle(vm, 1);
	ObjClass* classObj = wrenGetClass(vm, classHandle->value);
	RegisterGameObjectClass(vm, classHandle, ClassName(classObj));
}

static void GetTypeGameObjectData(WrenVM* vm)
{
	wrenEnsureSlots(vm, 0);
	const auto& data = ScriptArg<const GameObjectData&>::Get(vm, 0);
	const auto& metaData = GameObject::GetClassMetaData(data.className);
	metaData.bindClassFn();
}

static void CreateGameObjectData(WrenVM* vm)
{
	wrenEnsureSlots(vm, 1);
	WrenHandle* objHandle = wrenGetSlotHandle(vm, 1);
	ObjClass* classObj = wrenGetClass(vm, objHandle->value);
	wrenReleaseHandle(vm, objHandle);
	String className = classObj->name->value;
	className = className.substr(0, className.find(" "));

	GameObjectData data{ className, className, Entity::Invalid() };
	ScriptArg<GameObjectData>::Set(vm, 0, data);
}

// A method whose body is empty: `update() {}` compiles to "push null, return".
static bool IsEmptyMethod(const Method& method)
{
	if (method.type != METHOD_BLOCK || method.as.closure == nullptr)
		return false;
	const ObjFn* fn = method.as.closure->fn;
	return fn->code.count >= 2 && fn->code.data[0] == CODE_NULL && fn->code.data[1] == CODE_RETURN;
}

// Whether a GameObject subclass's `signature` (start() or update()) does anything: false when it
// is the base class's empty one (Wren copies inherited methods into a subclass, so it's the same
// closure) or an empty one of its own. Most objects in a level don't update (walls, props); skipping
// them saves a call into the VM per object per frame.
static bool OverridesGameObjectMethod(WrenVM* vm, ObjClass* classObj, const char* signature)
{
	const int symbol = wrenSymbolTableFind(&vm->methodNames, signature, strlen(signature));
	if (symbol < 0 || classObj == nullptr || symbol >= classObj->methods.count)
		return false;

	const Method& method = classObj->methods.data[symbol];
	if (method.type == METHOD_NONE || IsEmptyMethod(method))
		return false;

	ObjClass* base = classObj;
	while (base != nullptr && ClassName(base) != "GameObject")
		base = base->superclass;
	if (base == classObj)
		return false; // GameObject itself: its start() and update() are empty (framework.wren)
	if (base == nullptr || symbol >= base->methods.count)
		return true;

	const Method& inherited = base->methods.data[symbol];
	return !(method.type == METHOD_BLOCK && inherited.type == METHOD_BLOCK && method.as.closure == inherited.as.closure);
}

static void ConstructGameObjectBase(WrenVM* vm)
{
	wrenEnsureSlots(vm, 2);

	const auto& data = ScriptArg<const GameObjectData&>::Get(vm, 1);

	WrenHandle* objHandle = wrenGetSlotHandle(vm, 2);
	ObjClass* classObj = wrenGetClass(vm, objHandle->value);
	String className = classObj->name->value;
	className = className.substr(0, className.find(" "));
	const bool hasStart = OverridesGameObjectMethod(vm, classObj, "start()");
	const bool hasUpdate = OverridesGameObjectMethod(vm, classObj, "update()");

	void* memory = ScriptArg<void*>::Set(vm, 0, 0, sizeof(ScriptObjVal<GameObjectBase>));
	ScriptObjVal<GameObjectBase>* obj = new (memory) ScriptObjVal<GameObjectBase>{};

	new (obj->Ptr()) GameObjectBase(
		Scene::GetCurrent(), data,
		[vm, objHandle]()
		{
			wrenEnsureSlots(vm, 1);
			wrenSetSlotHandle(vm, 0, objHandle);
		},
		[vm, objHandle, hasStart]()
		{
			if (!hasStart)
				return;
			//auto fiber = wrenNewFiber(vm, NULL);
			//wrenSetSlotHandle(vm, 0, objHandle);
			//wrenCallFunction(vm, fiber, AS_CLOSURE(s_goStartMethod->value), 0);

			if (ScriptDebug::IsPaused())
				return;
			// A script error leaves the VM without slots: make sure there is one.
			wrenEnsureSlots(vm, 1);
			wrenSetSlotHandle(vm, 0, objHandle);
			ScriptDebug::Call(vm, s_goStartMethod, true);
		},
		[vm, objHandle, hasUpdate]()
		{
			if (!hasUpdate || ScriptDebug::IsPaused())
				return;
			// A script error leaves the VM without slots: make sure there is one.
			wrenEnsureSlots(vm, 1);
			wrenSetSlotHandle(vm, 0, objHandle);
			ScriptDebug::Call(vm, s_goUpdateMethod, true);
		});
}

static void FinalizeGameObjectBase(void* data)
{
	ScriptObj* obj = static_cast<ScriptObj*>(data);
	obj->~ScriptObj();
}

void Script::BindApi()
{
	Script::RegisterNativeBase("GameObject",
		[](WrenVM* vm, WrenHandle* classHandle, const String&, const String& className)
		{
			RegisterGameObjectClass(vm, classHandle, className);
		});

	Script::RegisterNativeBase("DataAsset",
		[](WrenVM* vm, WrenHandle* classHandle, const String&, const String& className)
		{
			RegisterDataAssetClass(vm, classHandle, className);
		});

	Script::RegisterNativeBase("RenderPipeline",
		[](WrenVM* vm, WrenHandle* classHandle, const String&, const String& className)
		{
			auto it = s_pipelineClasses.find(className);
			if (it != s_pipelineClasses.end())
				wrenReleaseHandle(vm, it->second);
			s_pipelineClasses[className] = classHandle;
		});

	Script::BeginModule("core");
	{
		Script::BeginClass("Benchmark");
		{
			Script::BindCFunction(true, "requested", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, Benchmark::IsRequested()); });
			Script::BindCFunction(true, "seconds", [](WrenVM* vm) { ScriptArg<f32>::Set(vm, 0, Benchmark::GetSeconds()); });
			Script::BindCFunction(true, "begin(_)", [](WrenVM* vm) { Benchmark::Begin(ScriptArg<String>::Get(vm, 1)); });
			Script::BindCFunction(true, "end()", [](WrenVM* vm) { Benchmark::End(); });
			Script::BindCFunction(true, "finish()", [](WrenVM* vm) { Benchmark::Finish(); });
			Script::BindCFunction(true, "note(_)", [](WrenVM* vm) { Benchmark::Note(ScriptArg<String>::Get(vm, 1)); });
		}
		Script::EndClass();

		Script::BeginClass("Time");
		{
			Script::BindFunction<decltype(&Time::GetTime), &Time::GetTime>(true, "time");
			Script::BindFunction<decltype(&Time::GetDeltaTime), &Time::GetDeltaTime>(true, "deltaTime");
			Script::BindFunction<decltype(&Time::GetUnscaledDeltaTime), &Time::GetUnscaledDeltaTime>(true, "unscaledDeltaTime");
			Script::BindFunction<decltype(&Time::GetScale), &Time::GetScale>(true, "scale");
			Script::BindFunction<decltype(&Time::SetScale), &Time::SetScale>(true, "scale=(_)");
		}
		Script::EndClass();

		Script::BeginClass<DataTarget, i32>("DataTarget");
		{
			Script::BindEnumVal<DataTarget, i32, DataTarget::NONE>("none");
			Script::BindEnumVal<DataTarget, i32, DataTarget::SYSTEM>("system");
			Script::BindEnumVal<DataTarget, i32, DataTarget::DEBUG>("debug");
			Script::BindEnumVal<DataTarget, i32, DataTarget::GAME>("game");
			Script::BindEnumVal<DataTarget, i32, DataTarget::PLAYER>("player");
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

			// Declared settings show in the editor with their description, and aren't listed as unused.
			Script::BindFunction<decltype(&Data::DeclareBool), &Data::DeclareBool>(true, "declareBool(_,_,_,_)");
			Script::BindFunction<decltype(&Data::DeclareInt), &Data::DeclareInt>(true, "declareInt(_,_,_,_)");
			Script::BindFunction<decltype(&Data::DeclareUInt), &Data::DeclareUInt>(true, "declareUInt(_,_,_,_)");
			Script::BindFunction<decltype(&Data::DeclareFloat), &Data::DeclareFloat>(true, "declareFloat(_,_,_,_)");
			Script::BindFunction<decltype(&Data::DeclareDouble), &Data::DeclareDouble>(true, "declareDouble(_,_,_,_)");
			Script::BindFunction<decltype(&Data::DeclareString), &Data::DeclareString>(true, "declareString(_,_,_,_)");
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
	}
	Script::EndModule();

	Script::BeginModule("device");
	{
		Script::BeginClass<GamepadButton, i32>("GamepadButton");
		{
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::BUTTON_SOUTH>("south");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::BUTTON_EAST>("east");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::BUTTON_WEST>("west");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::BUTTON_NORTH>("north");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::SHOULDER_LEFT>("shoulderLeft");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::SHOULDER_RIGHT>("shoulderRight");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::BUTTON_SELECT>("select");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::BUTTON_START>("start");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::STICK_LEFT>("leftStickPress");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::STICK_RIGHT>("rightStickPress");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::DPAD_UP>("dPadUp");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::DPAD_RIGHT>("dPadRight");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::DPAD_DOWN>("dPadDown");
			Script::BindEnumVal<GamepadButton, i32, GamepadButton::DPAD_LEFT>("dPadLeft");
		}
		Script::EndClass();

		Script::BeginClass<GamepadAxis, i32>("GamepadAxis");
		{
			Script::BindEnumVal<GamepadAxis, i32, GamepadAxis::STICK_LEFT_X>("leftStickX");
			Script::BindEnumVal<GamepadAxis, i32, GamepadAxis::STICK_LEFT_Y>("leftStickY");
			Script::BindEnumVal<GamepadAxis, i32, GamepadAxis::STICK_RIGHT_X>("rightStickX");
			Script::BindEnumVal<GamepadAxis, i32, GamepadAxis::STICK_RIGHT_Y>("rightStickY");
			Script::BindEnumVal<GamepadAxis, i32, GamepadAxis::TRIGGER_LEFT>("leftTrigger");
			Script::BindEnumVal<GamepadAxis, i32, GamepadAxis::TRIGGER_RIGHT>("rightTrigger");
		}
		Script::EndClass();

		Script::BeginClass<MouseButton, i32>("MouseButton");
		{
			Script::BindEnumVal<MouseButton, i32, MouseButton::MOUSE_BUTTON_LEFT>("left");
			Script::BindEnumVal<MouseButton, i32, MouseButton::MOUSE_BUTTON_RIGHT>("right");
			Script::BindEnumVal<MouseButton, i32, MouseButton::MOUSE_BUTTON_MIDDLE>("middle");
		}
		Script::EndClass();

		Script::BeginClass<Key, i32>("Key");
		{
			Script::BindEnumVal<Key, i32, Key::RIGHT>("right");
			Script::BindEnumVal<Key, i32, Key::LEFT>("left");
			Script::BindEnumVal<Key, i32, Key::DOWN>("down");
			Script::BindEnumVal<Key, i32, Key::UP>("up");
			Script::BindEnumVal<Key, i32, Key::SPACE>("space");
			Script::BindEnumVal<Key, i32, Key::ESCAPE>("escape");
			Script::BindEnumVal<Key, i32, Key::ENTER>("enter");
			Script::BindEnumVal<Key, i32, Key::TAB>("tab");
			Script::BindEnumVal<Key, i32, Key::BACKSPACE>("backspace");
			Script::BindEnumVal<Key, i32, Key::GRAVE_ACCENT>("backquote");
			Script::BindEnumVal<Key, i32, Key::PERIOD>("period");

			Script::BindEnumVal<Key, i32, Key::DIGIT_0>("digit0");
			Script::BindEnumVal<Key, i32, Key::DIGIT_1>("digit1");
			Script::BindEnumVal<Key, i32, Key::DIGIT_2>("digit2");
			Script::BindEnumVal<Key, i32, Key::DIGIT_3>("digit3");
			Script::BindEnumVal<Key, i32, Key::DIGIT_4>("digit4");
			Script::BindEnumVal<Key, i32, Key::DIGIT_5>("digit5");
			Script::BindEnumVal<Key, i32, Key::DIGIT_6>("digit6");
			Script::BindEnumVal<Key, i32, Key::DIGIT_7>("digit7");
			Script::BindEnumVal<Key, i32, Key::DIGIT_8>("digit8");
			Script::BindEnumVal<Key, i32, Key::DIGIT_9>("digit9");

			Script::BindEnumVal<Key, i32, Key::A>("a");
			Script::BindEnumVal<Key, i32, Key::B>("b");
			Script::BindEnumVal<Key, i32, Key::C>("c");
			Script::BindEnumVal<Key, i32, Key::D>("d");
			Script::BindEnumVal<Key, i32, Key::E>("e");
			Script::BindEnumVal<Key, i32, Key::F>("f");
			Script::BindEnumVal<Key, i32, Key::G>("g");
			Script::BindEnumVal<Key, i32, Key::H>("h");
			Script::BindEnumVal<Key, i32, Key::I>("i");
			Script::BindEnumVal<Key, i32, Key::J>("j");
			Script::BindEnumVal<Key, i32, Key::K>("k");
			Script::BindEnumVal<Key, i32, Key::L>("l");
			Script::BindEnumVal<Key, i32, Key::M>("m");
			Script::BindEnumVal<Key, i32, Key::N>("n");
			Script::BindEnumVal<Key, i32, Key::O>("o");
			Script::BindEnumVal<Key, i32, Key::P>("p");
			Script::BindEnumVal<Key, i32, Key::Q>("q");
			Script::BindEnumVal<Key, i32, Key::R>("r");
			Script::BindEnumVal<Key, i32, Key::S>("s");
			Script::BindEnumVal<Key, i32, Key::T>("t");
			Script::BindEnumVal<Key, i32, Key::U>("u");
			Script::BindEnumVal<Key, i32, Key::V>("v");
			Script::BindEnumVal<Key, i32, Key::W>("w");
			Script::BindEnumVal<Key, i32, Key::X>("x");
			Script::BindEnumVal<Key, i32, Key::Y>("y");
			Script::BindEnumVal<Key, i32, Key::Z>("z");
		}
		Script::EndClass();

		Script::BeginClass("Input");
		{
			// Gamepads: a pad number (0..7) picks one pad; without one, any pad.
			Script::BindCFunction(true, "maxGamepads", [](WrenVM* vm) { ScriptArg<i32>::Set(vm, 0, Input::MAX_GAMEPADS); });
			Script::BindFunction<decltype(&Input::GetGamepadCount), &Input::GetGamepadCount>(true, "gamepadCount");
			Script::BindFunction<decltype(&Input::IsGamepadConnected), &Input::IsGamepadConnected>(true, "isGamepadConnected(_)");
			Script::BindFunction<decltype(&Input::GetGamepadName), &Input::GetGamepadName>(true, "gamepadName(_)");
			Script::BindCFunction(true, "gamepadType(_)", [](WrenVM* vm)
			{
				static const char* const s_types[] = { "unknown", "xbox", "playstation", "nintendo", "other" };
				ScriptArg<const char*>::Set(vm, 0, s_types[(i32)Input::GetGamepadType(ScriptArg<i32>::Get(vm, 1))]);
			});
			Script::BindFunction<decltype(&Input::GamepadConnectedThisFrame), &Input::GamepadConnectedThisFrame>(true, "gamepadConnected(_)");
			Script::BindFunction<decltype(&Input::GamepadDisconnectedThisFrame), &Input::GamepadDisconnectedThisFrame>(true, "gamepadDisconnected(_)");

			Script::BindFunction<decltype(&Input::GetAxis), &Input::GetAxis>(true, "getAxis(_)");
			Script::BindFunction<decltype(&Input::GetButton), &Input::GetButton>(true, "getButton(_)");
			Script::BindFunction<decltype(&Input::GetButtonOnce), &Input::GetButtonOnce>(true, "getButtonOnce(_)");
			Script::BindFunction<decltype(&Input::GetPadAxis), &Input::GetPadAxis>(true, "getAxis(_,_)");
			Script::BindFunction<decltype(&Input::GetPadButton), &Input::GetPadButton>(true, "getButton(_,_)");
			Script::BindFunction<decltype(&Input::GetPadButtonOnce), &Input::GetPadButtonOnce>(true, "getButtonOnce(_,_)");

			Script::BindFunction<decltype(&Input::RumblePad), &Input::RumblePad>(true, "rumble(_,_,_,_)");
			Script::BindFunction<decltype(&Input::SetPadLight), &Input::SetPadLight>(true, "setPadLight(_,_,_,_)");

			// Actions (the input map), like Godot's Input.is_action_*: without a device, any device.
			#define GAUNTLET_ACTION_QUERY(sig1, sig2, Type, Call) \
				Script::BindCFunction(true, sig1, [](WrenVM* vm) { ScriptArg<Type>::Set(vm, 0, Call(ScriptArg<String>::Get(vm, 1), InputDevice::ANY)); }); \
				Script::BindCFunction(true, sig2, [](WrenVM* vm) { ScriptArg<Type>::Set(vm, 0, Call(ScriptArg<String>::Get(vm, 1), ScriptArg<i32>::Get(vm, 2))); });
			GAUNTLET_ACTION_QUERY("isActionPressed(_)", "isActionPressed(_,_)", bool, InputMap::IsActionPressed)
			GAUNTLET_ACTION_QUERY("isActionJustPressed(_)", "isActionJustPressed(_,_)", bool, InputMap::IsActionJustPressed)
			GAUNTLET_ACTION_QUERY("isActionJustReleased(_)", "isActionJustReleased(_,_)", bool, InputMap::IsActionJustReleased)
			GAUNTLET_ACTION_QUERY("getActionStrength(_)", "getActionStrength(_,_)", f32, InputMap::GetActionStrength)
			#undef GAUNTLET_ACTION_QUERY
			Script::BindCFunction(true, "getActionAxis(_,_)", [](WrenVM* vm)
			{
				ScriptArg<f32>::Set(vm, 0, InputMap::GetAxis(ScriptArg<String>::Get(vm, 1), ScriptArg<String>::Get(vm, 2), InputDevice::ANY));
			});
			Script::BindCFunction(true, "getActionAxis(_,_,_)", [](WrenVM* vm)
			{
				ScriptArg<f32>::Set(vm, 0, InputMap::GetAxis(ScriptArg<String>::Get(vm, 1), ScriptArg<String>::Get(vm, 2), ScriptArg<i32>::Get(vm, 3)));
			});
			Script::BindCFunction(true, "getVector(_,_,_,_)", [](WrenVM* vm)
			{
				ScriptArg<Vec2>::Set(vm, 0, InputMap::GetVector(ScriptArg<String>::Get(vm, 1), ScriptArg<String>::Get(vm, 2),
					ScriptArg<String>::Get(vm, 3), ScriptArg<String>::Get(vm, 4), InputDevice::ANY));
			});
			Script::BindCFunction(true, "getVector(_,_,_,_,_)", [](WrenVM* vm)
			{
				ScriptArg<Vec2>::Set(vm, 0, InputMap::GetVector(ScriptArg<String>::Get(vm, 1), ScriptArg<String>::Get(vm, 2),
					ScriptArg<String>::Get(vm, 3), ScriptArg<String>::Get(vm, 4), ScriptArg<i32>::Get(vm, 5)));
			});
			Script::BindCFunction(true, "deviceThatJustPressed(_)", [](WrenVM* vm)
			{
				ScriptArg<i32>::Set(vm, 0, InputMap::GetDeviceThatJustPressed(ScriptArg<String>::Get(vm, 1)));
			});
			Script::BindCFunction(true, "pressedEvent(_)", [](WrenVM* vm)
			{
				ScriptArg<String>::Set(vm, 0, InputMap::GetPressedEvent(ScriptArg<i32>::Get(vm, 1)));
			});

			Script::BindFunction<decltype(&Input::GetKey), &Input::GetKey>(true, "getKey(_)");
			Script::BindFunction<decltype(&Input::GetKeyOnce), &Input::GetKeyOnce>(true, "getKeyOnce(_)");
			Script::BindCFunction(true, "text", [](WrenVM* vm) { ScriptArg<String>::Set(vm, 0, Input::GetText()); });

			Script::BindFunction<decltype(&Input::GetMouse), &Input::GetMouse>(true, "getMouse()");
			Script::BindFunction<decltype(&Input::GetMouseButton), &Input::GetMouseButton>(true, "getMouseButton(_)");
			Script::BindFunction<decltype(&Input::GetMouseButtonOnce), &Input::GetMouseButtonOnce>(true, "getMouseButtonOnce(_)");
			Script::BindFunction<decltype(&Input::GetMouseX), &Input::GetMouseX>(true, "getMouseX()");
			Script::BindFunction<decltype(&Input::GetMouseY), &Input::GetMouseY>(true, "getMouseY()");

			Script::BindFunction<decltype(&Input::GetNumTouches), &Input::GetNumTouches>(true, "getNumTouches()");
			Script::BindFunction<decltype(&Input::GetTouchId), &Input::GetTouchId>(true, "getTouchId(_)");
			Script::BindFunction<decltype(&Input::GetTouchX), &Input::GetTouchX>(true, "getTouchX(_)");
			Script::BindFunction<decltype(&Input::GetTouchY), &Input::GetTouchY>(true, "getTouchY(_)");
		}
		Script::EndClass();

		Script::BeginClass("InputMap");
		{
			Script::BindCFunction(true, "load(_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, InputMap::Load(ScriptArg<String>::Get(vm, 1))); });
			Script::BindCFunction(true, "save(_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, InputMap::Save(ScriptArg<String>::Get(vm, 1))); });
			Script::BindCFunction(true, "path", [](WrenVM* vm) { ScriptArg<String>::Set(vm, 0, InputMap::GetPath()); });
			Script::BindCFunction(true, "actions", [](WrenVM* vm)
			{
				List<String> names;
				for (const auto& a : InputMap::GetActions())
					names.push_back(a.name);
				ScriptArg<List<String>>::Set(vm, 0, names);
			});
			Script::BindCFunction(true, "hasAction(_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, InputMap::HasAction(ScriptArg<String>::Get(vm, 1))); });
			Script::BindCFunction(true, "addAction(_)", [](WrenVM* vm) { InputMap::AddAction(ScriptArg<String>::Get(vm, 1)); });
			Script::BindCFunction(true, "addAction(_,_)", [](WrenVM* vm) { InputMap::AddAction(ScriptArg<String>::Get(vm, 1), ScriptArg<f32>::Get(vm, 2)); });
			Script::BindCFunction(true, "removeAction(_)", [](WrenVM* vm) { InputMap::RemoveAction(ScriptArg<String>::Get(vm, 1)); });
			Script::BindCFunction(true, "deadzone(_)", [](WrenVM* vm) { ScriptArg<f32>::Set(vm, 0, InputMap::GetDeadzone(ScriptArg<String>::Get(vm, 1))); });
			Script::BindCFunction(true, "setDeadzone(_,_)", [](WrenVM* vm) { InputMap::SetDeadzone(ScriptArg<String>::Get(vm, 1), ScriptArg<f32>::Get(vm, 2)); });
			Script::BindCFunction(true, "events(_)", [](WrenVM* vm) { ScriptArg<List<String>>::Set(vm, 0, InputMap::GetEvents(ScriptArg<String>::Get(vm, 1))); });
			Script::BindCFunction(true, "addEvent(_,_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, InputMap::AddEvent(ScriptArg<String>::Get(vm, 1), ScriptArg<String>::Get(vm, 2))); });
			Script::BindCFunction(true, "removeEvent(_,_)", [](WrenVM* vm) { InputMap::RemoveEvent(ScriptArg<String>::Get(vm, 1), ScriptArg<String>::Get(vm, 2)); });
			Script::BindCFunction(true, "clearEvents(_)", [](WrenVM* vm) { InputMap::ClearEvents(ScriptArg<String>::Get(vm, 1)); });
			Script::BindCFunction(true, "saveOverrides()", [](WrenVM* vm) { InputMap::SaveOverrides(); });
			Script::BindCFunction(true, "resetOverrides()", [](WrenVM* vm) { InputMap::ResetOverrides(); });
		}
		Script::EndClass();

		Script::BeginClass("Players");
		{
			Script::BindCFunction(true, "count", [](WrenVM* vm) { ScriptArg<i32>::Set(vm, 0, Players::GetCount()); });
			Script::BindCFunction(true, "max", [](WrenVM* vm) { ScriptArg<i32>::Set(vm, 0, Players::GetMax()); });
			Script::BindCFunction(true, "max=(_)", [](WrenVM* vm) { Players::SetMax(ScriptArg<i32>::Get(vm, 1)); });
			Script::BindCFunction(true, "isActive(_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, Players::IsActive(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "device(_)", [](WrenVM* vm) { ScriptArg<i32>::Set(vm, 0, Players::GetDevice(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "isDeviceLost(_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, Players::IsDeviceLost(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "playerForDevice(_)", [](WrenVM* vm) { ScriptArg<i32>::Set(vm, 0, Players::FindByDevice(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "join(_)", [](WrenVM* vm) { ScriptArg<i32>::Set(vm, 0, Players::Join(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "leave(_)", [](WrenVM* vm) { Players::Leave(ScriptArg<i32>::Get(vm, 1)); });
			Script::BindCFunction(true, "leaveAll()", [](WrenVM* vm) { Players::LeaveAll(); });
			Script::BindCFunction(true, "joining", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, Players::IsJoining()); });
			Script::BindCFunction(true, "joining=(_)", [](WrenVM* vm) { Players::SetJoining(ScriptArg<bool>::Get(vm, 1)); });
			Script::BindCFunction(true, "joinAction", [](WrenVM* vm) { ScriptArg<String>::Set(vm, 0, Players::GetJoinAction()); });
			Script::BindCFunction(true, "joinAction=(_)", [](WrenVM* vm) { Players::SetJoinAction(ScriptArg<String>::Get(vm, 1)); });
			Script::BindCFunction(true, "joined(_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, Players::JoinedThisFrame(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "left(_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, Players::LeftThisFrame(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "deviceLost(_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, Players::DeviceLostThisFrame(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "deviceRestored(_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, Players::DeviceRestoredThisFrame(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "peer(_)", [](WrenVM* vm) { ScriptArg<i32>::Set(vm, 0, static_cast<i32>(Players::GetPeer(ScriptArg<i32>::Get(vm, 1)))); });
			Script::BindCFunction(true, "isLocal(_)", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, Players::IsLocal(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "localPeer", [](WrenVM* vm) { ScriptArg<i32>::Set(vm, 0, static_cast<i32>(Players::GetLocalPeer())); });
			Script::BindCFunction(true, "ownerDevice(_)", [](WrenVM* vm) { ScriptArg<i32>::Set(vm, 0, Players::GetOwnerDevice(ScriptArg<i32>::Get(vm, 1))); });
			Script::BindCFunction(true, "vector_(_,_)", [](WrenVM* vm)
				{
					Vec3 value;
					if (Players::FindVector(ScriptArg<i32>::Get(vm, 1), ScriptArg<String>::Get(vm, 2), value))
						ScriptArg<Vec3>::Set(vm, 0, value);
					else
						wrenSetSlotNull(vm, 0);
				});
			Script::BindCFunction(true, "setVector_(_,_,_,_,_)", [](WrenVM* vm)
				{
					const Vec3 value(ScriptArg<f32>::Get(vm, 3), ScriptArg<f32>::Get(vm, 4), ScriptArg<f32>::Get(vm, 5));
					Players::SetVector(ScriptArg<i32>::Get(vm, 1), ScriptArg<String>::Get(vm, 2), value);
				});
		}
		Script::EndClass();

		Script::BeginClass("Screen");
		{
			Script::BindFunction<decltype(&Screen::GetWidth), &Screen::GetWidth>(true, "width");
			Script::BindFunction<decltype(&Screen::GetHeight), &Screen::GetHeight>(true, "height");
			Script::BindFunction<decltype(&Screen::RequestQuit), &Screen::RequestQuit>(true, "quit()");
			Script::BindCFunction(true, "vsync=(_)", [](WrenVM* vm) { Window::SetVSync(ScriptArg<bool>::Get(vm, 1)); });
			Script::BindCFunction(true, "fullscreen=(_)", [](WrenVM* vm) { Window::SetFullscreen(ScriptArg<bool>::Get(vm, 1)); });
			Script::BindFunction<decltype(&Window::IsFullscreen), &Window::IsFullscreen>(true, "fullscreen");
			// "visible", "hidden", "locked" (mouse look) or "confined" (see Screen::SetCursorMode).
			static const char* const CURSOR_NAMES[] = { "visible", "hidden", "locked", "confined" };
			Script::BindCFunction(true, "cursor", [](WrenVM* vm)
				{
					wrenSetSlotString(vm, 0, CURSOR_NAMES[(int)Screen::GetCursorMode()]);
				});
			Script::BindCFunction(true, "cursor=(_)", [](WrenVM* vm)
				{
					const String name = ScriptArg<String>::Get(vm, 1);
					for (int i = 0; i < 4; ++i)
					{
						if (name == CURSOR_NAMES[i])
						{
							Screen::SetCursorMode((CursorMode)i);
							return;
						}
					}
					wrenSetSlotString(vm, 0, "Screen.cursor is \"visible\", \"hidden\", \"locked\" or \"confined\".");
					wrenAbortFiber(vm, 0);
				});
		}
		Script::EndClass();
	}
	Script::EndModule();

	Script::BeginModule("math");
	{
		Script::BeginClass<Vec2, f32, f32>("Vec2");
		{
			Script::BindGetter<Vec2, decltype(Vec2::x), &Vec2::x>("x");
			Script::BindSetter<Vec2, decltype(Vec2::x), &Vec2::x>("x=(_)");
			Script::BindGetter<Vec2, decltype(Vec2::y), &Vec2::y>("y");
			Script::BindSetter<Vec2, decltype(Vec2::y), &Vec2::y>("y=(_)");
		}
		Script::EndClass();

		Script::BeginClass<Vec3, f32, f32, f32>("Vec3");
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
			Script::BindFunction<decltype(&Vec3::Lerp), &Vec3::Lerp>(true, "lerp(_,_,_)");
		}
		Script::EndClass();

		Script::BeginClass<Vec4, f32, f32, f32, f32>("Vec4");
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

		Script::BeginClass<Vec4i, i32, i32, i32, i32>("Vec4i");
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

		Script::BeginClass<Quat, f32, f32, f32, f32>("Quat");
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
			Script::BindFunction<decltype(&Mat4::Mul), &Mat4::Mul>(false, "mulMat4(_)");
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
		// Disable constructor from wren
		Script::BeginClass<Entity, EntityId>("Entity");
		{
			Script::BindFunction<decltype(&EntityManager::CreateEntity), &EntityManager::CreateEntity>(true, "create()");

			Script::BindFunction<decltype(&Entity::Invalid), &Entity::Invalid>(true, "invalid");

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

	Script::BeginModule("graphics");
	{
		Script::BeginClass<TextureFormat, i32>("TextureFormat");
		{
			Script::BindEnumVal<TextureFormat, i32, TextureFormat::UNKNOWN>("unknown");
			Script::BindEnumVal<TextureFormat, i32, TextureFormat::RGBA8_UNORM>("rgba8_unorm");
		}
		Script::EndClass();

		Script::BeginClass<PipelineTopology, i32>("GeomTopology");
		{
			Script::BindEnumVal<PipelineTopology, i32, PipelineTopology::UNDEFINED>("undefined");
			Script::BindEnumVal<PipelineTopology, i32, PipelineTopology::POINTS>("points");
			Script::BindEnumVal<PipelineTopology, i32, PipelineTopology::LINES>("lines");
			Script::BindEnumVal<PipelineTopology, i32, PipelineTopology::TRIANGLES>("triangles");
		}
		Script::EndClass();

		Script::BeginClass<PipelineFaceCull, i32>("FaceCull");
		{
			Script::BindEnumVal<PipelineFaceCull, i32, PipelineFaceCull::NONE>("none");
			Script::BindEnumVal<PipelineFaceCull, i32, PipelineFaceCull::CW>("cw");
			Script::BindEnumVal<PipelineFaceCull, i32, PipelineFaceCull::CCW>("ccw");
		}
		Script::EndClass();

		Script::BeginClass<ShaderType, i32>("ShaderType");
		{
			Script::BindEnumVal<ShaderType, i32, ShaderType::UNKNOWN>("none");
			Script::BindEnumVal<ShaderType, i32, ShaderType::VERTEX>("vertex");
			Script::BindEnumVal<ShaderType, i32, ShaderType::PIXEL>("pixel");
			Script::BindEnumVal<ShaderType, i32, ShaderType::GEOMETRY>("geometry");
			Script::BindEnumVal<ShaderType, i32, ShaderType::COMPUTE>("compute");
		}
		Script::EndClass();

		Script::BeginClass<GraphicsClearFlags, i32>("ClearFlags");
		{
			Script::BindEnumVal<GraphicsClearFlags, i32, GraphicsClearFlags::NONE>("none");
			Script::BindEnumVal<GraphicsClearFlags, i32, GraphicsClearFlags::DEPTH>("depth");
			Script::BindEnumVal<GraphicsClearFlags, i32, GraphicsClearFlags::STENCIL>("stencil");
		}
		Script::EndClass();

		Script::BeginClass<GraphicsValueType, i32>("ValueType");
		{
			Script::BindEnumVal<GraphicsValueType, i32, GraphicsValueType::UNDEFINED>("undefined");
			Script::BindEnumVal<GraphicsValueType, i32, GraphicsValueType::INT8>("int8");
			Script::BindEnumVal<GraphicsValueType, i32, GraphicsValueType::INT16>("int16");
			Script::BindEnumVal<GraphicsValueType, i32, GraphicsValueType::INT32>("int32");
			Script::BindEnumVal<GraphicsValueType, i32, GraphicsValueType::UINT8>("uint8");
			Script::BindEnumVal<GraphicsValueType, i32, GraphicsValueType::UINT16>("uint16");
			Script::BindEnumVal<GraphicsValueType, i32, GraphicsValueType::UINT32>("uint32");
			Script::BindEnumVal<GraphicsValueType, i32, GraphicsValueType::FLOAT16>("float16");
			Script::BindEnumVal<GraphicsValueType, i32, GraphicsValueType::FLOAT32>("float32");
		}
		Script::EndClass();

		Script::BeginClass<BufferUsage, i32>("UsageFlags");
		{
			Script::BindEnumVal<BufferUsage, i32, BufferUsage::IMMUTABLE>("immutable");
			Script::BindEnumVal<BufferUsage, i32, BufferUsage::DEFAULT>("default");
			Script::BindEnumVal<BufferUsage, i32, BufferUsage::DYNAMIC>("dynamic");
		}
		Script::EndClass();

		Script::BeginClass<BufferType, i32>("BindFlags");
		{
			Script::BindEnumVal<BufferType, i32, BufferType::VERTEX_BUFFER>("vertex");
			Script::BindEnumVal<BufferType, i32, BufferType::INDEX_BUFFER>("index");
			Script::BindEnumVal<BufferType, i32, BufferType::UNIFORM_BUFFER>("uniform");
		}
		Script::EndClass();

		Script::BeginClass<BufferAccess, i32>("CpuAccessFlags");
		{
			Script::BindEnumVal<BufferAccess, i32, BufferAccess::NONE>("none");
			Script::BindEnumVal<BufferAccess, i32, BufferAccess::READ>("read");
			Script::BindEnumVal<BufferAccess, i32, BufferAccess::WRITE>("write");
		}
		Script::EndClass();

		Script::BeginClass("Graphics");
		{
			Script::BindFunction<decltype(&Graphics::GetColorBufferFormat), &Graphics::GetColorBufferFormat>(true, "getColorBufferFormat()");
			Script::BindFunction<decltype(&Graphics::GetDepthBufferFormat), &Graphics::GetDepthBufferFormat>(true, "getDepthBufferFormat()");

			Script::BindFunction<decltype(&Graphics::DebugLine), &Graphics::DebugLine>(true, "debugLine(_,_,_,_)");
			Script::BindCFunction(true, "deviceName", [](WrenVM* vm) { ScriptArg<String>::Set(vm, 0, String(Graphics::GetDeviceName())); });
		}
		Script::EndClass();

		Script::BeginClass("UI");
		{
			Script::BindFunction<decltype(&UI::GetWidth), &UI::GetWidth>(true, "width");
			Script::BindFunction<decltype(&UI::GetHeight), &UI::GetHeight>(true, "height");
			Script::BindFunction<decltype(&UI::Rect), &UI::Rect>(true, "rect(_,_,_,_,_)");
			Script::BindFunction<decltype(&UI::Text), &UI::Text>(true, "text(_,_,_,_,_,_)");
			Script::BindFunction<decltype(&UI::TextWidth), &UI::TextWidth>(true, "textWidth(_,_)");
			Script::BindFunction<decltype(&UI::IconFont), &UI::IconFont>(true, "iconFont(_,_)");
			Script::BindFunction<decltype(&UI::Icon), &UI::Icon>(true, "icon(_,_,_,_,_,_)");
			Script::BindFunction<decltype(&UI::WorldToScreen), &UI::WorldToScreen>(true, "worldToScreen(_)");
		}
		Script::EndClass();

		Script::BeginClass("Particles");
		{
			Script::BindFunction<decltype(&Particles::Emit), &Particles::Emit>(true, "emit(_,_,_,_,_,_,_,_,_,_)");
			Script::BindFunction<decltype(&Particles::Clear), &Particles::Clear>(true, "clear()");
			Script::BindCFunction(true, "play(_,_)", [](WrenVM* vm)
				{
					Particles::Play(ScriptArg<String>::Get(vm, 1), ScriptArg<Vec3>::Get(vm, 2));
				});
			Script::BindCFunction(true, "play(_,_,_)", [](WrenVM* vm)
				{
					Particles::Play(ScriptArg<String>::Get(vm, 1), ScriptArg<Vec3>::Get(vm, 2), ScriptArg<Quat>::Get(vm, 3));
				});
			Script::BindCFunction(true, "playAlong(_,_,_)", [](WrenVM* vm)
				{
					Particles::PlayAlong(ScriptArg<String>::Get(vm, 1), ScriptArg<Vec3>::Get(vm, 2), ScriptArg<Vec3>::Get(vm, 3));
				});
			Script::BindFunction<decltype(&Particles::GetLiveCount), &Particles::GetLiveCount>(true, "liveCount");
		}
		Script::EndClass();

		Script::BeginClass<Shader>("Shader");
		{
			Script::BindFunction<decltype(&Shader::GetSource), &Shader::GetSource>(false, "source");
		}
		Script::EndClass();

		Script::BeginClass<Texture>("Texture");
		{
		}
		Script::EndClass();

		Script::BeginClass<ScriptMaterial, String>("Material");
		{
			Script::BindCFunction(true, "load(_)", [](WrenVM* vm)
				{
					ScriptMaterial material;
					material.res = Resource<Material>(ScriptArg<String>::Get(vm, 1));
					ScriptArg<ScriptMaterial>::Set(vm, 0, material);
				});
			Script::BindCFunction(false, "setFloat(_,_)", [](WrenVM* vm)
				{
					auto& m = ScriptArg<ScriptMaterial&>::Get(vm, 0);
					if (m.res) m.res.GetData().SetValue(ScriptArg<String>::Get(vm, 1), ScriptArg<f32>::Get(vm, 2));
				});
			Script::BindCFunction(false, "setColor(_,_)", [](WrenVM* vm)
				{
					auto& m = ScriptArg<ScriptMaterial&>::Get(vm, 0);
					if (m.res) m.res.GetData().SetValue(ScriptArg<String>::Get(vm, 1), ScriptArg<Vec4>::Get(vm, 2));
				});
			Script::BindCFunction(false, "setVector(_,_)", [](WrenVM* vm)
				{
					auto& m = ScriptArg<ScriptMaterial&>::Get(vm, 0);
					if (m.res) m.res.GetData().SetValue(ScriptArg<String>::Get(vm, 1), ScriptArg<Vec4>::Get(vm, 2));
				});
			Script::BindCFunction(false, "getFloat(_)", [](WrenVM* vm)
				{
					auto& m = ScriptArg<ScriptMaterial&>::Get(vm, 0);
					ScriptArg<f32>::Set(vm, 0, m.res ? m.res.GetData().GetValue(ScriptArg<String>::Get(vm, 1)).x : 0.0f);
				});
			Script::BindCFunction(false, "isValid", [](WrenVM* vm)
				{
					auto& m = ScriptArg<ScriptMaterial&>::Get(vm, 0);
					ScriptArg<bool>::Set(vm, 0, m.res && m.res.GetData().GetShader());
				});
		}
		Script::EndClass();

		Script::BeginClass<RenderView>("RenderCamera");
		{
			Script::BindGetter<RenderView, u32, &RenderView::width>("width");
			Script::BindGetter<RenderView, u32, &RenderView::height>("height");
			Script::BindGetter<RenderView, Vec3, &RenderView::position>("position");
			Script::BindGetter<RenderView, bool, &RenderView::sceneView>("isSceneView");
			Script::BindGetter<RenderView, bool, &RenderView::preview>("isPreview");
		}
		Script::EndClass();

		Script::BeginClass("RenderContext");
		{
			// Render textures are passed around as numbers; null means the camera's own target.
			static auto GetTarget = [](WrenVM* vm, i32 slot)
			{
				return wrenGetSlotType(vm, slot) == WREN_TYPE_NUM ? (GraphicsHandle)wrenGetSlotDouble(vm, slot) : INVALID_GRAPHICS_HANDLE;
			};
			static auto GetMaterial = [](WrenVM* vm, i32 slot) -> const Material*
			{
				if (wrenGetSlotType(vm, slot) != WREN_TYPE_FOREIGN)
					return nullptr;
				auto& m = ScriptArg<ScriptMaterial&>::Get(vm, slot);
				return m.res ? &m.res.GetData() : nullptr;
			};

			Script::BindCFunction(true, "temporary(_,_)", [](WrenVM* vm)
				{
					wrenSetSlotDouble(vm, 0, (double)RenderContext::GetTemporary(ScriptArg<f32>::Get(vm, 1), ScriptArg<bool>::Get(vm, 2)));
				});
			Script::BindCFunction(true, "width(_)", [](WrenVM* vm) { ScriptArg<u32>::Set(vm, 0, RenderContext::GetWidth(GetTarget(vm, 1))); });
			Script::BindCFunction(true, "height(_)", [](WrenVM* vm) { ScriptArg<u32>::Set(vm, 0, RenderContext::GetHeight(GetTarget(vm, 1))); });
			Script::BindCFunction(true, "depth(_)", [](WrenVM* vm)
				{
					const GraphicsHandle depth = RenderContext::GetDepth(GetTarget(vm, 1));
					if (depth == INVALID_GRAPHICS_HANDLE)
						wrenSetSlotNull(vm, 0);
					else
						wrenSetSlotDouble(vm, 0, (double)depth);
				});
			// True in the fixed-function preview (Shader::IsFixedFunction): no post effects, no sky,
			// no shadows, as a GPU without shaders would draw.
			Script::BindCFunction(true, "fixedFunction", [](WrenVM* vm) { ScriptArg<bool>::Set(vm, 0, Shader::IsFixedFunction()); });
			Script::BindCFunction(true, "setTarget(_)", [](WrenVM* vm) { RenderContext::SetTarget(GetTarget(vm, 1)); });
			Script::BindCFunction(true, "clear(_,_)", [](WrenVM* vm) { RenderContext::Clear(ScriptArg<Vec4>::Get(vm, 1), ScriptArg<bool>::Get(vm, 2)); });
			Script::BindCFunction(true, "clearBackground()", [](WrenVM* vm) { RenderContext::ClearBackground(); });
			Script::BindCFunction(true, "drawShadows()", [](WrenVM* vm) { RenderContext::DrawShadows(); });
			Script::BindCFunction(true, "drawShadows(_,_,_)", [](WrenVM* vm)
				{
					RenderContext::DrawShadows((u32)ScriptArg<f32>::Get(vm, 1), (u32)ScriptArg<f32>::Get(vm, 2), ScriptArg<bool>::Get(vm, 3));
				});
			Script::BindCFunction(true, "setupCamera()", [](WrenVM* vm) { RenderContext::SetupCamera(); });
			Script::BindCFunction(true, "drawRenderers(_,_,_)", [](WrenVM* vm)
				{
					RenderContext::DrawRenderers(RenderQueue((i32)wrenGetSlotDouble(vm, 1)), (u32)wrenGetSlotDouble(vm, 2), GetMaterial(vm, 3));
				});
			Script::BindCFunction(true, "drawSky(_)", [](WrenVM* vm)
				{
					if (const Material* material = GetMaterial(vm, 1))
						RenderContext::DrawSky(*material);
				});
			Script::BindCFunction(true, "drawParticles()", [](WrenVM* vm) { RenderContext::DrawParticles(); });
			Script::BindCFunction(true, "drawGizmos()", [](WrenVM* vm) { RenderContext::DrawGizmos(); });
			Script::BindCFunction(true, "setGlobalTexture(_,_)", [](WrenVM* vm)
				{
					RenderContext::SetGlobalTexture(ScriptArg<String>::Get(vm, 1), GetTarget(vm, 2));
				});
			// The shadow pass, step by step (RenderContext.drawShadows does all of it at once).
			Script::BindCFunction(true, "viewPosition", [](WrenVM* vm) { ScriptArg<Vec3>::Set(vm, 0, RenderContext::GetView().position); });
			Script::BindCFunction(true, "beginShadows(_)", [](WrenVM* vm) { RenderContext::BeginShadows((u32)ScriptArg<f32>::Get(vm, 1)); });
			Script::BindCFunction(true, "shadowCasters(_,_)", [](WrenVM* vm)
				{
					i32 lights[4];
					f32 strengths[4];
					const u32 count = RenderContext::FindShadowCasters(ScriptArg<Vec3>::Get(vm, 1), (u32)ScriptArg<f32>::Get(vm, 2), lights, strengths);
					wrenEnsureSlots(vm, 2);
					wrenSetSlotNewList(vm, 0);
					for (u32 i = 0; i < count; ++i)
					{
						wrenSetSlotDouble(vm, 1, (double)lights[i]);
						wrenInsertInList(vm, 0, -1, 1);
						wrenSetSlotDouble(vm, 1, (double)strengths[i]);
						wrenInsertInList(vm, 0, -1, 1);
					}
				});
			Script::BindCFunction(true, "setShadowCaster(_,_,_)", [](WrenVM* vm)
				{
					RenderContext::SetShadowCaster((u32)ScriptArg<f32>::Get(vm, 1), (i32)ScriptArg<f32>::Get(vm, 2), ScriptArg<f32>::Get(vm, 3));
				});
			Script::BindCFunction(true, "drawShadowFace(_,_)", [](WrenVM* vm)
				{
					RenderContext::DrawShadowFace((u32)ScriptArg<f32>::Get(vm, 1), (u32)ScriptArg<f32>::Get(vm, 2));
				});
			Script::BindCFunction(true, "endShadows(_)", [](WrenVM* vm) { RenderContext::EndShadows(ScriptArg<bool>::Get(vm, 1)); });
			Script::BindCFunction(true, "blit(_,_,_)", [](WrenVM* vm)
				{
					const Material* material = GetMaterial(vm, 3);
					if (material)
						RenderContext::Blit(GetTarget(vm, 1), GetTarget(vm, 2), *material);
				});
		}
		Script::EndClass();

		Script::BeginClass<Mesh>("Mesh");
		{
		}
		Script::EndClass();
	}
	Script::EndModule();

	Script::BeginModule("physics");
	{
		Script::BeginClass<ColliderShape, i32>("ColliderShape");
		{
			Script::BindEnumVal<ColliderShape, i32, ColliderShape::PLANE>("plane");
			Script::BindEnumVal<ColliderShape, i32, ColliderShape::BOX>("box");
			Script::BindEnumVal<ColliderShape, i32, ColliderShape::SPHERE>("sphere");
			Script::BindEnumVal<ColliderShape, i32, ColliderShape::CAPSULE>("capsule");
			Script::BindEnumVal<ColliderShape, i32, ColliderShape::MESH>("mesh");
		}
		Script::EndClass();

		Script::BeginClass<ColliderAxis, i32>("ColliderAxis");
		{
			Script::BindEnumVal<ColliderAxis, i32, ColliderAxis::AXIS_X>("axisX");
			Script::BindEnumVal<ColliderAxis, i32, ColliderAxis::AXIS_Y>("axisY");
			Script::BindEnumVal<ColliderAxis, i32, ColliderAxis::AXIS_Z>("axisZ");
		}
		Script::EndClass();

		Script::BeginClass<ColliderFlags, i32>("ColliderFlags");
		{
			// TODO: Make this without an explicit wren function
			Script::BindCFunction(false, "|(_)", [](WrenVM* vm) { ScriptArg<ColliderFlags>::Set(vm, 0, ScriptArg<ColliderFlags>::Get(vm, 0) | ScriptArg<ColliderFlags>::Get(vm, 1)); });
			Script::BindCFunction(false, "&(_)", [](WrenVM* vm) { ScriptArg<ColliderFlags>::Set(vm, 0, ScriptArg<ColliderFlags>::Get(vm, 0) & ScriptArg<ColliderFlags>::Get(vm, 1)); });
			Script::BindCFunction(false, "^(_)", [](WrenVM* vm) { ScriptArg<ColliderFlags>::Set(vm, 0, ScriptArg<ColliderFlags>::Get(vm, 0) ^ ScriptArg<ColliderFlags>::Get(vm, 1)); });

			Script::BindEnumVal<ColliderFlags, i32, ColliderFlags::DYNAMIC>("dynamic");
			Script::BindEnumVal<ColliderFlags, i32, ColliderFlags::STATIC>("Static");
			Script::BindEnumVal<ColliderFlags, i32, ColliderFlags::KINEMATIC>("kinematic");
			Script::BindEnumVal<ColliderFlags, i32, ColliderFlags::CHARACTER>("character");
		}
		Script::EndClass();

		Script::BeginClass<CollisionFlags, i32>("CollisionFlags");
		{
			// TODO: Make this without an explicit wren function
			Script::BindCFunction(false, "|(_)", [](WrenVM* vm) { ScriptArg<CollisionFlags>::Set(vm, 0, ScriptArg<CollisionFlags>::Get(vm, 0) | ScriptArg<CollisionFlags>::Get(vm, 1)); });
			Script::BindCFunction(false, "&(_)", [](WrenVM* vm) { ScriptArg<CollisionFlags>::Set(vm, 0, ScriptArg<CollisionFlags>::Get(vm, 0) & ScriptArg<CollisionFlags>::Get(vm, 1)); });
			Script::BindCFunction(false, "^(_)", [](WrenVM* vm) { ScriptArg<CollisionFlags>::Set(vm, 0, ScriptArg<CollisionFlags>::Get(vm, 0) ^ ScriptArg<CollisionFlags>::Get(vm, 1)); });
			
			Script::BindEnumVal<CollisionFlags, i32, CollisionFlags::DEFAULT>("default");
			Script::BindEnumVal<CollisionFlags, i32, CollisionFlags::STATIC>("Static");
			Script::BindEnumVal<CollisionFlags, i32, CollisionFlags::KINEMATIC>("kinematic");
			Script::BindEnumVal<CollisionFlags, i32, CollisionFlags::DEBRIS>("debris");
			Script::BindEnumVal<CollisionFlags, i32, CollisionFlags::TRIGGER>("trigger");
			Script::BindEnumVal<CollisionFlags, i32, CollisionFlags::CHARACTER>("character");
			Script::BindEnumVal<CollisionFlags, i32, CollisionFlags::ALL>("all");
		}
		Script::EndClass();

		Script::BeginClass<CastHitResult>("CastHitResult");
		{
			Script::BindGetter<CastHitResult, decltype(CastHitResult::hasHit), &CastHitResult::hasHit>("hasHit");
			Script::BindGetter<CastHitResult, decltype(CastHitResult::point), &CastHitResult::point>("point");
			Script::BindGetter<CastHitResult, decltype(CastHitResult::normal), &CastHitResult::normal>("normal");

			Script::BindCFunction(false, "gameObject", [](WrenVM* vm)
				{
					// Null when the collider belongs to no object (yet), e.g. one spawned this frame.
					const auto& hit = ScriptArg<const CastHitResult&>::Get(vm, 0);
					const auto* gameObj = hit.hasHit ? GameObject::TryFind(Scene::GetCurrent(), hit.id) : nullptr;
					if (gameObj)
						gameObj->Bind();
					else
						wrenSetSlotNull(vm, 0);
				});
		}
		Script::EndClass();

		Script::BeginClass("Physics");
		{
			Script::BindFunction<decltype(&Physics::RayCast), &Physics::RayCast>(true, "rayCast(_,_,_,_,_)");
			Script::BindFunction<decltype(&Physics::RayCastAll), &Physics::RayCastAll>(true, "rayCastAll(_,_,_,_,_)");
			Script::BindFunction<decltype(&Physics::SphereCast), &Physics::SphereCast>(true, "sphereCast(_,_,_,_,_,_)");
			Script::BindFunction<decltype(&Physics::SphereCastAll), &Physics::SphereCastAll>(true, "sphereCastAll(_,_,_,_,_,_)");
		}
		Script::EndClass();

		Script::BeginClass("Navigation");
		{
			Script::BindFunction<decltype(&Navigation::FindPath), &Navigation::FindPath>(true, "findPath(_,_)");
			Script::BindFunction<decltype(&Navigation::Raycast), &Navigation::Raycast>(true, "canWalk(_,_)");
			Script::BindCFunction(true, "nearestPoint(_)", [](WrenVM* vm)
				{
					Vec3 out;
					if (Navigation::NearestPoint(ScriptArg<Vec3>::Get(vm, 1), out))
						ScriptArg<Vec3>::Set(vm, 0, out);
					else
						wrenSetSlotNull(vm, 0);
				});
			Script::BindCFunction(true, "randomPoint(_,_)", [](WrenVM* vm)
				{
					Vec3 out;
					if (Navigation::RandomPoint(ScriptArg<Vec3>::Get(vm, 1), ScriptArg<f32>::Get(vm, 2), out))
						ScriptArg<Vec3>::Set(vm, 0, out);
					else
						wrenSetSlotNull(vm, 0);
				});
		}
		Script::EndClass();
	}
	Script::EndModule();
	
	Script::BeginModule("audio");
	{
		Script::BeginClass("Audio");
		{
			Script::BindFunction<decltype(&Audio::Preload), &Audio::Preload>(true, "preload(_)");
			Script::BindFunction<decltype(&Audio::Play), &Audio::Play>(true, "play(_,_,_)");
			Script::BindFunction<decltype(&Audio::PlayAt), &Audio::PlayAt>(true, "playAt(_,_,_,_)");
			Script::BindFunction<decltype(&Audio::PlayMusic), &Audio::PlayMusic>(true, "playMusic(_,_,_)");
			Script::BindFunction<decltype(&Audio::StopMusic), &Audio::StopMusic>(true, "stopMusic(_)");
			Script::BindFunction<decltype(&Audio::StopAll), &Audio::StopAll>(true, "stopAll()");
			Script::BindFunction<decltype(&Audio::SetMasterVolume), &Audio::SetMasterVolume>(true, "masterVolume=(_)");
		}
		Script::EndClass();
	}
	Script::EndModule();

	NetworkScript::BindApi();

	Script::BeginModule("framework");
	{
		Script::BeginClass<GameObjectData>("GameObjectData");
		{
			Script::BindCFunction(false, "type", GetTypeGameObjectData);
			Script::BindCFunction(true, "create(_)", CreateGameObjectData);
			Script::BindCFunction(true, "load(_)", LoadGameObjectData);
		}
		Script::EndClass();

		Script::BeginClass<GameObjectBase>("GameObjectBase", ConstructGameObjectBase, FinalizeGameObjectBase);
		{
			Script::BindFunction<decltype(&GameObjectBase::Initialize), &GameObjectBase::Initialize>(false, "initialize(_)");
			Script::BindFunction<decltype(&GameObjectBase::Destroy), &GameObjectBase::Destroy>(false, "destroy()");
			Script::BindFunction<decltype(&GameObjectBase::GetEntity), &GameObjectBase::GetEntity>(false, "entity");
			Script::BindFunction<decltype(&GameObjectBase::GetName), &GameObjectBase::GetName>(false, "name");
			Script::BindFunction<decltype(&GameObjectBase::SetName), &GameObjectBase::SetName>(false, "name=(_)");
			Script::BindCFunction(false, "property(_)", GameObjectBaseProperty);
			Script::BindCFunction(false, "netId", NetworkScript::GameObjectNetId);
			Script::BindCFunction(false, "netId=(_)", NetworkScript::GameObjectSetNetId);
			Script::BindCFunction(false, "authority", NetworkScript::GameObjectAuthority);
			Script::BindCFunction(false, "authority=(_)", NetworkScript::GameObjectSetAuthority);
			Script::BindCFunction(false, "isAuthority", NetworkScript::GameObjectIsAuthority);
			Script::BindCFunction(false, "syncTransform", NetworkScript::GameObjectSyncTransform);
			Script::BindCFunction(false, "syncTransform=(_)", NetworkScript::GameObjectSetSyncTransform);
			Script::BindCFunction(false, "rpc_(_,_,_,_)", NetworkScript::GameObjectRpc);
		}
		Script::EndClass();

		Script::BeginClass("GameObject");
		{
			Script::BindCFunction(true, "register(_)", RegisterGameObject);
		}
		Script::EndClass();

		Script::BeginClass<DataAssetRef>("DataAssetBase");
		{
			Script::BindCFunction(false, "property(_)", DataAssetBaseProperty);
			Script::BindCFunction(false, "path", [](WrenVM* vm) { ScriptArg<String>::Set(vm, 0, ScriptArg<DataAssetRef&>::Get(vm, 0).res.GetPath()); });
			Script::BindCFunction(false, "className", [](WrenVM* vm)
				{
					const auto& ref = ScriptArg<DataAssetRef&>::Get(vm, 0);
					ScriptArg<String>::Set(vm, 0, ref.res ? ref.res.GetData().className : String());
				});
			Script::BindCFunction(true, "load_(_)", LoadDataAsset);
		}
		Script::EndClass();

		Script::BeginClass<Scene>("Scene");
		{
			Script::BindFunction<decltype(&Scene::RequestLoad), &Scene::RequestLoad>(true, "load(_)");
			Script::BindFunction<decltype(&Scene::GetCurrentPath), &Scene::GetCurrentPath>(true, "path");
			Script::BindCFunction(true, "serial", [](WrenVM* vm) { wrenSetSlotDouble(vm, 0, Scene::GetCurrent().GetLoadSerial()); });
		}
		Script::EndClass();

		Script::BeginComponentClass<Animator>("Animator");
		{
			Script::BindFunction<decltype(&Animator::GetCurrent), &Animator::GetCurrent>(false, "current");
			Script::BindFunction<decltype(&Animator::SetCurrent), &Animator::SetCurrent>(false, "current=(_)");

			Script::BindFunction<decltype(&Animator::HasEnded), &Animator::HasEnded>(false, "hasEnded");
			Script::BindFunction<decltype(&Animator::GetDuration), &Animator::GetDuration>(false, "duration(_)");

			Script::BindFunction<decltype(&Animator::GetSpeed), &Animator::GetSpeed>(false, "speed");
			Script::BindFunction<decltype(&Animator::SetSpeed), &Animator::SetSpeed>(false, "speed=(_)");
			Script::BindFunction<decltype(&Animator::GetBlendTime), &Animator::GetBlendTime>(false, "blendTime");
			Script::BindFunction<decltype(&Animator::SetBlendTime), &Animator::SetBlendTime>(false, "blendTime=(_)");
			Script::BindFunction<decltype(&Animator::GetLooping), &Animator::GetLooping>(false, "looping");
			Script::BindFunction<decltype(&Animator::SetLooping), &Animator::SetLooping>(false, "looping=(_)");

			Script::BindFunction<decltype(&Animator::GetBoneMatrix), &Animator::GetBoneMatrix>(false, "getBoneMatrix(_)");
			Script::BindFunction<decltype(&Animator::GetSocketMatrix), &Animator::GetSocketMatrix>(false, "getSocketMatrix(_)");
			Script::BindFunction<decltype(&Animator::GetTime), &Animator::GetTime>(false, "time");
			Script::BindFunction<decltype(&Animator::SetTime), &Animator::SetTime>(false, "time=(_)");
			Script::BindFunction<decltype(&Animator::GetFiredEventCount), &Animator::GetFiredEventCount>(false, "eventCount_");
			Script::BindFunction<decltype(&Animator::GetFiredEvent), &Animator::GetFiredEvent>(false, "event_(_)");

			Script::BindFunction<decltype(&Animator::GetLayerMask), &Animator::GetLayerMask>(false, "layerMask");
			Script::BindFunction<decltype(&Animator::SetLayerMask), &Animator::SetLayerMask>(false, "layerMask=(_)");
			Script::BindFunction<decltype(&Animator::GetLayerCurrent), &Animator::GetLayerCurrent>(false, "layerCurrent");
			Script::BindFunction<decltype(&Animator::SetLayerCurrent), &Animator::SetLayerCurrent>(false, "layerCurrent=(_)");
			Script::BindFunction<decltype(&Animator::PlayLayer), &Animator::PlayLayer>(false, "layerPlay(_)");
			Script::BindFunction<decltype(&Animator::LayerHasEnded), &Animator::LayerHasEnded>(false, "layerHasEnded");
			Script::BindFunction<decltype(&Animator::GetLayerSpeed), &Animator::GetLayerSpeed>(false, "layerSpeed");
			Script::BindFunction<decltype(&Animator::SetLayerSpeed), &Animator::SetLayerSpeed>(false, "layerSpeed=(_)");
			Script::BindFunction<decltype(&Animator::GetLayerLooping), &Animator::GetLayerLooping>(false, "layerLooping");
			Script::BindFunction<decltype(&Animator::SetLayerLooping), &Animator::SetLayerLooping>(false, "layerLooping=(_)");
			Script::BindFunction<decltype(&Animator::GetLayerWeight), &Animator::GetLayerWeight>(false, "layerWeight");
			Script::BindFunction<decltype(&Animator::SetLayerWeight), &Animator::SetLayerWeight>(false, "layerWeight=(_)");
		}
		Script::EndClass();

		Script::BeginComponentClass<Attributes>("Attributes");
		{
		}
		Script::EndClass();

		Script::BeginComponentClass<AudioListener>("AudioListener");
		{
		}
		Script::EndClass();

		Script::BeginComponentClass<AudioSource>("AudioSource");
		{
			Script::BindFunction<decltype(&AudioSource::GetClip), &AudioSource::GetClip>(false, "clip");
			Script::BindFunction<decltype(&AudioSource::SetClip), &AudioSource::SetClip>(false, "clip=(_)");
			Script::BindFunction<decltype(&AudioSource::GetVolume), &AudioSource::GetVolume>(false, "volume");
			Script::BindFunction<decltype(&AudioSource::SetVolume), &AudioSource::SetVolume>(false, "volume=(_)");
			Script::BindFunction<decltype(&AudioSource::GetPitch), &AudioSource::GetPitch>(false, "pitch");
			Script::BindFunction<decltype(&AudioSource::SetPitch), &AudioSource::SetPitch>(false, "pitch=(_)");
			Script::BindFunction<decltype(&AudioSource::Play), &AudioSource::Play>(false, "play()");
			Script::BindFunction<decltype(&AudioSource::Stop), &AudioSource::Stop>(false, "stop()");
			Script::BindFunction<decltype(&AudioSource::IsPlaying), &AudioSource::IsPlaying>(false, "isPlaying");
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

		Script::BeginComponentClass<CharacterController>("CharacterController");
		{
			Script::BindFunction<decltype(&CharacterController::GetOffset), &CharacterController::GetOffset>(false, "offset");
			Script::BindFunction<decltype(&CharacterController::SetOffset), &CharacterController::SetOffset>(false, "offset=(_)");
			Script::BindFunction<decltype(&CharacterController::GetWidth), &CharacterController::GetWidth>(false, "width");
			Script::BindFunction<decltype(&CharacterController::SetWidth), &CharacterController::SetWidth>(false, "width=(_)");
			Script::BindFunction<decltype(&CharacterController::GetHeight), &CharacterController::GetHeight>(false, "height");
			Script::BindFunction<decltype(&CharacterController::SetHeight), &CharacterController::SetHeight>(false, "height=(_)");

			Script::BindFunction<decltype(&CharacterController::SetMoveVector), &CharacterController::SetMoveVector>(false, "moveVector=(_)");
			Script::BindFunction<decltype(&CharacterController::SetLinearVelocity), &CharacterController::SetLinearVelocity>(false, "linearVelocity=(_)");
			Script::BindFunction<decltype(&CharacterController::SetRotation), &CharacterController::SetRotation>(false, "rotation=(_)");
			Script::BindFunction<decltype(&CharacterController::ApplyImpulse), &CharacterController::ApplyImpulse>(false, "applyImpulse(_)");
			Script::BindFunction<decltype(&CharacterController::IsSolid), &CharacterController::IsSolid>(false, "solid");
			Script::BindFunction<decltype(&CharacterController::SetSolid), &CharacterController::SetSolid>(false, "solid=(_)");
		}
		Script::EndClass();

		Script::BeginComponentClass<Collider>("Collider");
		{
			Script::BindFunction<decltype(&Collider::IsFitToMesh), &Collider::IsFitToMesh>(false, "fitToMesh");
			Script::BindFunction<decltype(&Collider::SetFitToMesh), &Collider::SetFitToMesh>(false, "fitToMesh=(_)");
		}
		Script::EndClass();

		Script::BeginComponentClass<Light>("Light");
		{
			Script::BindFunction<decltype(&Light::GetIntensity), &Light::GetIntensity>(false, "intensity");
			Script::BindFunction<decltype(&Light::SetIntensity), &Light::SetIntensity>(false, "intensity=(_)");

			Script::BindFunction<decltype(&Light::GetConstant), &Light::GetConstant>(false, "constant");
			Script::BindFunction<decltype(&Light::SetConstant), &Light::SetConstant>(false, "constant=(_)");

			Script::BindFunction<decltype(&Light::GetLinear), &Light::GetLinear>(false, "linear");
			Script::BindFunction<decltype(&Light::SetLinear), &Light::SetLinear>(false, "linear=(_)");

			Script::BindFunction<decltype(&Light::GetQuadratic), &Light::GetQuadratic>(false, "quadratic");
			Script::BindFunction<decltype(&Light::SetQuadratic), &Light::SetQuadratic>(false, "quadratic=(_)");

			Script::BindFunction<decltype(&Light::GetColor), &Light::GetColor>(false, "color");
			Script::BindFunction<decltype(&Light::SetColor), &Light::SetColor>(false, "color=(_)");

			Script::BindFunction<decltype(&Light::GetShadowIgnoreLayers), &Light::GetShadowIgnoreLayers>(false, "shadowIgnoreLayers");
			Script::BindFunction<decltype(&Light::SetShadowIgnoreLayers), &Light::SetShadowIgnoreLayers>(false, "shadowIgnoreLayers=(_)");
		}
		Script::EndClass();

		Script::BeginComponentClass<MeshFilter>("MeshFilter");
		{
			//Script::BindFunction<decltype(&MeshFilter::GetMesh), &MeshFilter::GetMesh>(false, "mesh");
			//Script::BindFunction<decltype(&MeshFilter::SetMesh), &MeshFilter::SetMesh>(false, "mesh=(_)");
		}
		Script::EndClass();
		
		Script::BeginComponentClass<MeshRenderer>("MeshRenderer");
		{
			Script::BindFunction<decltype(&MeshRenderer::GetHighlight), &MeshRenderer::GetHighlight>(false, "highlight");
			Script::BindFunction<decltype(&MeshRenderer::SetHighlight), &MeshRenderer::SetHighlight>(false, "highlight=(_)");
			Script::BindFunction<decltype(&MeshRenderer::GetLayers), &MeshRenderer::GetLayers>(false, "layers");
			Script::BindFunction<decltype(&MeshRenderer::SetLayers), &MeshRenderer::SetLayers>(false, "layers=(_)");

			// Per-renderer material property values (the shader's "#pragma property" names).
			Script::BindCFunction(false, "setFloat(_,_)", [](WrenVM* vm)
				{
					ScriptArg<MeshRenderer&>::Get(vm, 0).SetPropertyOverride(ScriptArg<String>::Get(vm, 1), Vec4(ScriptArg<f32>::Get(vm, 2), 0, 0, 0));
				});
			Script::BindCFunction(false, "setColor(_,_)", [](WrenVM* vm)
				{
					ScriptArg<MeshRenderer&>::Get(vm, 0).SetPropertyOverride(ScriptArg<String>::Get(vm, 1), ScriptArg<Vec4>::Get(vm, 2));
				});
			Script::BindCFunction(false, "setVector(_,_)", [](WrenVM* vm)
				{
					ScriptArg<MeshRenderer&>::Get(vm, 0).SetPropertyOverride(ScriptArg<String>::Get(vm, 1), ScriptArg<Vec4>::Get(vm, 2));
				});
			Script::BindCFunction(false, "clearProperty(_)", [](WrenVM* vm)
				{
					ScriptArg<MeshRenderer&>::Get(vm, 0).ClearPropertyOverride(ScriptArg<String>::Get(vm, 1));
				});
			Script::BindCFunction(false, "clearProperties()", [](WrenVM* vm)
				{
					ScriptArg<MeshRenderer&>::Get(vm, 0).ClearPropertyOverrides();
				});
		}
		Script::EndClass();

		Script::BeginComponentClass<RigidBody>("RigidBody");
		{
		}
		Script::EndClass();

		Script::BeginComponentClass<ParticleSystem>("ParticleSystem");
		{
			Script::BindFunction<decltype(&ParticleSystem::GetEffectPath), &ParticleSystem::GetEffectPath>(false, "effect");
			Script::BindFunction<decltype(&ParticleSystem::SetEffectPath), &ParticleSystem::SetEffectPath>(false, "effect=(_)");
			Script::BindFunction<decltype(&ParticleSystem::GetPlayOnStart), &ParticleSystem::GetPlayOnStart>(false, "playOnStart");
			Script::BindFunction<decltype(&ParticleSystem::SetPlayOnStart), &ParticleSystem::SetPlayOnStart>(false, "playOnStart=(_)");
			Script::BindFunction<decltype(&ParticleSystem::GetSimulationSpeed), &ParticleSystem::GetSimulationSpeed>(false, "speed");
			Script::BindFunction<decltype(&ParticleSystem::SetSimulationSpeed), &ParticleSystem::SetSimulationSpeed>(false, "speed=(_)");
			Script::BindFunction<decltype(&ParticleSystem::GetDestroyWhenDone), &ParticleSystem::GetDestroyWhenDone>(false, "destroyWhenDone");
			Script::BindFunction<decltype(&ParticleSystem::SetDestroyWhenDone), &ParticleSystem::SetDestroyWhenDone>(false, "destroyWhenDone=(_)");
			Script::BindFunction<decltype(&ParticleSystem::Play), &ParticleSystem::Play>(false, "play()");
			Script::BindCFunction(false, "stop()", [](WrenVM* vm) { ScriptArg<ParticleSystem&>::Get(vm, 0).Stop(false); });
			Script::BindCFunction(false, "stop(_)", [](WrenVM* vm) { ScriptArg<ParticleSystem&>::Get(vm, 0).Stop(ScriptArg<bool>::Get(vm, 1)); });
			Script::BindFunction<decltype(&ParticleSystem::IsPaused), &ParticleSystem::IsPaused>(false, "paused");
			Script::BindFunction<decltype(&ParticleSystem::SetPaused), &ParticleSystem::SetPaused>(false, "paused=(_)");
			Script::BindFunction<decltype(&ParticleSystem::Clear), &ParticleSystem::Clear>(false, "clear()");
			Script::BindCFunction(false, "emit(_)", [](WrenVM* vm) { ScriptArg<ParticleSystem&>::Get(vm, 0).Emit(ScriptArg<i32>::Get(vm, 1)); });
			Script::BindCFunction(false, "emit(_,_)", [](WrenVM* vm) { ScriptArg<ParticleSystem&>::Get(vm, 0).Emit(ScriptArg<i32>::Get(vm, 1), ScriptArg<i32>::Get(vm, 2)); });
			Script::BindFunction<decltype(&ParticleSystem::IsPlaying), &ParticleSystem::IsPlaying>(false, "isPlaying");
			Script::BindFunction<decltype(&ParticleSystem::IsAlive), &ParticleSystem::IsAlive>(false, "isAlive");
			Script::BindFunction<decltype(&ParticleSystem::GetParticleCount), &ParticleSystem::GetParticleCount>(false, "particleCount");
		}
		Script::EndClass();

		Script::BeginComponentClass<Spline>("Spline");
		{
		}
		Script::EndClass();

		Script::BeginComponentClass<Transform>("Transform");
		{
			Script::BindFunction<decltype(&Transform::GetPosition), &Transform::GetPosition>(false, "position");
			Script::BindFunction<decltype(&Transform::SetPosition), &Transform::SetPosition>(false, "position=(_)");
			Script::BindFunction<decltype(&Transform::GetRotation), &Transform::GetRotation>(false, "rotation");
			Script::BindFunction<decltype(&Transform::SetRotation), &Transform::SetRotation>(false, "rotation=(_)");
			Script::BindFunction<decltype(&Transform::GetScale), &Transform::GetScale>(false, "scale");
			Script::BindFunction<decltype(&Transform::SetScale), &Transform::SetScale>(false, "scale=(_)");
			Script::BindFunction<decltype(&Transform::GetMatrix), &Transform::GetMatrix>(false, "matrix");
			Script::BindFunction<decltype(&Transform::SetMatrix), &Transform::SetMatrix>(false, "matrix=(_)");
		}
		Script::EndClass();
	}
	Script::EndModule();
}

void Script::RegisterClass(TypeId typeId)
{
	if (s_foreignClassRegistry.find(typeId) == s_foreignClassRegistry.end())
	{
		ScriptClassInfo info;
		info.moduleName = s_moduleName;
		info.className = s_className;
		info.typeId = typeId;

		s_foreignClassRegistry.insert(std::make_pair(typeId, info));
	}
}

const ScriptClassInfo& Script::GetClassInfo(TypeId typeId)
{
	auto it = s_foreignClassRegistry.find(typeId);
	GAUNTLET_ASSERT(it != s_foreignClassRegistry.end(), "Class is not registered!");
	return it->second;
}

void Script::SetClass(WrenVM* vm, i32 slot, TypeId typeId)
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
	s_foreignConstructors.insert(std::make_pair(hash, func));
}

void Script::RegisterDestructor(WrenFinalizerFn func)
{
	const SizeType hash = GetClassHash(s_moduleName, s_className);
	s_foreignDestructors.insert(std::make_pair(hash, func));
}

void Script::RegisterFunction(bool isStatic, const char* signature, WrenForeignMethodFn func)
{
	const SizeType hash = GetMethodHash(s_moduleName, s_className, isStatic, signature);
	s_foreignMethods.insert(std::make_pair(hash, func));
}

void Script::EnsureSlots(WrenVM* vm, i32 numSlots)
{
	wrenEnsureSlots(vm, numSlots);
}

bool ScriptArg<bool>::Get(WrenVM* vm, i32 slot) { return wrenGetSlotBool(vm, slot); }
void ScriptArg<bool>::Set(WrenVM* vm, i32 slot, bool val) { wrenSetSlotBool(vm, slot, val); }

i32 ScriptArg<i32>::Get(WrenVM* vm, i32 slot) { return static_cast<i32>(wrenGetSlotDouble(vm, slot)); }
void ScriptArg<i32>::Set(WrenVM* vm, i32 slot, i32 val) { wrenSetSlotDouble(vm, slot, static_cast<f64>(val)); }

u32 ScriptArg<u32>::Get(WrenVM* vm, i32 slot) { return static_cast<u32>(wrenGetSlotDouble(vm, slot)); }
void ScriptArg<u32>::Set(WrenVM* vm, i32 slot, u32 val) { wrenSetSlotDouble(vm, slot, static_cast<f64>(val)); }

// TODO: I'm leaving this for now, however, for entity IDs this breaks since they exceed the max stable double value
u64 ScriptArg<u64>::Get(WrenVM* vm, i32 slot) { return static_cast<u64>(wrenGetSlotDouble(vm, slot)); }
void ScriptArg<u64>::Set(WrenVM* vm, i32 slot, u64 val) { wrenSetSlotDouble(vm, slot, static_cast<u64>(val)); }

f32 ScriptArg<f32>::Get(WrenVM* vm, i32 slot) { return static_cast<f32>(wrenGetSlotDouble(vm, slot)); }
void ScriptArg<f32>::Set(WrenVM* vm, i32 slot, f32 val) { wrenSetSlotDouble(vm, slot, static_cast<f64>(val)); }

f64 ScriptArg<f64>::Get(WrenVM* vm, i32 slot) { return wrenGetSlotDouble(vm, slot); }
void ScriptArg<f64>::Set(WrenVM* vm, i32 slot, f64 val) { wrenSetSlotDouble(vm, slot, val); }

const char* ScriptArg<const char*>::Get(WrenVM* vm, i32 slot) { return wrenGetSlotString(vm, slot); }
void ScriptArg<const char*>::Set(WrenVM* vm, i32 slot, const char* val) { wrenSetSlotString(vm, slot, val); }

String ScriptArg<String>::Get(WrenVM* vm, i32 slot) { return String(wrenGetSlotString(vm, slot)); }
void ScriptArg<String>::Set(WrenVM* vm, i32 slot, const String& val) { wrenSetSlotString(vm, slot, val.c_str()); }

String ScriptArg<String&>::Get(WrenVM* vm, i32 slot) { return String(wrenGetSlotString(vm, slot)); }
void ScriptArg<String&>::Set(WrenVM* vm, i32 slot, const String& val) { wrenSetSlotString(vm, slot, val.c_str()); }

String ScriptArg<const String&>::Get(WrenVM* vm, i32 slot) { return String(wrenGetSlotString(vm, slot)); }
void ScriptArg<const String&>::Set(WrenVM* vm, i32 slot, const String& val) { wrenSetSlotString(vm, slot, val.c_str()); }

void* ScriptArg<void*>::Get(WrenVM* vm, i32 slot) { return wrenGetSlotForeign(vm, slot); }
void* ScriptArg<void*>::Set(WrenVM* vm, i32 slot, i32 classSlot, SizeType size) { return wrenSetSlotNewForeign(vm, slot, classSlot, size); }

void ScriptArg<void*>::SetList(WrenVM* vm, i32 slot)
{
	wrenSetSlotNewList(vm, 0);
}

i32 ScriptArg<void*>::GetListCount(WrenVM* vm, i32 slot) { return wrenGetListCount(vm, slot); }
void ScriptArg<void*>::GetListElement(WrenVM* vm, i32 listSlot, i32 index, i32 elementSlot) { wrenGetListElement(vm, listSlot, index, elementSlot); }
void ScriptArg<void*>::SetListElement(WrenVM* vm, i32 listSlot, i32 index, i32 elementSlot) { wrenSetListElement(vm, listSlot, index, elementSlot); }

void ScriptArg<void*>::InsertInList(WrenVM* vm, i32 listSlot, i32 index, i32 elementSlot)
{
	wrenInsertInList(vm, listSlot, index, elementSlot);
}