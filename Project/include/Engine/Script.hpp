#pragma once

#include "Engine/Meta.hpp"
#include "Engine/Guard.hpp"
#include "Engine/Type.hpp"
#include "Engine/Ecs.hpp"
#include "Engine/Resource.hpp"
#include <string>
#include <array>

typedef struct WrenVM WrenVM;
typedef struct WrenHandle WrenHandle;
typedef void (*WrenForeignMethodFn)(WrenVM* vm);
typedef void (*WrenFinalizerFn)(void* data);

namespace Engine
{
	struct ScriptClassInfo
	{
		const char* moduleName = nullptr;
		const char* className = nullptr;
		TypeId typeId = INVALID_TYPEID;
		WrenHandle* handle = nullptr;
	};

	struct ResourceClassWrapper
	{
		using CreateFn = void(*)(WrenVM*);
		using GetDataFn = void(*)(WrenVM*, Resource);

		CreateFn createFn = nullptr;
		GetDataFn getDataFn = nullptr;
	};

	struct ComponentClassWrapper
	{
		using HasComponentFn = void(*)(WrenVM*, Entity);
		using AddComponentFn = void(*)(WrenVM*, Entity);
		using GetComponentFn = void(*)(WrenVM*, Entity);
		using RemoveComponentFn = void(*)(WrenVM*, Entity);

		HasComponentFn hasComponentFn = nullptr;
		AddComponentFn addComponentFn = nullptr;
		GetComponentFn getComponentFn = nullptr;
		RemoveComponentFn removeComponentFn = nullptr;
	};

	class Script
	{
	public:
		static bool HasError();
		static void ClearError();

		static void BeginModule(const char* moduleName);
		static void EndModule();

		template<typename T, typename... Args>
		static void BeginClass(const char* className);
		static void BeginClass(const char* className);

		template<typename T, typename TBase>
		static void DeclareEnum(const char* className);

		template <typename TData>
		static void BeginResourceClass(const char* className);

		template <typename TCmp>
		static void BeginComponentClass(const char* className);

		static void EndClass();

		template<typename F, F f>
		static void BindFunction(bool isStatic, const char* signature);

		static void BindCFunction(bool isStatic, const char* signature, WrenForeignMethodFn fn);

		template<typename T, typename U, U T::* Field>
		static void BindGetter(const char* signature);

		template<typename T, typename U, U T::* Field>
		static void BindSetter(const char* signature);

	private:
		friend class Application;

		static void CreateVm();
		static void BindApi();
		static void Configure();
		static void DestroyVm();

		static void Initialize();
		static void Shutdown();

		static void Update();
		static void Render();

		static void CollectGarbage();

		template<typename T>
		friend struct ScriptArg;

		friend class ScriptInvokeImpl;

		static void RegisterClass(TypeId typeId);
		static void RegisterResourceClass(TypeId typeId, const ResourceClassWrapper& wrapper);
		static void RegisterComponentClass(TypeId typeId, const ComponentClassWrapper& wrapper);
		static const ScriptClassInfo& GetClassInfo(TypeId typeId);
		static void SetClass(WrenVM* vm, int slot, TypeId typeId);

		template<typename T>
		static void SetClass(WrenVM* vm, int slot)
		{
			SetClass(vm, slot, Type<T>::Id());
		}

		static void RegisterConstructor(std::size_t arity, const char* signature, WrenForeignMethodFn func);
		static void RegisterDestructor(WrenFinalizerFn func);
		static void RegisterFunction(bool isStatic, const char* signature, WrenForeignMethodFn func);

		template<typename T, typename... Args, std::size_t... index>
		static void Construct(WrenVM* vm, void* memory, meta::index_sequence<index...>);

		template<typename T, typename... Args>
		static void Allocate(WrenVM* vm);

		template<typename T>
		static void Finalize(void* data);

		static void EnsureSlots(WrenVM* vm, int numSlots);
	};

	// Script API inspired by: https://github.com/Nelarius/wrenpp

	template<typename T>
	struct ScriptArg;

