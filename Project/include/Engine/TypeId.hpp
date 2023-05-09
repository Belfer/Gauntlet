#pragma once

#include <typeindex>

namespace Engine
{
	using TypeId = std::size_t;
	TypeId constexpr INVALID_TYPEID = -1;

	struct IType
	{
	protected:
		static TypeId RegisterId()
		{
			static TypeId s_counter = 0;
			return ++s_counter;
		}
	};

	// TODO: Replace for std::type_index(typeid(T))
	template <typename TType>
	struct Type : public IType
	{
	public:
		static TypeId Id()
		{
			static const TypeId s_id = RegisterId();
			return s_id;
		}
	};

	template <typename TBase>
	struct TypePtr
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
