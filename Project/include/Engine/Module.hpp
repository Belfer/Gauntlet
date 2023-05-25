#pragma once

namespace Engine
{
	using ModuleInitializeFn = void(*)();
	using ModuleBindApiFn = void(*)();
	using ModuleReloadFn = void(*)();
	using ModuleShutdownFn = void(*)();

	class Module
	{
	public:
		static void Register(ModuleInitializeFn initialize, ModuleReloadFn bindApi, ModuleReloadFn reload, ModuleShutdownFn shutdown);

	private:
		friend class Application;
		friend class Script;
		static void Initialize();
		static void BindApi();
		static void Reload();
		static void Shutdown();
	};
}