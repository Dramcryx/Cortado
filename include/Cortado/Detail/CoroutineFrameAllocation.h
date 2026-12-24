/// @file CoroutineFrameAllocation.h
/// Coroutine frame memory layout on top of a user allocator.
///

#ifndef CORTADO_DETAIL_COROUTINE_FRAME_ALLOCATION_H
#define CORTADO_DETAIL_COROUTINE_FRAME_ALLOCATION_H

// Cortado
//
#include <Cortado/Concepts/CoroutineAllocator.h>

// STL
//
#include <concepts>
#include <cstddef>
#include <new>
#include <utility>

/// @brief Selects whether promise `operator delete` is the sized one.
/// With sized deallocation the compiler passes frame size into `delete`, so
/// no frame size has to be stored and stateful allocators are placed after
/// the frame. Without it a small header precedes the frame.
/// Defaults to `__cpp_sized_deallocation`. Must be consistent across all
/// translation units.
///
#ifndef CORTADO_SIZED_FRAME_DEALLOCATION
#if defined(__cpp_sized_deallocation)
#define CORTADO_SIZED_FRAME_DEALLOCATION 1
#else
#define CORTADO_SIZED_FRAME_DEALLOCATION 0
#endif
#endif

namespace Cortado::Detail
{

/// @brief Alignment compilers assume for memory returned by promise
/// `operator new`.
///
inline constexpr std::size_t CoroutineFrameAlignment =
    __STDCPP_DEFAULT_NEW_ALIGNMENT__;

/// @brief Rounds value up to a power-of-two alignment.
///
inline constexpr std::size_t AlignUp(std::size_t value,
                                     std::size_t alignment) noexcept
{
    return (value + (alignment - 1)) & ~(alignment - 1);
}

/// @brief Frame allocation for stateful
/// @link Cortado::Concepts::CoroutineAllocator CoroutineAllocator@endlink.
/// The allocator instance is moved into the allocation and used to
/// deallocate it.
///
/// Memory layout:
/// - sized delete:   | frame | pad | A |
/// - unsized delete: | size, A | pad | frame |
///
/// The frame keeps the alignment of the memory returned by allocator
/// (at least @ref CoroutineFrameAlignment).
///
/// @tparam A Allocator type.
///
template <Concepts::CoroutineAllocator A>
class CoroutineFrameAllocation
{
    static_assert(alignof(A) <= CoroutineFrameAlignment,
                  "Over-aligned coroutine allocators are not supported");

public:
    /// @brief Allocates frame and moves allocator into it.
    /// @param frameSize Frame size requested by compiler.
    /// @param a Allocator instance. Taken by value: an allocator passed as a
    /// coroutine argument is copied, a default-constructed one is not.
    /// @returns Pointer to frame start or nullptr if allocator returned
    /// nullptr.
    ///
    static void *Allocate(std::size_t frameSize, A a)
    {
        const std::size_t totalSize = TotalSize(frameSize);
        void *raw = a.allocate(totalSize);

        if (raw == nullptr)
        {
            return nullptr;
        }

#if CORTADO_SIZED_FRAME_DEALLOCATION
        ::new (AllocatorAddress(raw, frameSize)) A(std::move(a));
        return raw;
#else
        ::new (raw) Header{frameSize, std::move(a)};
        return static_cast<std::byte *>(raw) + HeaderSize;
#endif
    }

