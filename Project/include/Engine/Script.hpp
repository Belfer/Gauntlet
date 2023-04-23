#pragma once

#include "Engine/Meta.hpp"
#include <string>

typedef struct WrenVM WrenVM;
typedef void (*WrenForeignMethodFn)(WrenVM* vm);

namespace Engine
{
	namespace script
	{
		namespace detail
		{
			template<typename T>
			struct SlotArg;

			template<>
			struct SlotArg<float>
			{
				static float Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, float val);
			};

			template<>
			struct SlotArg<double>
			{
				static double Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, double val);
			};

			template<>
			struct SlotArg<int>
			{
				static int Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, int val);
			};

			template<>
			struct SlotArg<unsigned>
			{
				static unsigned Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, unsigned val);
			};

			template<>
			struct SlotArg<bool>
			{
				static bool Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, bool val);
			};

			template<>
			struct SlotArg<const char*>
			{
				static const char* Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, const char* val);
			};

			template<>
			struct SlotArg<std::string>
			{
				static std::string Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, const std::string& val);
			};

			template<>
			struct SlotArg<std::string&>
			{
				static std::string Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, const std::string& val);
			};

			template<>
			struct SlotArg<const std::string&>
			{
				static std::string Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, const std::string& val);
			};

			template<typename R, typename... Args, std::size_t... index>
			R InvokeImpl(WrenVM* vm, R(*f)(Args...), std::index_sequence<index...>)
			{
				using Traits = meta::function_traits<typename std::remove_reference<decltype(f)>::type>;
				return f(SlotArg<typename Traits::template argument<index>::type>::Get(vm, index + 1)...);
			}

			template<typename R, typename... Args>
			R InvokeWithArguments(WrenVM* vm, R(*f)(Args...))
			{
				constexpr std::size_t arity = meta::function_traits<decltype(f)>::arity;
				return InvokeImpl(vm, f, std::make_index_sequence<arity>{});
			}

			template<bool retvoid>
			struct InvokeCall;

			template<>
			struct InvokeCall<true>
			{
				template<typename Function>
				static void Invoke(WrenVM* vm, Function&& f)
				{
					InvokeWithArguments(vm, std::forward<Function>(f));
				}
			};

			template<>
			struct InvokeCall<false>
			{
				template<typename Function>
				static void Invoke(WrenVM* vm, Function&& f)
				{
					using ReturnType = typename meta::function_traits<typename std::remove_reference<decltype(f)>::type>::return_type;
					SlotArg<ReturnType>::Set(vm, 0, InvokeWithArguments(vm, std::forward<Function>(f)));
				}
			};

			template<typename Signature, Signature>
			struct InvokeCallWrapper;

			template<typename R, typename... Args, R(*f)(Args...)>
			struct InvokeCallWrapper<R(*)(Args...), f>
			{
				static void Call(WrenVM* vm)
				{
					InvokeCall<std::is_void<R>::value>::Invoke(vm, f);
				}
			};
		}
	}

	class Script
	{
	public:
		static void Configure();
		
		static void Initialize();
		static void Shutdown();

		static void Update(float dt);
		static void Render();

		template<typename F, F f>
		static void BindFunction(const char* moduleName, const char* className, bool isStatic, const char* funcName)
		{
			RegisterFunction(moduleName, className, isStatic, funcName, script::detail::InvokeCallWrapper<decltype(f), f>::Call);
		}

	private:
		static void RegisterFunction(const char* moduleName, const char* className, bool isStatic, const char* signature, WrenForeignMethodFn func);
	};
}