	template<>
	struct ScriptArg<bool>
	{
		static bool Get(WrenVM* vm, int slot);
		static void Set(WrenVM* vm, int slot, bool val);
	};

	template<> struct ScriptArg<bool&> { static void Set(WrenVM* vm, int slot, bool val) { ScriptArg<bool>::Set(vm, slot, val); } };
	template<> struct ScriptArg<const bool&> { static void Set(WrenVM* vm, int slot, bool val) { ScriptArg<bool>::Set(vm, slot, val); } };

	template<>
	struct ScriptArg<int>
	{
		static int Get(WrenVM* vm, int slot);
		static void Set(WrenVM* vm, int slot, int val);
	};

	template<> struct ScriptArg<int&> { static void Set(WrenVM* vm, int slot, int val) { ScriptArg<int>::Set(vm, slot, val); } };
	template<> struct ScriptArg<const int&> { static void Set(WrenVM* vm, int slot, int val) { ScriptArg<int>::Set(vm, slot, val); } };

	template<>
	struct ScriptArg<unsigned>
	{
		static unsigned Get(WrenVM* vm, int slot);
		static void Set(WrenVM* vm, int slot, unsigned val);
	};

	template<> struct ScriptArg<unsigned&> { static void Set(WrenVM* vm, int slot, unsigned val) { ScriptArg<unsigned>::Set(vm, slot, val); } };
	template<> struct ScriptArg<const unsigned&> { static void Set(WrenVM* vm, int slot, unsigned val) { ScriptArg<unsigned>::Set(vm, slot, val); } };

	template<>
	struct ScriptArg<float>
	{
		static float Get(WrenVM* vm, int slot);
		static void Set(WrenVM* vm, int slot, float val);
	};

	template<> struct ScriptArg<float&> { static void Set(WrenVM* vm, int slot, float val) { ScriptArg<float>::Set(vm, slot, val); } };
	template<> struct ScriptArg<const float&> { static void Set(WrenVM* vm, int slot, float val) { ScriptArg<float>::Set(vm, slot, val); } };

	template<>
	struct ScriptArg<double>
	{
		static double Get(WrenVM* vm, int slot);
		static void Set(WrenVM* vm, int slot, double val);
	};

	template<> struct ScriptArg<double&> { static void Set(WrenVM* vm, int slot, double val) { ScriptArg<double>::Set(vm, slot, val); } };
	template<> struct ScriptArg<const double&> { static void Set(WrenVM* vm, int slot, double val) { ScriptArg<double>::Set(vm, slot, val); } };

	template<>
	struct ScriptArg<const char*>
	{
		static const char* Get(WrenVM* vm, int slot);
		static void Set(WrenVM* vm, int slot, const char* val);
	};

	template<>
	struct ScriptArg<std::string>
	{
		static std::string Get(WrenVM* vm, int slot);
		static void Set(WrenVM* vm, int slot, const std::string& val);
	};

	template<>
	struct ScriptArg<std::string&>
	{
		static std::string Get(WrenVM* vm, int slot);
		static void Set(WrenVM* vm, int slot, const std::string& val);
	};

	template<>
	struct ScriptArg<const std::string&>
	{
		static std::string Get(WrenVM* vm, int slot);
		static void Set(WrenVM* vm, int slot, const std::string& val);
	};

	template<>
	struct ScriptArg<void*>
	{
		static void* Get(WrenVM* vm, int slot);
		static void* Set(WrenVM* vm, int slot, int classSlot, std::size_t size);

		static int GetListCount(WrenVM* vm, int slot);
		static void GetListElement(WrenVM* vm, int listSlot, int index, int elementSlot);
		//static void* SetList(WrenVM* vm, int slot, int classSlot, std::size_t size);
	};

	struct ScriptObj
	{
		virtual ~ScriptObj() = default;
		virtual void* Ptr() = 0;
	};

	// Lives within wren VM
	template<typename T>
	struct ScriptObjVal : public ScriptObj
	{
		explicit ScriptObjVal() : obj() {}
		virtual ~ScriptObjVal() { static_cast<T*>(Ptr())->~T(); }
		void* Ptr() override { return &obj; }
		typename std::aligned_storage<sizeof(T), alignof(T)>::type obj;
	};

