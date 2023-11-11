#include "Engine/Memory.hpp"

#include "Engine/Log.hpp"

#include <iostream>

using namespace Engine;

void* operator new(std::size_t size)
{
	if (size == 0)
		return nullptr;

    return Memory::DefaultAllocator().Allocate(size, alignof(u8));
}

void operator delete(void* ptr)
{
	if (ptr == nullptr)
		return;

	Memory::DefaultAllocator().Deallocate(ptr);
}

void Memory::Initialize()
{
}

void Memory::Shutdown()
{
}

Allocator& Memory::DefaultAllocator()
{
	static HeapAllocator s_defaultAllocator;
	return s_defaultAllocator;
}

void Memory::Copy(void* pOld, void* pNew, std::size_t size)
{
	std::memcpy(pNew, pOld, size);
}

HeapAllocator::HeapAllocator()
{
}

HeapAllocator::~HeapAllocator()
{
	//ASSERT(m_allocated == 0);
}

void* HeapAllocator::Allocate(std::size_t size, std::size_t align)
{
	std::size_t allocSize = size + sizeof(std::size_t);
	void* ptr = malloc(allocSize);
	ASSERT(ptr != nullptr);
	
	m_allocated += allocSize;

	auto& header = *(reinterpret_cast<std::size_t*>(ptr));
	header = size;

	return PtrUtils::Add(ptr, sizeof(std::size_t));
}

void HeapAllocator::Deallocate(void* ptr)
{
	ASSERT(ptr != nullptr);

	m_allocated -= sizeof(std::size_t) + AllocatedSize(ptr);

	ptr = PtrUtils::Subtract(ptr, sizeof(std::size_t));
	free(ptr);
}

std::size_t HeapAllocator::AllocatedSize(void* ptr)
{
	ASSERT(ptr != nullptr);
	
	ptr = PtrUtils::Subtract(ptr, sizeof(std::size_t));
	const auto& header = *(reinterpret_cast<std::size_t*>(ptr));
	return header;
}