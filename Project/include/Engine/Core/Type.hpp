#pragma once

#include "Engine/Core/Meta.hpp"
#include "Engine/Core/Hash.hpp"
#include "Engine/Containers/String.hpp"

#include <wnaabi/type_info.hpp>

using TypeId = SizeType;
constexpr TypeId INVALID_TYPEID = -1;

template <typename TType>
class TypeImpl
{
private:
	template <typename T>
	friend class Type;

	static TypeId Id()
	{
		static Hash<String> hashFn;
		static const TypeId id = hashFn(ClassName());
		return id;
	}

	static String ClassName()
	{
		return wnaabi::type_info<TType>::name_tokens(wnaabi::runtime_visitors::stringify_t{}).str;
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

	static String ClassName()
	{
		return TypeImpl<meta::decay_t<TType>>::ClassName();
	}
};

// Enum -----------------------------------------------

#include "Engine/Containers/Array.hpp"

//#include <cereal/cereal.hpp>
namespace cereal { class access; }

// TODO: Make this solution constexpr and template only.
	// See: https://stackoverflow.com/questions/7124969/recursive-variadic-template-to-print-out-the-contents-of-a-parameter-pack
	//template <std::size_t Count>
	//static std::array<std::string, Count> get_names(const char* args)
	//{
	//    std::array<std::string, Count> names;
	//
	//    std::string nameArgs = args;
	//    std::string temp;
	//    std::istringstream ss(nameArgs);
	//    for (std::size_t i = 0; i < Count; ++i)
	//    {
	//        std::getline(ss, temp, ',');
	//        while (temp.front() == ' ')
	//            temp.erase(0, 1);
	//        names[i] = temp;
	//    }
	//
	//    return names;
	//}
	//
	///// See: https://stackoverflow.com/questions/2124339/c-preprocessor-va-args-number-of-arguments
	//template<typename ...Args>
	//static constexpr std::size_t va_count(Args&&...) { return sizeof...(Args); }

	/// See: https://stackoverflow.com/questions/21295935/can-a-c-enum-class-have-methods
	//#define ENUM(Enum, ...) \
	//struct Enum \
	//{ \
	//    enum Value { __VA_ARGS__ }; \
	//    Enum() = default; \
	//    constexpr Enum(Value v) : value(v) { } \
	//    constexpr Enum(int v) : value((Value)v) { } \
	//    operator Value() const { return value; } \
	//    explicit operator bool() = delete; \
	//    constexpr bool operator ==(Enum rhs) const { return value == rhs.value; } \
	//    constexpr bool operator !=(Enum rhs) const { return value != rhs.value; } \
	//    constexpr bool operator ==(Value rhs) const { return value == rhs; } \
	//    constexpr bool operator !=(Value rhs) const { return value != rhs; } \
	//    static constexpr std::size_t size() { return va_count(__VA_ARGS__); } \
	//    static std::array<std::string, va_count(__VA_ARGS__)> names() { return get_names<size()>(#__VA_ARGS__); } \
	//    private: Value value; \
	//    friend class cereal::access; template<class Archive> void serialize(Archive& archive) { archive(value); } \
	//}


// TODO: ENUM should take the name and then the enum args as parameters, e.g.
// ENUM(MyEnum, { A = 0, B = 1, C = 2 });
#define ENUM(Enum, Type, ...) \
    struct Enum \
    { \
        enum Value { __VA_ARGS__, COUNT }; \
        Enum() = default; \
        constexpr Enum(Value v) : value(v) { } \
        constexpr Enum(Type v) : value(static_cast<Value>(v)) { } \
        operator Value() const { return value; } \
        explicit operator bool() = delete; \
        constexpr bool operator ==(Enum rhs) const { return value == rhs.value; } \
        constexpr bool operator !=(Enum rhs) const { return value != rhs.value; } \
        constexpr bool operator ==(Value rhs) const { return value == rhs; } \
        constexpr bool operator !=(Value rhs) const { return value != rhs; } \
        private: Value value; \
        friend struct Hash<Enum>; \
        friend class cereal::access; template<class Archive> void serialize(Archive& archive) { archive(value); } \
    }

#define ENUM_HASH(Enum) \
template <> struct Hash<Enum> { inline SizeType operator()(const Enum& e) const { return e.value; } };


// TODO: WIP, DON'T USE!
template <typename TType>
class TypeInfo
{
public:
	static TypeId Id()
	{
		return TypeImpl<meta::decay_t<TType>>::Id();
	}

	static const char* Info()
	{
		return TType::Info();
	}
};

#define TYPE(Type) \
	const char TypeName_##Type[] { #Type };

#define CLASS(Class) \
    TYPE(Class) class Class \

#define DEFINE(Type) \
	private: template <typename T> friend class TypeInfo; \
	static const char* Info() { return TypeName_##Type; }

#define STRUCT(Struct) \
	struct Struct

//////////////////////////