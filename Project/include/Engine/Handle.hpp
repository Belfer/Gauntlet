#pragma once

#include "Engine/TypeId.hpp"
#include "Engine/Guard.hpp"

namespace Engine
{
	struct NullHandle {};

	class Handle
	{
	public:
		static Handle Null() { return Handle(Type<NullHandle>::Id(), true, 0); }

		template <typename T, typename TVal>
		static Handle CreateVal(TVal payload)
		{
			return Handle(Type<T>::Id(), true, static_cast<std::uint64_t>(payload));
		}

		template <typename T>
		static Handle CreateRef(const T& payload)
		{
			return Handle(Type<T>::Id(), false, static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&payload)));
		}

		template <typename T>
		inline bool Is() const
		{
			return m_type == Type<T>::Id();
		}

		template <typename T, typename TVal>
		inline T AsVal() const
		{
			ASSERT(!Is<NullHandle>(), "Cannot cast to null handle!");
			ASSERT(Is<T>(), "Casting to different type!");
			ASSERT(m_isVal, "Casting to value when payload is ref!");
			return T(static_cast<TVal>(m_payload));
		}

		template <typename T>
		inline const T& AsRef() const
		{
			ASSERT(!Is<NullHandle>(), "Cannot cast to null handle!");
			ASSERT(Is<T>(), "Casting to different type!");
			ASSERT(!m_isVal, "Casting to ref when payload is value!");
			return *reinterpret_cast<T*>(static_cast<std::uintptr_t>(m_payload));
		}

		template <typename T>
		inline T* AsPtr() const
		{
			ASSERT(!Is<NullHandle>(), "Cannot cast to null handle!");
			ASSERT(Is<T>(), "Casting to different type!");
			ASSERT(!m_isVal, "Casting to ptr when payload is value!");
			return reinterpret_cast<T*>(static_cast<std::uintptr_t>(m_payload));
		}

		inline TypeId GetType() const { return m_type; }
		inline std::uint64_t GetPayload() const { return m_type; }

	private:
		Handle(TypeId type, bool isVal, std::uint64_t payload)
			: m_type(type)
			, m_isVal(isVal)
			, m_payload(payload)
		{}

		TypeId m_type;
		bool m_isVal;
		std::uint64_t m_payload;
	};
}