#include "Engine/Memory.hpp"

#include "Engine/Log.hpp"

#include <iostream>

void* operator new(SizeType size)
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

void* HeapAllocator::Allocate(SizeType size, SizeType align)
{
	SizeType allocSize = size + sizeof(SizeType);
	void* ptr = malloc(allocSize);
	ENGINE_ASSERT(ptr != nullptr);
	
	m_allocated += allocSize;

	auto& header = *(reinterpret_cast<SizeType*>(ptr));
	header = size;

	return PtrUtils::Add(ptr, sizeof(SizeType));
}

void HeapAllocator::Deallocate(void* ptr)
{
	ENGINE_ASSERT(ptr != nullptr);

	m_allocated -= sizeof(SizeType) + AllocatedSize(ptr);

	ptr = PtrUtils::Subtract(ptr, sizeof(SizeType));
	free(ptr);
}

SizeType HeapAllocator::AllocatedSize(void* ptr)
{
	ENGINE_ASSERT(ptr != nullptr);
	
	ptr = PtrUtils::Subtract(ptr, sizeof(SizeType));
	const auto& header = *(reinterpret_cast<SizeType*>(ptr));
	return header;
}