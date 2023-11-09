#include "Engine/Memory.hpp"

#include "Engine/Log.hpp"

#include <iostream>

using namespace Engine;

void* operator new(std::size_t size)
{
    return Memory::DefaultAllocator().Allocate(size, alignof(u8));
}

void operator delete(void* ptr)
{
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

void* HeapAllocator::Allocate(std::size_t size, std::size_t align)
{
	void* ptr = malloc(size + sizeof(std::size_t));
	ASSERT(ptr != nullptr);

	*(reinterpret_cast<std::size_t*>(ptr)) = size;
	return PtrUtils::Add(ptr, sizeof(std::size_t));
}

void HeapAllocator::Deallocate(void* ptr)
{
	ASSERT(ptr != nullptr);

	ptr = PtrUtils::Subtract(ptr, sizeof(std::size_t));
	free(ptr);
}

std::size_t HeapAllocator::AllocatedSize(void* ptr)
{
	ASSERT(ptr != nullptr);

	ptr = PtrUtils::Subtract(ptr, sizeof(std::size_t));
	return *(reinterpret_cast<std::size_t*>(ptr));
}