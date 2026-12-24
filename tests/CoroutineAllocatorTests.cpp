/// @file CoroutineAllocatorTests.cpp
/// Tests for allocator behavior.
///

// gtest
//
#include <gtest/gtest.h>

// Cortado
//
#include <Cortado/Await.h>

// STL
//
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <unordered_map>

struct SharedAllocatorState
{
    std::atomic_int AllocationCount = 0;

    std::atomic_int DeallocationCount = 0;

    std::atomic_int CopyConstructedCount = 0;

    std::atomic_int MoveConstructedCount = 0;

    std::atomic_int DestructedCount = 0;

    std::atomic_int SizeMismatchCount = 0;

    std::unordered_map<void *, std::size_t> AllocatedPointers;

    void *allocate(std::size_t sz)
    {
        ++AllocationCount;
        void *ptr = std::malloc(sz);
        AllocatedPointers.emplace(ptr, sz);
        return ptr;
    }

    void deallocate(void *ptr, std::size_t sz) noexcept
    {
        ++DeallocationCount;
        auto it = AllocatedPointers.find(ptr);
        if (it == AllocatedPointers.end() || it->second != sz)
        {
            ++SizeMismatchCount;
        }
        else
        {
            AllocatedPointers.erase(it);
        }
        std::free(ptr);
    }
};

class TestAllocator
{
public:
    std::shared_ptr<SharedAllocatorState> State;

    TestAllocator(std::shared_ptr<SharedAllocatorState> state) : State(state)
    {
    }

    TestAllocator(const TestAllocator &other)
    {
        State = other.State;
        ++State->CopyConstructedCount;
    }

    TestAllocator &operator=(const TestAllocator &other)
    {
        if (this != &other)
        {
            State = other.State;
            ++State->CopyConstructedCount;
        }
        return *this;
    }

    TestAllocator(TestAllocator &&other) noexcept
    {
        State = std::move(other.State);
        ++State->MoveConstructedCount;
    }

    TestAllocator &operator=(TestAllocator &&other) noexcept
    {
        if (this != &other)
        {
            State = std::move(other.State);
            ++State->MoveConstructedCount;
        }
        return *this;
    }

    ~TestAllocator()
    {
        if (State)
        {
            ++State->DestructedCount;
        }
    }

    void *allocate(std::size_t sz)
    {
        return State->allocate(sz);
    }

    void deallocate(void *ptr, std::size_t sz) noexcept
    {
        State->deallocate(ptr, sz);
    }
};

template <typename AllocatorT>
struct TaskImplWithCustomAllocator :
    Cortado::Common::STLAtomic,
    Cortado::Common::STLExceptionHandler,
    Cortado::DefaultScheduler
{
    using Event = Cortado::DefaultEvent;
    using Allocator = AllocatorT;
};

TEST(CoroutineAllocatorTest, BasicAllocationDeallocationWithMovableAllocator)
{
    using Task =
        Cortado::Task<void, TaskImplWithCustomAllocator<TestAllocator>>;

    auto state = std::make_shared<SharedAllocatorState>();
    TestAllocator allocator{state};

    auto taskLambda = [](TestAllocator &) -> Task
    {
        co_return;
    };

    taskLambda(allocator).Get();

    EXPECT_EQ(1, state->AllocationCount)
        << "Expected 1 allocation for coroutine frame";

    EXPECT_EQ(1, state->DeallocationCount)
        << "Expected 1 deallocation for coroutine frame";

    EXPECT_EQ(1, state->CopyConstructedCount)
        << "Expected 1 copy of the coroutine argument during `new` call";

    EXPECT_EQ(2, state->MoveConstructedCount)
        << "Expected moves into the frame and out of it during `delete`";

    EXPECT_EQ(1, state->DestructedCount)
        << "Only the allocator moved out in `delete` holds state";

    EXPECT_EQ(0, state->SizeMismatchCount)
        << "Deallocation must receive the allocated pointer and size";

    EXPECT_TRUE(state->AllocatedPointers.empty())
        << "All allocated pointers must be deallocated";
}

struct NonMovableAllocator : TestAllocator
{
    using TestAllocator::TestAllocator;
    NonMovableAllocator(const NonMovableAllocator &other) = default;
    NonMovableAllocator &operator=(const NonMovableAllocator &other) = default;
    NonMovableAllocator(NonMovableAllocator &&) = delete;
    NonMovableAllocator &operator=(NonMovableAllocator &&) = delete;
};