	// Lives within host
	template<typename T>
	struct ScriptObjPtr : public ScriptObj
	{
		explicit ScriptObjPtr(T* obj) : obj{ obj } {}
		virtual ~ScriptObjPtr() = default;
		void* Ptr() override { return obj; }
		T* obj;
	};

	template<typename T>
	struct ScriptArg
	{
		static T Get(WrenVM* vm, int slot)
		{
			ScriptObj* obj = static_cast<ScriptObj*>(ScriptArg<void*>::Get(vm, slot));
			return *static_cast<T*>(obj->Ptr());
		}

		static void Set(WrenVM* vm, int slot, T val)
		{
			Script::SetClass<T>(vm, slot);
			ScriptObj* obj = new (ScriptArg<void*>::Set(vm, slot, slot, sizeof(ScriptObjVal<T>))) ScriptObjVal<T>();
			new (obj->Ptr()) T(val);
		}
	};

	template<typename T>
	struct ScriptArg<T&>
	{
		static T& Get(WrenVM* vm, int slot)
		{
			ScriptObj* obj = static_cast<ScriptObj*>(ScriptArg<void*>::Get(vm, slot));
			return *static_cast<T*>(obj->Ptr());
		}

		static void Set(WrenVM* vm, int slot, T& val)
		{
			Script::SetClass<T>(vm, slot);
			new (ScriptArg<void*>::Set(vm, slot, slot, sizeof(ScriptObjPtr<T>))) ScriptObjPtr<T>(&val);
		}
	};

	template<typename T>
	struct ScriptArg<const T&>
	{
		static const T& Get(WrenVM* vm, int slot)
		{
			ScriptObj* obj = static_cast<ScriptObj*>(ScriptArg<void*>::Get(vm, slot));
			return *static_cast<T*>(obj->Ptr());
		}

		static void Set(WrenVM* vm, int slot, const T& val)
		{
			Script::SetClass<T>(vm, slot);
			new (ScriptArg<void*>::Set(vm, slot, slot, sizeof(ScriptObjPtr<T>))) ScriptObjPtr<T>(const_cast<T*>(&val));
		}
	};

	template<typename T>
	struct ScriptArg<T*>
	{
		static T* Get(WrenVM* vm, int slot)
		{
			ScriptObj* obj = static_cast<ScriptObj*>(ScriptArg<void*>::Get(vm, slot));
			return static_cast<T*>(obj->Ptr());
		}

		static void Set(WrenVM* vm, int slot, T* val)
		{
			Script::SetClass<T>(vm, slot);
			new (ScriptArg<void*>::Set(vm, slot, slot, sizeof(ScriptObjPtr<T>))) ScriptObjPtr<T>(val);
		}
	};

	template<typename T>
	struct ScriptArg<const T*>
	{
		static const T* Get(WrenVM* vm, int slot)
		{
			ScriptObj* obj = static_cast<ScriptObj*>(ScriptArg<void*>::Get(vm, slot));
			return static_cast<T*>(obj->Ptr());
		}

		static void Set(WrenVM* vm, int slot, const T* val)
		{
			Script::SetClass<T>(vm, slot);
			new (ScriptArg<void*>::Set(vm, slot, slot, sizeof(ScriptObjPtr<T>))) ScriptObjPtr<T>(const_cast<T*>(val));
		}
	};

	template<class T, std::size_t Size>
	struct ScriptArgArray
	{
		static std::array<T, Size> Get(WrenVM* vm, int slot)
		{
			std::array<T, Size> val;
			int count = ScriptArg<void*>::GetListCount(vm, slot);
			ASSERT(Size == count, "List does not match size of array!");
			for (int i = 0; i < count; i++)
			{
				ScriptArg<void*>::GetListElement(vm, slot, i, 0);
				val[i] = ScriptArg<T>::Get(vm, 0);
			}
			return val;
		}

