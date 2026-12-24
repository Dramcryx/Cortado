/// @file STLCoroutineAllocator.h
/// Allocator from STL.
///

#ifndef CORTADO_COMMON_STL_COROUTINE_ALLOCATOR_H
#define CORTADO_COMMON_STL_COROUTINE_ALLOCATOR_H

// Cortado
//
#include <Cortado/Detail/CoroutineFrameAllocation.h>

// STL
//
#include <cstddef>
#include <new>

namespace Cortado::Common
{

/// @brief Allocator implementation on top of global `::operator new` and
/// `::operator delete`. It is stateless, so it satisfies
/// @link Cortado::Concepts::TrivialCoroutineAllocator
/// TrivialCoroutineAllocator@endlink and adds no per-frame overhead.
///
struct STLAllocator
{
    /// @brief Concept contract: Allocates requested amount of bytes.
    ///
    void *allocate(std::size_t size)
    {
        return ::operator new(size);
    }

    /// @brief Concept contract: Deallocates requested pointer.
    ///
    void deallocate(void *ptr, std::size_t size) noexcept
    {
#if CORTADO_SIZED_FRAME_DEALLOCATION
        ::operator delete(ptr, size);
#else
        static_cast<void>(size);
        ::operator delete(ptr);
#endif
    }
};

/// @brief Struct that defines allocator type used for task implementation.
///
struct STLCoroutineAllocator
{
    using Allocator = STLAllocator;
};

} // namespace Cortado::Common

#endif
