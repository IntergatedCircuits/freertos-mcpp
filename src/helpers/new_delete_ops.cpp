/**
 * @file      new_delete_ops.cpp
 * @brief     Redirection of C++ default memory allocation to FreeRTOS heap management.
 * @author    Benedek Kupper
 */
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include "FreeRTOS.h"

#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)

namespace
{
/// @brief  Allocates memory, or returns nullptr.
void* try_allocate(std::size_t size) noexcept
{
    // a zero size request must still return a unique pointer
    return pvPortMalloc((size != 0) ? size : 1);
}

/// @brief  Allocates memory; there are no exceptions, so it doesn't return on failure.
void* allocate(std::size_t size)
{
    void* p = try_allocate(size);
    if (p == nullptr)
    {
        // vApplicationMallocFailedHook() has already been called, if it's enabled
        configASSERT(false);
        std::abort();
    }
    return p;
}

#if defined(__cpp_aligned_new)

/// @brief  Allocates memory with an alignment stricter than the heap's,
///         by over-allocating and storing the original pointer before the aligned block.
void* try_allocate_aligned(std::size_t size, std::size_t alignment) noexcept
{
    if (alignment <= portBYTE_ALIGNMENT)
    {
        return try_allocate(size);
    }
    const std::size_t extra = alignment - 1 + sizeof(void*);
    if (size > (SIZE_MAX - extra))
    {
        return nullptr;
    }
    void* raw = pvPortMalloc(size + extra);
    if (raw == nullptr)
    {
        return nullptr;
    }
    const auto start = reinterpret_cast<std::uintptr_t>(raw) + sizeof(void*);
    auto* aligned = reinterpret_cast<void**>((start + alignment - 1) & ~(alignment - 1));
    aligned[-1] = raw;
    return aligned;
}

void* allocate_aligned(std::size_t size, std::size_t alignment)
{
    void* p = try_allocate_aligned(size, alignment);
    if (p == nullptr)
    {
        configASSERT(false);
        std::abort();
    }
    return p;
}

void deallocate_aligned(void* p, std::size_t alignment) noexcept
{
    if ((p != nullptr) && (alignment > portBYTE_ALIGNMENT))
    {
        p = static_cast<void**>(p)[-1];
    }
    vPortFree(p);
}

#endif // defined(__cpp_aligned_new)
} // namespace

void* operator new(std::size_t size)
{
    return allocate(size);
}

void* operator new[](std::size_t size)
{
    return allocate(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    return try_allocate(size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept
{
    return try_allocate(size);
}

void operator delete(void* p) noexcept
{
    vPortFree(p);
}

void operator delete[](void* p) noexcept
{
    vPortFree(p);
}

void operator delete(void* p, const std::nothrow_t&) noexcept
{
    vPortFree(p);
}

void operator delete[](void* p, const std::nothrow_t&) noexcept
{
    vPortFree(p);
}

#if defined(__cpp_sized_deallocation)

void operator delete(void* p, std::size_t) noexcept
{
    vPortFree(p);
}

void operator delete[](void* p, std::size_t) noexcept
{
    vPortFree(p);
}

#endif // defined(__cpp_sized_deallocation)

#if defined(__cpp_aligned_new)

void* operator new(std::size_t size, std::align_val_t alignment)
{
    return allocate_aligned(size, static_cast<std::size_t>(alignment));
}

void* operator new[](std::size_t size, std::align_val_t alignment)
{
    return allocate_aligned(size, static_cast<std::size_t>(alignment));
}

void* operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    return try_allocate_aligned(size, static_cast<std::size_t>(alignment));
}

void* operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    return try_allocate_aligned(size, static_cast<std::size_t>(alignment));
}

void operator delete(void* p, std::align_val_t alignment) noexcept
{
    deallocate_aligned(p, static_cast<std::size_t>(alignment));
}

void operator delete[](void* p, std::align_val_t alignment) noexcept
{
    deallocate_aligned(p, static_cast<std::size_t>(alignment));
}

void operator delete(void* p, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    deallocate_aligned(p, static_cast<std::size_t>(alignment));
}

void operator delete[](void* p, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    deallocate_aligned(p, static_cast<std::size_t>(alignment));
}

void operator delete(void* p, std::size_t, std::align_val_t alignment) noexcept
{
    deallocate_aligned(p, static_cast<std::size_t>(alignment));
}

void operator delete[](void* p, std::size_t, std::align_val_t alignment) noexcept
{
    deallocate_aligned(p, static_cast<std::size_t>(alignment));
}

#endif // defined(__cpp_aligned_new)

#endif // (configSUPPORT_DYNAMIC_ALLOCATION == 1)