		//static void Set(WrenVM* vm, int slot, const std::array<float, Size>& val)
		//{
		//	new (ScriptArg<void*>::Set(vm, slot, slot, sizeof(ScriptObjPtr<T>))) ScriptObjPtr<T>(val);
		//}
	};

	template<class T, std::size_t Size>
	struct ScriptArg<std::array<T, Size>>
	{
		static std::array<T, Size> Get(WrenVM* vm, int slot) { return ScriptArgArray<T, Size>::Get(vm, slot); }
	};

	template<class T, std::size_t Size>
	struct ScriptArg<std::array<T, Size>&>
	{
		static std::array<T, Size> Get(WrenVM* vm, int slot) { return ScriptArgArray<T, Size>::Get(vm, slot); }
	};

	template<class T, std::size_t Size>
	struct ScriptArg<const std::array<T, Size>&>
	{
		static std::array<T, Size> Get(WrenVM* vm, int slot) { return ScriptArgArray<T, Size>::Get(vm, slot); }
	};

	class ScriptInvokeImpl
	{
	private:
		template<bool RetVoid>
		friend class ScriptInvoke;

		// function pointer
		template<typename R, typename... Args>
		static R CallWithArguments(WrenVM* vm, R(*f)(Args...))
		{
			constexpr std::size_t arity = meta::function_traits<decltype(f)>::arity;
			Script::EnsureSlots(vm, arity);
			return CallImpl(vm, f, meta::make_index_sequence<arity>{});
		}

		// member function pointer
		template<typename R, typename C, typename... Args>
		static R CallWithArguments(WrenVM* vm, R(C::* f)(Args...))
		{
			constexpr std::size_t arity = meta::function_traits<decltype(f)>::arity;
			Script::EnsureSlots(vm, arity);
			return CallImpl(vm, f, meta::make_index_sequence<arity>{});
		}

		// const member function pointer
		template<typename R, typename C, typename... Args>
		static R CallWithArguments(WrenVM* vm, R(C::* f)(Args...) const)
		{
			constexpr std::size_t arity = meta::function_traits<decltype(f)>::arity;
			Script::EnsureSlots(vm, arity);
			return CallImpl(vm, f, meta::make_index_sequence<arity>{});
		}

		// function pointer
		template<typename R, typename... Args, std::size_t... index>
		static R CallImpl(WrenVM* vm, R(*f)(Args...), meta::index_sequence<index...>)
		{
			using Traits = meta::function_traits<meta::remove_reference_t<decltype(f)>>;
			return f(ScriptArg<typename Traits::template argument_t<index>>::Get(vm, index + 1)...);
		}

		// member function pointer
		template<typename R, typename C, typename... Args, std::size_t... index>
		static R CallImpl(WrenVM* vm, R(C::* f)(Args...), meta::index_sequence<index...>)
		{
			using Traits = meta::function_traits<decltype(f)>;
			ScriptObj* obj = static_cast<ScriptObj*>(ScriptArg<void*>::Get(vm, 0));
			C* ptr = static_cast<C*>(obj->Ptr());
			return (ptr->*f)(ScriptArg<typename Traits::template argument_t<index>>::Get(vm, index + 1)...);
		}

		// const member function pointer
		template<typename R, typename C, typename... Args, std::size_t... index>
		static R CallImpl(WrenVM* vm, R(C::* f)(Args...) const, meta::index_sequence<index...>)
		{
			using Traits = meta::function_traits<decltype(f)>;
			ScriptObj* obj = static_cast<ScriptObj*>(ScriptArg<void*>::Get(vm, 0));
			C* ptr = static_cast<C*>(obj->Ptr());
			return (ptr->*f)(ScriptArg<typename Traits::template argument_t<index>>::Get(vm, index + 1)...);
		}
	};

	template<bool RetVoid>
	class ScriptInvoke;

	template<>
	class ScriptInvoke<true>
	{
	private:
		template<typename Signature, Signature>
		friend class ScriptInvokeWrapper;

