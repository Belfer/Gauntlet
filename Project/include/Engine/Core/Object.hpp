#pragma once

#include "Engine/Core/Type.hpp"
#include "Engine/Core/Guard.hpp"

using Handle = u64;
constexpr Handle INVALID_HANDLE = -1;

struct NullHandle {};

class Object
{
public:
	static Object Null() { return Object(Type<NullHandle>::Id(), true, 0); }

	template <typename T, typename TVal>
	static Object CreateVal(TVal payload)
	{
		return Object(Type<T>::Id(), true, static_cast<std::uint64_t>(payload));
	}

	template <typename T>
	static Object CreateRef(const T& payload)
	{
		return Object(Type<T>::Id(), false, static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&payload)));
	}

	template <typename T>
	inline bool Is() const
	{
		return m_type == Type<T>::Id();
	}

	template <typename T, typename TVal>
	inline T AsVal() const
	{
		ENGINE_ASSERT(!Is<NullHandle>(), "Cannot cast to null handle!");
		ENGINE_ASSERT(Is<T>(), "Casting to different type!");
		ENGINE_ASSERT(m_isVal, "Casting to value when payload is ref!");
		return T(static_cast<TVal>(m_payload));
	}

	template <typename T>
	inline const T& AsRef() const
	{
		ENGINE_ASSERT(!Is<NullHandle>(), "Cannot cast to null handle!");
		ENGINE_ASSERT(Is<T>(), "Casting to different type!");
		ENGINE_ASSERT(!m_isVal, "Casting to ref when payload is value!");
		return *reinterpret_cast<T*>(static_cast<std::uintptr_t>(m_payload));
	}

	template <typename T>
	inline T* AsPtr() const
	{
		ENGINE_ASSERT(!Is<NullHandle>(), "Cannot cast to null handle!");
		ENGINE_ASSERT(Is<T>(), "Casting to different type!");
		ENGINE_ASSERT(!m_isVal, "Casting to ptr when payload is value!");
		return reinterpret_cast<T*>(static_cast<std::uintptr_t>(m_payload));
	}

	inline TypeId GetType() const { return m_type; }
	inline std::uint64_t GetPayload() const { return m_type; }

private:
	Object(TypeId type, bool isVal, std::uint64_t payload)
		: m_type(type)
		, m_isVal(isVal)
		, m_payload(payload)
	{}

	TypeId m_type;
	bool m_isVal;
	std::uint64_t m_payload;
};