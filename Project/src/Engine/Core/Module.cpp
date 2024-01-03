#include "Engine/Core/Module.hpp"
#include "Engine/Containers/List.hpp"

struct ModuleHandle
{
	ModuleInitializeFn Initialize = nullptr;
	ModuleBindApiFn BindApi = nullptr;
	ModuleReloadFn Reload = nullptr;
	ModuleShutdownFn Shutdown = nullptr;
};

static List<ModuleHandle> s_wrenModulesSource;

void Module::Register(ModuleInitializeFn initialize, ModuleReloadFn bindApi, ModuleReloadFn reload, ModuleShutdownFn shutdown)
{
	ModuleHandle module;
	module.Initialize = initialize;
	module.BindApi = bindApi;
	module.Reload = reload;
	module.Shutdown = shutdown;

	s_wrenModulesSource.Add(module);
}

void Module::Initialize()
{
	for (auto& module : s_wrenModulesSource)
		if (module.Initialize)
			module.Initialize();
}

void Module::BindApi()
{
	for (auto& module : s_wrenModulesSource)
		if (module.BindApi)
			module.BindApi();
}

void Module::Reload()
{
	for (auto& module : s_wrenModulesSource)
		if (module.Reload)
			module.Reload();
}

void Module::Shutdown()
{
	for (auto& module : s_wrenModulesSource)
		if (module.Shutdown)
			module.Shutdown();
}
