#ifndef CORTADO_DETAIL_PROMISE_TYPE_H
#define CORTADO_DETAIL_PROMISE_TYPE_H

// Cortado
//
#include <Cortado/Detail/CoroutineFrameAllocation.h>
#include <Cortado/Detail/CoroutinePromiseBase.h>

// STL
//
#include <concepts>
#include <cstddef>
#include <type_traits>

namespace Cortado
{
template <typename R, Concepts::TaskImpl T>
class Task;
} // namespace Cortado

namespace Cortado::Detail
{

/// @brief Coroutine argument that provides a stateful allocator instance
/// for frame allocation. Trivial allocators never need an instance.
/// @tparam T Coroutine argument type.
/// @tparam A Allocator type of @link Cortado::Concepts::TaskImpl
/// TaskImpl@endlink.
///
template <typename T, typename A>
concept FrameAllocatorArgument = !Concepts::TrivialCoroutineAllocator<A> &&
                                 std::same_as<std::remove_cvref_t<T>, A>;

/// @brief Final promise type.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink.
/// @tparam R Return type of coroutine.
///
template <Concepts::TaskImpl T, typename R>
struct PromiseType : Detail::CoroutinePromiseBaseWithValue<T, R>
{
    using Allocator = typename T::Allocator;

    /// @brief Default constructor.
    ///
    PromiseType() = default;

    /// @brief Compiler contract: Defining `new` that uses allocator passed
    /// as the first coroutine argument. The allocator is copied once, moved
    /// into the allocation and used during deallocation.
    /// Not available for trivial allocators - they never need an instance.
    ///
    /// @tparam Alloc This one has to be `Allocator`. A template is used here
    /// only to prevent implicit conversions.
    ///
    /// @tparam Args Other coroutine arguments - ignored.
    ///
    /// @param size `new` operator contract. Frame size calculated by compiler.
    /// @param a Allocator to use for frame allocation and deallocation.
    ///
    /// @returns Pointer to coroutine frame start.
    ///
    template <FrameAllocatorArgument<Allocator> Alloc, typename... Args>
    [[nodiscard]] static void *operator new(std::size_t size,
                                            Alloc &&a,
                                            [[maybe_unused]] Args &&...)
    {
        return FrameAllocation::Allocate(size, a);
    }

    /// @brief Compiler contract: Defining `new` that uses allocator passed
    /// as the first argument of a class method (or lambda) coroutine.
    ///
    /// @tparam Class A class for which consturcted coroutine is a method.
    /// Must not be an allocator itself, otherwise the overload above applies.
    ///
    /// @tparam Alloc This one has to be `Allocator`. A template is used here
    /// only to prevent implicit conversions.
    ///
    /// @tparam Args Other coroutine arguments - ignored.
    ///
    /// @param size `new` operator contract. Frame size calculated by compiler.
    /// @param a Allocator to use for frame allocation and deallocation.
    ///
    /// @returns Pointer to coroutine frame start.
    ///
    template <typename Class,
              FrameAllocatorArgument<Allocator> Alloc,
              typename... Args>
    [[nodiscard]] static void *operator new(std::size_t size,
                                            [[maybe_unused]] Class &,
                                            Alloc &&a,
                                            [[maybe_unused]] Args &&...)
        requires(
            !std::convertible_to<std::remove_cvref_t<Class> &, Allocator &>)
    {
        return FrameAllocation::Allocate(size, a);
    }

    /// @brief Compiler contract: Defining `new` that uses a
    /// default-constructed allocator. This is the only overload for trivial
    /// allocators and a fallback for default-constructible stateful ones
    /// when allocator is not provided within coroutine arguments.
    ///
    /// @param size `new` operator contract. Frame size calculated by compiler.
    ///
    /// @returns Pointer to coroutine frame start.
    ///
    [[nodiscard]] static void *operator new(std::size_t size)
        requires std::default_initializable<Allocator>
    {
        return FrameAllocation::Allocate(size);
    }

#if CORTADO_SIZED_FRAME_DEALLOCATION
    /// @brief Compiler contract: Sized `delete` that uses custom allocator.
    ///
    /// @param ptr Pointer to coroutine frame start.
    /// @param size Frame size calculated by compiler.
    ///
    static void operator delete(void *ptr, std::size_t size) noexcept
    {
        FrameAllocation::Deallocate(ptr, size);
    }
#else
    /// @brief Compiler contract: Unsized `delete` that uses custom allocator.
    ///
    /// @param ptr Pointer to coroutine frame start.
    ///
    static void operator delete(void *ptr) noexcept
    {
        FrameAllocation::Deallocate(ptr);
    }
#endif

    /// @brief Compiler contract: First suspension point return value.
    /// @returns Task object.
    ///
    Task<R, T> get_return_object();

    /// @brief Compiler contract: Core checkpoint for all awaiters
    /// @returns Awaitable that is returned by respective `co_await` operator.
    ///
    template <typename U>
    U &&await_transform(U &&awaitable) noexcept
    {
        return static_cast<U &&>(awaitable);
    }

private:
    using FrameAllocation = Detail::CoroutineFrameAllocation<Allocator>;
};

} // namespace Cortado::Detail

#endif // CORTADO_DETAIL_PROMISE_TYPE_H
