/// @file CoroutineAllocator.h
/// Definition of the CoroutineAllocator concept.
///

#ifndef CORTADO_CONCEPTS_ALLOCATOR_H
#define CORTADO_CONCEPTS_ALLOCATOR_H

// STL
//
#include <concepts>
#include <cstddef>
#include <type_traits>

namespace Cortado::Concepts
{

/// @brief Coroutine allocator concept serves only allocation.
/// A general recommendation to custom allocator implementation is
/// to be ref-counting proxy. This allows for quick copy operations
/// which are required when the allocator instance is stored in the frame.
///
/// `allocate` must return memory aligned at least to
/// `__STDCPP_DEFAULT_NEW_ALIGNMENT__`, as compilers assume this alignment for
/// coroutine frames.
///
/// `deallocate` must be `noexcept`: it is called from coroutine frame
/// `operator delete`.
///
/// Move construction must be `noexcept`: the allocator instance is moved
/// into the frame after memory is allocated and out of it in
/// `operator delete`.
///
template <typename T>
concept CoroutineAllocator =
    std::is_copy_constructible_v<T> &&
    std::is_nothrow_move_constructible_v<T> && std::destructible<T> &&
    requires(T &t, void *p, std::size_t s) {
        { t.allocate(s) } -> std::same_as<void *>;
        { t.deallocate(p, s) } noexcept -> std::same_as<void>;
    };

/// @brief Trivial (stateless) coroutine allocator: all instances are
/// interchangeable, the same way `std::allocator_traits::is_always_equal`
/// defaults to `std::is_empty`. Such allocator is never stored in a coroutine
/// frame, copied or moved - a fresh instance is default-constructed on both
/// allocation and deallocation.
///
template <typename T>
concept TrivialCoroutineAllocator = CoroutineAllocator<T> &&
                                    std::is_empty_v<T> &&
                                    std::default_initializable<T>;

/// @brief Helper concept to define if T defines
/// @link Cortado::Concepts::CoroutineAllocator CoroutineAllocator@endlink type.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink type.
///
template <typename T>
concept HasCoroutineAllocator = requires {
    // Allocator type is defined
    //
    typename T::Allocator;
} && CoroutineAllocator<typename T::Allocator>;

} // namespace Cortado::Concepts

#endif
