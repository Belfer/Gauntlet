#pragma once

#include "Engine/Containers/String.hpp"

template <typename T>
struct Hash;

namespace HashFunctions
{
	static SizeType FNV1a(const uint8_t* data, SizeType size)
	{
		// 32 bit params
		// uint32_t constexpr fnv_prime = 16777619U;
		// uint32_t constexpr fnv_offset_basis = 2166136261U;

		// 64 bit params
		uint64_t constexpr fnv_prime = 1099511628211ULL;
		uint64_t constexpr fnv_offset_basis = 14695981039346656037ULL;

		uint64_t hash = fnv_offset_basis;

		for (SizeType i = 0; i < size; ++i)
		{
			hash ^= data[i];
			hash *= fnv_prime;
		}

		return hash;
	}
}

template <>
struct Hash<int>
{
	inline SizeType operator()(const int& v) const
	{
		return HashFunctions::FNV1a(reinterpret_cast<const uint8_t*>(&v), sizeof(int));
	}
};

template <>
struct Hash<unsigned int>
{
	inline SizeType operator()(const unsigned int& v) const
	{
		return HashFunctions::FNV1a(reinterpret_cast<const uint8_t*>(&v), sizeof(unsigned int));
	}
};

template <>
struct Hash<float>
{
	inline SizeType operator()(const float& v) const
	{
		return HashFunctions::FNV1a(reinterpret_cast<const uint8_t*>(&v), sizeof(float));
	}
};

template <>
struct Hash<double>
{
	inline SizeType operator()(const double& v) const
	{
		return HashFunctions::FNV1a(reinterpret_cast<const uint8_t*>(&v), sizeof(double));
	}
};

template <>
struct Hash<SizeType>
{
	inline SizeType operator()(const SizeType& v) const
	{
		return HashFunctions::FNV1a(reinterpret_cast<const uint8_t*>(&v), sizeof(SizeType));
	}
};

template <>
struct Hash<String>
{
	inline SizeType operator()(const String& v) const
	{
		return HashFunctions::FNV1a(reinterpret_cast<const uint8_t*>(v.data()), v.size());
	}
};