    /// @brief Allocates frame using a default-constructed allocator.
    /// @param frameSize Frame size requested by compiler.
    /// @returns Pointer to frame start.
    ///
    static void *Allocate(std::size_t frameSize)
        requires std::default_initializable<A>
    {
        return Allocate(frameSize, A{});
    }

#if CORTADO_SIZED_FRAME_DEALLOCATION
    /// @brief Deallocates frame.
    /// @param frame Pointer to frame start.
    /// @param frameSize Frame size passed by compiler.
    ///
    static void Deallocate(void *frame, std::size_t frameSize) noexcept
    {
        A *stored = std::launder(
            reinterpret_cast<A *>(AllocatorAddress(frame, frameSize)));

        // Allocator must not live in the memory it frees
        //
        A a{std::move(*stored)};
        stored->~A();
        a.deallocate(frame, TotalSize(frameSize));
    }
#else
    /// @brief Deallocates frame.
    /// @param frame Pointer to frame start.
    ///
    static void Deallocate(void *frame) noexcept
    {
        void *raw = static_cast<std::byte *>(frame) - HeaderSize;
        Header *header = std::launder(static_cast<Header *>(raw));
        const std::size_t totalSize = TotalSize(header->FrameSize);

        // Allocator must not live in the memory it frees
        //
        A a{std::move(header->Allocator)};
        header->~Header();
        a.deallocate(raw, totalSize);
    }
#endif

private:
#if CORTADO_SIZED_FRAME_DEALLOCATION
    static constexpr std::size_t AllocatorOffset(std::size_t frameSize) noexcept
    {
        return AlignUp(frameSize, alignof(A));
    }

    static constexpr std::size_t TotalSize(std::size_t frameSize) noexcept
    {
        return AllocatorOffset(frameSize) + sizeof(A);
    }

    static std::byte *AllocatorAddress(void *raw,
                                       std::size_t frameSize) noexcept
    {
        return static_cast<std::byte *>(raw) + AllocatorOffset(frameSize);
    }
#else
    struct Header
    {
        std::size_t FrameSize;
        A Allocator;
    };

    static constexpr std::size_t HeaderSize =
        AlignUp(sizeof(Header), CoroutineFrameAlignment);

    static constexpr std::size_t TotalSize(std::size_t frameSize) noexcept
    {
        return HeaderSize + frameSize;
    }
#endif
};

/// @brief Frame allocation for
/// @link Cortado::Concepts::TrivialCoroutineAllocator
/// TrivialCoroutineAllocator@endlink. The allocator is never stored: a fresh
/// instance is used on both allocation and deallocation.
///
/// Memory layout:
/// - sized delete:   | frame |
/// - unsized delete: | size | pad | frame |
///
/// @tparam A Allocator type.
///
template <Concepts::TrivialCoroutineAllocator A>
class CoroutineFrameAllocation<A>
{
public:
#if CORTADO_SIZED_FRAME_DEALLOCATION
    /// @brief Allocates frame.
    /// @param frameSize Frame size requested by compiler.
    /// @returns Pointer to frame start.
    ///
    static void *Allocate(std::size_t frameSize)
    {
        return A{}.allocate(frameSize);
    }

    /// @brief Deallocates frame.
    /// @param frame Pointer to frame start.
    /// @param frameSize Frame size passed by compiler.
    ///
    static void Deallocate(void *frame, std::size_t frameSize) noexcept
    {
        A{}.deallocate(frame, frameSize);
    }
#else
    /// @brief Allocates frame preceded by its size.
    /// @param frameSize Frame size requested by compiler.
    /// @returns Pointer to frame start or nullptr if allocator returned
    /// nullptr.
    ///
    static void *Allocate(std::size_t frameSize)
    {
        void *raw = A{}.allocate(HeaderSize + frameSize);

        if (raw == nullptr)
        {
            return nullptr;
        }

        ::new (raw) std::size_t{frameSize};
        return static_cast<std::byte *>(raw) + HeaderSize;
    }

    /// @brief Deallocates frame.
    /// @param frame Pointer to frame start.
    ///
    static void Deallocate(void *frame) noexcept
    {
        void *raw = static_cast<std::byte *>(frame) - HeaderSize;
        const std::size_t frameSize =
            *std::launder(static_cast<std::size_t *>(raw));

        A{}.deallocate(raw, HeaderSize + frameSize);
    }

private:
    static constexpr std::size_t HeaderSize =
        AlignUp(sizeof(std::size_t), CoroutineFrameAlignment);
#endif
};

} // namespace Cortado::Detail

#endif // CORTADO_DETAIL_COROUTINE_FRAME_ALLOCATION_H
