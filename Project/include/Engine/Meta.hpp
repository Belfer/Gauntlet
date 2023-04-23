#pragma once

#include <cstddef>

// For non-windows platforms with c++11
#if !(defined(WIN32) || defined(_WIN32) || defined(__WIN32__) || defined(__NT__)) && (__cplusplus == 201103L)

namespace std
{
	template<typename T, T... Ints>
	struct integer_sequence
	{
		typedef T value_type;
		static constexpr std::size_t size() { return sizeof...(Ints); }
	};

	template<std::size_t... Ints>
	using index_sequence = integer_sequence<std::size_t, Ints...>;

	template<typename T, std::size_t N, T... Is>
	struct make_integer_sequence : make_integer_sequence<T, N - 1, N - 1, Is...> {};

	template<typename T, T... Is>
	struct make_integer_sequence<T, 0, Is...> : integer_sequence<T, Is...> {};

	template<std::size_t N>
	using make_index_sequence = make_integer_sequence<std::size_t, N>;

	template<typename... T>
	using index_sequence_for = make_index_sequence<sizeof...(T)>;
}

//namespace std
//{
//	template< class T >
//	using remove_reference_t = typename remove_reference<T>::type;
//}
//
//namespace std
//{
//	template <std::size_t I, class T>
//	using tuple_element_t = typename tuple_element<I, T>::type;
//}

#endif

#include <type_traits>
#include <tuple>

namespace meta
{
	template<class F>
	struct function_traits;

	// function pointer
	template<class R, class... Args>
	struct function_traits<R(*)(Args...)> : public function_traits<R(Args...)> {};

	template<class R, class... Args>
	struct function_traits<R(Args...)>
	{
		using return_type = R;

		static constexpr std::size_t arity = sizeof...(Args);

		template <std::size_t N>
		struct argument
		{
			static_assert(N < arity, "Invalid parameter index.");
			using type = typename std::tuple_element<N, std::tuple<Args...>>::type;
		};
	};
}