struct ThrowingMoveAllocator : TestAllocator
{
    using TestAllocator::TestAllocator;
    ThrowingMoveAllocator(const ThrowingMoveAllocator &other) = default;
    ThrowingMoveAllocator(ThrowingMoveAllocator &&other) noexcept(false) :
        TestAllocator{other}
    {
    }
};

static_assert(!Cortado::Concepts::CoroutineAllocator<NonMovableAllocator>);
static_assert(!Cortado::Concepts::CoroutineAllocator<ThrowingMoveAllocator>);

TEST(CoroutineAllocatorTest, AllocationFailureBehaivor)
{
    struct ThrowingAllocator
    {
        void *allocate(std::size_t)
        {
            throw std::bad_alloc{};
        }
        void deallocate(void *, std::size_t) noexcept
        {
        }
    };

    using Task =
        Cortado::Task<void, TaskImplWithCustomAllocator<ThrowingAllocator>>;

    auto taskLambda = []() -> Task
    {
        co_return;
    };

    EXPECT_THROW(taskLambda(), std::bad_alloc);
}

struct CountingTrivialAllocator
{
    static inline int CopyCount = 0;
    static inline void *AllocatedPtr = nullptr;
    static inline std::size_t AllocatedSize = 0;
    static inline void *DeallocatedPtr = nullptr;
    static inline std::size_t DeallocatedSize = 0;

    CountingTrivialAllocator() = default;

    CountingTrivialAllocator(const CountingTrivialAllocator &) noexcept
    {
        ++CopyCount;
    }

    void *allocate(std::size_t sz)
    {
        AllocatedSize = sz;
        return AllocatedPtr = std::malloc(sz);
    }

    void deallocate(void *ptr, std::size_t sz) noexcept
    {
        DeallocatedPtr = ptr;
        DeallocatedSize = sz;
        std::free(ptr);
    }
};

static_assert(
    Cortado::Concepts::TrivialCoroutineAllocator<CountingTrivialAllocator>);
static_assert(Cortado::Concepts::TrivialCoroutineAllocator<
              Cortado::Common::STLAllocator>);
static_assert(!Cortado::Concepts::TrivialCoroutineAllocator<TestAllocator>);

struct ThrowingDeallocateAllocator
{
    void *allocate(std::size_t);
    void deallocate(void *, std::size_t);
};

static_assert(
    !Cortado::Concepts::CoroutineAllocator<ThrowingDeallocateAllocator>);

TEST(CoroutineAllocatorTest, TrivialAllocatorIsNeverStoredOrCopied)
{
    using Task = Cortado::Task<
        void,
        TaskImplWithCustomAllocator<CountingTrivialAllocator>>;

    auto taskLambda = []() -> Task
    {
        co_return;
    };

    taskLambda().Get();

    EXPECT_EQ(0, CountingTrivialAllocator::CopyCount);
    EXPECT_NE(nullptr, CountingTrivialAllocator::AllocatedPtr);
    EXPECT_EQ(CountingTrivialAllocator::AllocatedPtr,
              CountingTrivialAllocator::DeallocatedPtr);
    EXPECT_EQ(CountingTrivialAllocator::AllocatedSize,
              CountingTrivialAllocator::DeallocatedSize);
}

TEST(CoroutineAllocatorTest, FrameKeepsDefaultNewAlignment)
{
    // Pointer-sized allocator used to shift frame off the default new
    // alignment when stored in front of it.
    //
    struct PointerSizedAllocator
    {
        SharedAllocatorState *State;

        void *allocate(std::size_t sz)
        {
            return State->allocate(sz);
        }

        void deallocate(void *ptr, std::size_t sz) noexcept
        {
            State->deallocate(ptr, sz);
        }
    };

    constexpr std::size_t alignment = __STDCPP_DEFAULT_NEW_ALIGNMENT__;

    // Captures frame address, which is the pointer returned by promise
    // `operator new`.
    //
    struct FrameAddressAwaiter
    {
        std::uintptr_t &Address;

        bool await_ready() noexcept
        {
            return false;
        }

        bool await_suspend(std::coroutine_handle<> h) noexcept
        {
            Address = reinterpret_cast<std::uintptr_t>(h.address());
            return false;
        }

        void await_resume() noexcept
        {
        }
    };

    using Task =
        Cortado::Task<void, TaskImplWithCustomAllocator<PointerSizedAllocator>>;

    auto taskLambda = [](PointerSizedAllocator,
                         std::uintptr_t &frameAddress) -> Task
    {
        co_await FrameAddressAwaiter{frameAddress};
    };

    SharedAllocatorState state;
    std::uintptr_t frameAddress = 0;

    taskLambda(PointerSizedAllocator{&state}, frameAddress).Get();

    EXPECT_NE(0u, frameAddress);
    EXPECT_EQ(0u, frameAddress % alignment);
    EXPECT_EQ(1, state.AllocationCount);
    EXPECT_EQ(1, state.DeallocationCount);
    EXPECT_EQ(0, state.SizeMismatchCount);
    EXPECT_TRUE(state.AllocatedPointers.empty());
}

