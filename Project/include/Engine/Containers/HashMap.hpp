#pragma once

#include "Engine/Memory.hpp"
#include "Engine/Containers/List.hpp"

namespace Engine
{
	template <typename TKey, typename TVal>
	class HashMap
	{
	public:
		explicit HashMap(std::size_t capacity = 100, Allocator& alloc = Memory::DefaultAllocator())
			: m_alloc(alloc)
			, m_pData(alloc.NewArray<Pair>(capacity))
			, m_capacity(capacity)
			, m_count(0)
		{}

		~HashMap()
		{
			m_alloc.DeleteArray(m_pData);
			m_capacity = 0;
			m_count = 0;
		}

		void Insert(const TKey& key, const TVal& val)
		{
			ASSERT(m_count < m_capacity);

			std::hash<TKey> hashFn;
			std::size_t hash = hashFn(key);

			std::size_t index = hash % m_capacity;
			while (true)
			{
				Pair& pair = *(m_pData + index);
				if (pair.hash == 0)
				{
					pair.hash = hash;
					pair.value = val;

					m_count++;
					return;
				}

				index = (index + 1) % m_capacity;
			}
		}

		bool Contains(const TKey& key)
		{
			std::hash<TKey> hashFn;
			std::size_t hash = hashFn(key);

			std::size_t index = hash % m_capacity;
			std::size_t start = index;
			while (true)
			{
				Pair& pair = *(m_pData + index);
				if (pair.hash == 0)
					return false;
				
				if (pair.hash == hash)
					return true;

				index = (index + 1) % m_capacity;
				if (index == start)
					return false;
			}
		}

		TVal& Get(const TKey& key)
		{
			std::hash<TKey> hashFn;
			std::size_t hash = hashFn(key);

			std::size_t index = hash % m_capacity;
			std::size_t start = index;
			while (true)
			{
				Pair& pair = *(m_pData + index);
				ASSERT(pair.hash != 0);

				if (pair.hash == hash)
					return pair.value;

				index = (index + 1) % m_capacity;
				ASSERT(index != start);
			}
		}

	private:
		struct Pair
		{
			std::size_t hash = 0;
			TVal value{};
		};

		Allocator& m_alloc;

		Pair* m_pData = nullptr;
		std::size_t m_capacity = 0;
		std::size_t m_count = 0;
	};
}