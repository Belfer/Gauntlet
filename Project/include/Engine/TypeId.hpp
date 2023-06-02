#pragma once

#include "Engine/Meta.hpp"
#include <typeindex>

namespace Engine
{
	// TODO: Replace for std::type_index(typeid(T))

	using TypeId = std::size_t;
	TypeId constexpr INVALID_TYPEID = -1;

	class IType
	{
	private:
		template <typename T>
		friend class TypeImpl;

		static TypeId RegisterId()
		{
			static TypeId id = 0u;
			return id++;
		}
	};

	template <typename TType>
	class TypeImpl
	{
	private:
		template <typename T>
		friend class Type;

		static TypeId Id()
		{
			static const TypeId id = IType::RegisterId();
			return id;
		}
	};

	template <typename TType>
	class Type
	{
	public:
		static TypeId Id()
		{
			return TypeImpl<meta::decay_t<TType>>::Id();
		}
	};

	template <typename TBase>
	class TypePtr
	{
	public:
		TypePtr(TypeId id, TBase* ptr)
			: id(id)
			, ptr(ptr)
		{}

		const TypeId id;
		const TBase* ptr;
	};
}
