#pragma once

#include "Engine/Memory.hpp"

#include <unordered_map>

namespace Engine
{
	template <typename TKey, typename TVal>
	using HashMap = std::unordered_map<TKey, TVal>;

	/*template <typename TKey, typename TVal>
	class HashMap
	{
	public:
		using SizeType = std::size_t;

		explicit HashMap(SizeType capacity = 100, Allocator& alloc = Memory::DefaultAllocator())
			: m_alloc(alloc)
			, m_count(0)
			, m_capacity(capacity)
			, m_pData(alloc.NewArray<Pair>(capacity))
		{}

		HashMap(const HashMap& other)
			: m_alloc(other.m_alloc)
			, m_count(other.m_count)
			, m_capacity(other.m_capacity)
			, m_pData(other.m_alloc.NewArray<TVal>(other.m_capacity))
		{
			Memory::Copy(other.m_pData, m_pData, m_capacity);
		}

		HashMap& operator=(const HashMap& other)
		{
			m_alloc.Deallocate(m_pData);
			m_alloc = other.m_alloc;

			m_count = other.m_count;
			m_capacity = other.m_capacity;
			
			m_pData = m_alloc.NewArray<TVal>(m_capacity);
			Memory::Copy(other.m_pData, m_pData, m_capacity);

			return *this;
		}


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
			SizeType hash = hashFn(key);

			SizeType index = hash % m_capacity;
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
			SizeType hash = hashFn(key);

			SizeType index = hash % m_capacity;
			SizeType start = index;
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
			SizeType hash = hashFn(key);

			SizeType index = hash % m_capacity;
			SizeType start = index;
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

	public:
		/*class Iterator
		{
		private:
			TVal* m_ptr;

		public:
			explicit Iterator()
				: m_ptr(nullptr)
			{
			}
			explicit Iterator(TVal* ptr)
				: m_ptr(ptr)
			{
			}
			bool operator==(const Iterator& rhs) const
			{
				return m_ptr == rhs.m_ptr;
			}
			bool operator!=(const Iterator& rhs) const
			{
				return !(*this == rhs);
			}
			TVal& operator*() const
			{
				return *m_ptr;
			}
			Iterator& operator++()
			{
				++m_ptr;
				return *this;
			}
			Iterator operator++(int)
			{
				Iterator temp(*this);
				++*this;
				return temp;
			}
		};

		Iterator begin() const
		{
			return Iterator(m_pData);
		}

		Iterator end() const
		{
			return Iterator(m_pData + m_count);
		}

	private:
		struct Pair
		{
			SizeType hash = 0;
			TVal value{};
		};

		Allocator& m_alloc;
		
		SizeType m_count = 0;
		SizeType m_capacity = 0;

		Pair* m_pData = nullptr;
	};
	*/
}