		// function pointer
		template<typename R, typename... Args>
		static void Call(WrenVM* vm, R(*f)(Args...))
		{
			ScriptInvokeImpl::CallWithArguments(vm, std::forward<R(*)(Args...)>(f));
		}

		// member function pointer
		template<typename R, typename C, typename... Args>
		static void Call(WrenVM* vm, R(C::* f)(Args...))
		{
			ScriptInvokeImpl::CallWithArguments(vm, std::forward<R(C::*)(Args...)>(f));
		}

		// const member function pointer
		template<typename R, typename C, typename... Args>
		static void Call(WrenVM* vm, R(C::* f)(Args...) const)
		{
			ScriptInvokeImpl::CallWithArguments(vm, std::forward<R(C::*)(Args...) const>(f));
		}
	};

	template<>
	class ScriptInvoke<false>
	{
	private:
		template<typename Signature, Signature>
		friend class ScriptInvokeWrapper;

		// function pointer
		template<typename R, typename... Args>
		static void Call(WrenVM* vm, R(*f)(Args...))
		{
			using ReturnType = typename meta::function_traits<meta::remove_reference_t<decltype(f)>>::return_type;
			ScriptArg<ReturnType>::Set(vm, 0, ScriptInvokeImpl::CallWithArguments(vm, std::forward<R(*)(Args...)>(f)));
		}

		// member function pointer
		template<typename R, typename C, typename... Args>
		static void Call(WrenVM* vm, R(C::* f)(Args...))
		{
			using ReturnType = typename meta::function_traits<meta::remove_reference_t<decltype(f)>>::return_type;
			ScriptArg<ReturnType>::Set(vm, 0, ScriptInvokeImpl::CallWithArguments(vm, std::forward<R(C::*)(Args...)>(f)));
		}

		// const member function pointer
		template<typename R, typename C, typename... Args>
		static void Call(WrenVM* vm, R(C::* f)(Args...) const)
		{
			using ReturnType = typename meta::function_traits<meta::remove_reference_t<decltype(f)>>::return_type;
			ScriptArg<ReturnType>::Set(vm, 0, ScriptInvokeImpl::CallWithArguments(vm, std::forward<R(C::*)(Args...) const>(f)));
		}
	};

	template<typename Signature, Signature>
	class ScriptInvokeWrapper;

	template<typename R, typename... Args, R(*f)(Args...)>
	class ScriptInvokeWrapper<R(*)(Args...), f>
	{
	private:
		friend class Script;

		static void Call(WrenVM* vm)
		{
			ScriptInvoke<std::is_void<R>::value>::Call(vm, f);
		}
	};

	template<typename R, typename C, typename... Args, R(C::* f)(Args...)>
	class ScriptInvokeWrapper<R(C::*)(Args...), f>
	{
	private:
		friend class Script;

		static void Call(WrenVM* vm)
		{
			ScriptInvoke<std::is_void<R>::value>::Call(vm, f);
		}
	};

	template<typename R, typename C, typename... Args, R(C::* f)(Args...) const>
	class ScriptInvokeWrapper<R(C::*)(Args...) const, f>
	{
	private:
		friend class Script;

		static void Call(WrenVM* vm)
		{
			ScriptInvoke<std::is_void<R>::value>::Call(vm, f);
		}
	};

	template<typename T, typename U, U T::* Field>
	class ScriptProperty
	{
	private:
		friend class Script;

		static void Get(WrenVM* vm)
		{
			T* obj = ScriptArg<T*>::Get(vm, 0);
			ScriptArg<U>::Set(vm, 0, obj->*Field);
		}

		static void Set(WrenVM* vm)
		{
			T* obj = ScriptArg<T*>::Get(vm, 0);
			obj->*Field = ScriptArg<U>::Get(vm, 1);
		}
	};

	template<typename T, typename... Args, std::size_t... index>
	void Script::Construct(WrenVM* vm, void* memory, meta::index_sequence<index...>)
	{
		using Traits = meta::parameter_pack_traits<Args...>;
		EnsureSlots(vm, Traits::count);
		ScriptObjVal<T>* obj = new (memory) ScriptObjVal<T>{};
		new (obj->Ptr()) T{ ScriptArg<typename Traits::template parameter_t<index>>::Get(vm, index + 1)... };
	}

