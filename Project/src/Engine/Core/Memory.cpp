#include "Engine/Core/Memory.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Core/Macros.hpp"

#include <iostream>

void* operator new(SizeType size)//, SizeType align)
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

void Memory::Copy(void* pOld, void* pNew, SizeType size)
{
	std::memcpy(pNew, pOld, size);
}

HeapAllocator::HeapAllocator()
{
}

HeapAllocator::~HeapAllocator()
{
	//ENGINE_ASSERT(m_allocated == 0);
}

struct HeapHeader
{
	u32 magic = 0xFFFFFFFF;
	SizeType allocSize = 0;
	SizeType count = 0;
};

void* HeapAllocator::Allocate(SizeType size, SizeType align)
{
	ENGINE_ASSERT(size != 0, "Allocating zero bytes!");

	const SizeType allocSize = sizeof(HeapHeader) + size;
	m_allocated += allocSize;
	
	void* ptr = malloc(allocSize);
	ENGINE_ASSERT(ptr != nullptr, "Failed to allocate memory!");
	
	auto& header = *(reinterpret_cast<HeapHeader*>(ptr));
	header.allocSize = size;

	return PtrUtils::Add(ptr, sizeof(HeapHeader));
}

void HeapAllocator::Deallocate(void* ptr)
{
	ENGINE_ASSERT(ptr != nullptr, "Deleting a nullptr!");

	const SizeType allocSize = sizeof(HeapHeader) + AllocatedSize(ptr);
	ENGINE_ASSERT(m_allocated >= allocSize, "Deallocating more memory than allocated!");
	m_allocated -= allocSize;

	ptr = PtrUtils::Subtract(ptr, sizeof(HeapHeader));
	free(ptr);
}

SizeType HeapAllocator::AllocatedSize(void* ptr)
{
	ENGINE_ASSERT(ptr != nullptr, "Pointer is null!");
	
	ptr = PtrUtils::Subtract(ptr, sizeof(HeapHeader));
	const auto& header = *(reinterpret_cast<HeapHeader*>(ptr));
	return header.allocSize;
}