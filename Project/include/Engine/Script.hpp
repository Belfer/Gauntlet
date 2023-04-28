#pragma once

#include "Engine/Meta.hpp"
#include <string>

typedef struct WrenVM WrenVM;
typedef void (*WrenForeignMethodFn)(WrenVM* vm);

namespace Engine
{
	class Script
	{
	public:
		static void Configure();
		
		static void Initialize();
		static void Shutdown();

		static void Update();
		static void Render();

		template<typename F, F f>
		static void BindFunction(const char* moduleName, const char* className, bool isStatic, const char* funcName);

	private:
		static void RegisterFunction(const char* moduleName, const char* className, bool isStatic, const char* signature, WrenForeignMethodFn func);
	};

	namespace script
	{
		namespace detail
		{
			template<typename T>
			struct InvokeArg;

			template<>
			struct InvokeArg<float>
			{
				static float Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, float val);
			};

			template<>
			struct InvokeArg<double>
			{
				static double Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, double val);
			};

			template<>
			struct InvokeArg<int>
			{
				static int Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, int val);
			};

			template<>
			struct InvokeArg<unsigned>
			{
				static unsigned Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, unsigned val);
			};

			template<>
			struct InvokeArg<bool>
			{
				static bool Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, bool val);
			};

			template<>
			struct InvokeArg<const char*>
			{
				static const char* Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, const char* val);
			};

			template<>
			struct InvokeArg<std::string>
			{
				static std::string Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, const std::string& val);
			};

			template<>
			struct InvokeArg<std::string&>
			{
				static std::string Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, const std::string& val);
			};

			template<>
			struct InvokeArg<const std::string&>
			{
				static std::string Get(WrenVM* vm, int slot);
				static void Set(WrenVM* vm, int slot, const std::string& val);
			};

			template<>
			struct InvokeArg<void*>
			{
				static void* Get(WrenVM* vm, int slot);
				//static void Set(WrenVM* vm, int slot, void* val);
			};

			// function pointer
			template<typename R, typename... Args, std::size_t... index>
			R InvokeImpl(WrenVM* vm, R(*f)(Args...), meta::index_sequence<index...>)
			{
				using Traits = meta::function_traits<meta::remove_reference_t<decltype(f)>>;
				return f(InvokeArg<typename Traits::template argument<index>::type>::Get(vm, index + 1)...);
			}

			// member function pointer
			template<typename R, typename C, typename... Args, std::size_t... index>
			R InvokeImpl(WrenVM* vm, R(C::* f)(Args...), meta::index_sequence<index...>)
			{
				using Traits = meta::function_traits<decltype(f)>;
				C* obj = static_cast<C*>(InvokeArg<void*>::Get(vm, 0));
				return (obj->*f)(InvokeArg<typename Traits::template ArgumentType<index>>::Get(vm, index + 1)...);
			}

			// function pointer
			template<typename R, typename... Args>
			R InvokeWithArguments(WrenVM* vm, R(*f)(Args...))
			{
				constexpr std::size_t arity = meta::function_traits<decltype(f)>::arity;
				return InvokeImpl(vm, f, meta::make_index_sequence<arity>{});
			}

			// member function pointer
			template<typename R, typename C, typename... Args>
			R InvokeWithArguments(WrenVM* vm, R(C::* f)(Args...))
			{
				constexpr std::size_t arity = meta::function_traits<decltype(f)>::arity;
				return InvokeImpl(vm, f, meta::make_index_sequence<arity>{});
			}

			template<bool RetVoid>
			struct InvokeCall;

			template<>
			struct InvokeCall<true>
			{
				// function pointer
				template<typename R, typename... Args>
				static void Invoke(WrenVM* vm, R(*f)(Args...))
				{
					InvokeWithArguments(vm, std::forward<R(*)(Args...)>(f));
				}

				// member function pointer
				template<typename R, typename C, typename... Args>
				static void Invoke(WrenVM* vm, R(C::* f)(Args...))
				{
					InvokeWithArguments(vm, std::forward<R(C::*)(Args...)>(f));
				}
			};

			template<>
			struct InvokeCall<false>
			{
				// function pointer
				template<typename R, typename... Args>
				static void Invoke(WrenVM* vm, R(*f)(Args...))
				{
					using ReturnType = typename meta::function_traits<meta::remove_reference_t<decltype(f)>>::return_type;
					InvokeArg<ReturnType>::Set(vm, 0, InvokeWithArguments(vm, std::forward<R(*)(Args...)>(f)));
				}

				// member function pointer
				template<typename R, typename C, typename... Args>
				static void Invoke(WrenVM* vm, R(C::* f)(Args...))
				{
					using ReturnType = typename meta::function_traits<meta::remove_reference_t<decltype(f)>>::return_type;
					InvokeArg<ReturnType>::Set(vm, 0, InvokeWithArguments(vm, std::forward<R(C::*)(Args...)>(f)));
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

			template<typename R, typename C, typename... Args, R(C::* f)(Args...)>
			struct InvokeCallWrapper<R(C::*)(Args...), f>
			{
				static void Call(WrenVM* vm)
				{
					InvokeCall<std::is_void<R>::value>::Invoke(vm, f);
				}
			};
		}
	}

	template<typename F, F f>
	void Script::BindFunction(const char* moduleName, const char* className, bool isStatic, const char* funcName)
	{
		RegisterFunction(moduleName, className, isStatic, funcName, script::detail::InvokeCallWrapper<decltype(f), f>::Call);
	}
}