	template<typename T, typename... Args>
	void Script::Allocate(WrenVM* vm)
	{
		void* memory = ScriptArg<void*>::Set(vm, 0, 0, sizeof(ScriptObjVal<T>));
		Construct<T, Args...>(vm, memory, meta::make_index_sequence<meta::parameter_pack_traits<Args...>::count>{});
	}

	template<typename T>
	void Script::Finalize(void* data)
	{
		ScriptObj* obj = static_cast<ScriptObj*>(data);
		obj->~ScriptObj();
	}

	template<typename T, typename... Args>
	void Script::BeginClass(const char* className)
	{
		BeginClass(className);
		RegisterClass(Type<T>::Id());

		WrenForeignMethodFn allocate = &Allocate<T, Args...>;
		RegisterConstructor(0, "", allocate);

		WrenFinalizerFn finalize = &Finalize<T>;
		RegisterDestructor(finalize);
	}

	template<typename T, typename TBase>
	void Script::DeclareEnum(const char* className)
	{
		Script::BeginClass<T, TBase>(className);
		Script::EndClass();
	}

	template <typename TData>
	void Script::BeginResourceClass(const char* className)
	{
		Script::BeginClass<TData>(className);

		ResourceClassWrapper wrapper;
		wrapper.createFn = [](WrenVM* vm)
		{
			const auto& filename = ScriptArg<const std::string&>::Get(vm, 2);
			auto res = Resource::Create<TData>(filename);
			ScriptArg<Resource>::Set(vm, 0, res);
		};

		wrapper.getDataFn = [](WrenVM* vm, Resource res)
		{
			const auto& data = res.GetData<TData>();
			ScriptArg<const TData&>::Set(vm, 0, data);
		};

		RegisterResourceClass(Type<TData>::Id(), wrapper);
	}

	template <typename TCmp>
	void Script::BeginComponentClass(const char* className)
	{
		Script::BeginClass<TCmp>(className);

		ComponentClassWrapper wrapper;
		wrapper.hasComponentFn = [](WrenVM* vm, Entity e)
		{
			ScriptArg<bool>::Set(vm, 0, e.HasComponent<TCmp>());
		};
		wrapper.addComponentFn = [](WrenVM* vm, Entity e)
		{
			// HIGH TODO: AddComponent returns as ComponentRef<T>.
			// For now we set the return to the pointer to T, however, this pointer can get invalidated!
			auto cmp = e.AddComponent<TCmp>();
			ScriptArg<TCmp*>::Set(vm, 0, cmp.Get());
		};
		wrapper.getComponentFn = [](WrenVM* vm, Entity e)
		{
			// HIGH TODO: AddComponent returns as ComponentRef<T>.
			// For now we set the return to the pointer to T, however, this pointer can get invalidated!
			auto cmp = e.GetComponent<TCmp>();
			ScriptArg<TCmp*>::Set(vm, 0, cmp.Get());
		};
		wrapper.removeComponentFn = [](WrenVM* vm, Entity e)
		{
			e.RemoveComponent<TCmp>();
		};

		RegisterComponentClass(Type<TCmp>::Id(), wrapper);
	}

	template<typename F, F f>
	void Script::BindFunction(bool isStatic, const char* signature)
	{
		RegisterFunction(isStatic, signature, ScriptInvokeWrapper<decltype(f), f>::Call);
	}

	inline void Script::BindCFunction(bool isStatic, const char* signature, WrenForeignMethodFn fn)
	{
		RegisterFunction(isStatic, signature, fn);
	}

	template<typename T, typename U, U T::* Field>
	void Script::BindGetter(const char* signature)
	{
		RegisterFunction(false, signature, ScriptProperty<T, U, Field>::Get);
	}

	template<typename T, typename U, U T::* Field>
	void Script::BindSetter(const char* signature)
	{
		RegisterFunction(false, signature, ScriptProperty<T, U, Field>::Set);
	}
}