TEST(CoroutineAllocatorTest, AllocatorCopyFailureAllocatesNothing)
{
    struct ThrowingCopyAllocator
    {
        SharedAllocatorState *State;

        ThrowingCopyAllocator(SharedAllocatorState *state) : State{state}
        {
        }

        ThrowingCopyAllocator(const ThrowingCopyAllocator &)
        {
            throw std::bad_alloc{};
        }

        ThrowingCopyAllocator(ThrowingCopyAllocator &&) noexcept = default;

        void *allocate(std::size_t sz)
        {
            return State->allocate(sz);
        }

        void deallocate(void *ptr, std::size_t sz) noexcept
        {
            State->deallocate(ptr, sz);
        }
    };

    using Task = Cortado::Task<
        void,
        TaskImplWithCustomAllocator<ThrowingCopyAllocator>>;

    auto taskLambda = [](ThrowingCopyAllocator &) -> Task
    {
        co_return;
    };

    SharedAllocatorState state;
    ThrowingCopyAllocator allocator{&state};

    EXPECT_THROW(taskLambda(allocator), std::bad_alloc);
    EXPECT_EQ(0, state.AllocationCount)
        << "Allocator is copied before the frame memory is allocated";
}

struct DefaultConstructedStatefulAllocator
{
    static inline int CopyCount = 0;
    static inline int MoveCount = 0;

    int Tag = 42;

    DefaultConstructedStatefulAllocator() = default;

    DefaultConstructedStatefulAllocator(
        const DefaultConstructedStatefulAllocator &other) :
        Tag{other.Tag}
    {
        ++CopyCount;
    }

    DefaultConstructedStatefulAllocator(
        DefaultConstructedStatefulAllocator &&other) noexcept :
        Tag{other.Tag}
    {
        ++MoveCount;
    }

    void *allocate(std::size_t sz)
    {
        return std::malloc(sz);
    }

    void deallocate(void *ptr, std::size_t) noexcept
    {
        std::free(ptr);
    }
};

static_assert(!Cortado::Concepts::TrivialCoroutineAllocator<
              DefaultConstructedStatefulAllocator>);

TEST(CoroutineAllocatorTest, DefaultConstructedStatefulAllocatorIsNotCopied)
{
    using Task = Cortado::Task<
        void,
        TaskImplWithCustomAllocator<DefaultConstructedStatefulAllocator>>;

    auto taskLambda = []() -> Task
    {
        co_return;
    };

    taskLambda().Get();

    EXPECT_EQ(0, DefaultConstructedStatefulAllocator::CopyCount);
    EXPECT_EQ(2, DefaultConstructedStatefulAllocator::MoveCount)
        << "Expected moves into the frame and out of it during `delete`";
}

using TaskWithTestAllocator =
    Cortado::Task<void, TaskImplWithCustomAllocator<TestAllocator>>;

static TaskWithTestAllocator CoroutineWithTwoAllocators(const TestAllocator &,
                                                        TestAllocator)
{
    co_return;
}

TEST(CoroutineAllocatorTest, FirstArgumentAllocatorIsUsedByFreeFunction)
{
    auto first = std::make_shared<SharedAllocatorState>();
    auto second = std::make_shared<SharedAllocatorState>();

    CoroutineWithTwoAllocators(TestAllocator{first}, TestAllocator{second})
        .Get();

    EXPECT_EQ(1, first->AllocationCount);
    EXPECT_EQ(1, first->DeallocationCount);
    EXPECT_EQ(0, second->AllocationCount);
}