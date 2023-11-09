#pragma once

#include "Engine/Memory.hpp"

namespace Engine
{
	template <typename TVal>
	class List
	{
	public:
		using SizeType = std::size_t;

		explicit List(SizeType capacity = 100, Allocator& alloc = Memory::DefaultAllocator())
			: m_alloc(alloc)
			, m_pData(alloc.NewArray<TVal>(capacity))
			, m_capacity(capacity)
			, m_count(0)
		{}

		List& operator=(const List& other)
		{
			m_alloc.Deallocate(m_pData);

			m_alloc = other.m_alloc;
			m_capacity = other.m_capacity;
			m_count = other.m_count;

			m_alloc.NewArray<TVal>(m_capacity);
			Memory::Copy(other.m_pData, m_pData, other.Capacity());

			return *this;
		}

		~List()
		{
			m_alloc.DeleteArray(m_pData);
			m_capacity = 0;
			m_count = 0;
		}

		inline void Add(const TVal& obj)
		{
			if (m_count == m_capacity)
				Resize(m_capacity * 2);

			m_pData[m_count++] = obj;
		}

		inline SizeType Count() const
		{
			return m_count;
		}

		inline SizeType Capacity() const
		{
			return m_capacity;
		}

		inline TVal& operator[](SizeType index)
		{
			ASSERT(index < m_count);
			return *(m_pData + index);
		}

		inline const TVal& operator[](SizeType index) const
		{
			ASSERT(index < m_count);
			return *(m_pData + index);
		}

		inline TVal* Data()
		{
			return m_pData;
		}

		inline void Resize(SizeType size)
		{
			if (size == m_capacity)
				return;

			if (size < m_capacity && size >= m_count)
			{
				for (SizeType i = size; i < m_capacity; i++)
				{
					TVal* pObj = m_pData + i;
					pObj->~TVal();
				}

				m_count = size - 1;
				return;
			}

			TVal* pOld = m_pData;
			m_capacity = size;
			m_pData = m_alloc.NewArray<TVal>(m_capacity);
			Memory::Copy(pOld, m_pData, m_count);
			m_alloc.DeleteArray(pOld);
		}

	public:
		class Iterator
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
		Allocator& m_alloc;

		TVal* m_pData = nullptr;
		SizeType m_capacity = 0;
		SizeType m_count = 0;
	};
}