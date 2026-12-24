/// @file Await.h
/// Definitions of frequently used awaiters.
///

#ifndef CORTADO_AWAIT_H
#define CORTADO_AWAIT_H

// Cortado
//
#include <Cortado/AsyncEvent.h>
#include <Cortado/Task.h>
#include <Cortado/Concepts/BackgroundResumable.h>

// STL
//
#include <memory>

namespace Cortado
{
/// @brief Task-to-task awaiter implementation.
/// @tparam R Return value type of coroutine that awaits.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink.
///
template <typename R, Concepts::TaskImpl T>
struct Task<R, T>::TaskAwaiter : AwaiterBase
{
    /// @brief Constructor. Saving a task that we are going to resume.
    /// @param task The task to resume.
    ///
    TaskAwaiter(Task<R, T> &&task) :
        m_awaitedTask(std::forward<Task<R, T>>(task))
    {
    }

    /// @brief Compiler contract: If task is ready, we can immediately resume.
    ///
    bool await_ready()
    {
        return m_awaitedTask.m_handle.promise().Ready();
    }

    /// @brief Compiler contract: Suspend actions if co_await target is not
    /// ready.
    ///
    template <Concepts::TaskImpl T2, typename R2>
    void await_suspend(std::coroutine_handle<Detail::PromiseType<T2, R2>> h)
    {
        Base::await_suspend(h);
        m_awaitedTask.m_handle.promise().SetContinuation(h);
    }

    /// @brief Compiler contract: Resume action - take co_await's target result.
    ///
    R await_resume()
    {
        Base::await_resume();
        return m_awaitedTask.Get();
    }

private:
    Task<R, T> m_awaitedTask;
};

/// @brief Compiler contract: co_await operator implementation when a task
/// awaits for another task.
/// @tparam R Return value type of coroutine that awaits.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink.
/// @returns TaskAwaiter.
///
template <typename R, Concepts::TaskImpl T>
inline auto operator co_await(Task<R, T> &&rvalue)
{
    return typename Task<R, T>::TaskAwaiter{std::forward<Task<R, T>>(rvalue)};
}

/// @brief Task-to-task awaiter implementation which only awaits completion
/// without taking result.
/// @tparam R Return value type of coroutine that awaits.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink.
///
template <typename R, Concepts::TaskImpl T>
struct Task<R, T>::TaskLValueAwaier : AwaiterBase
{
    /// @brief Constructor. Saving a task that we are going to resume.
    /// @param task The task to resume.
    ///
    TaskLValueAwaier(Task<R, T> &awaitedTask) : m_awaitedTask{awaitedTask}
    {
    }

    /// @brief Compiler contract: If task is ready, we can immediately resume.
    ///
    bool await_ready()
    {
        return m_awaitedTask.m_handle.promise().Ready();
    }

    /// @brief Compiler contract: Suspend actions if co_await target is not
    /// ready.
    ///
    template <Concepts::TaskImpl T2, typename R2>
    void await_suspend(std::coroutine_handle<Detail::PromiseType<T2, R2>> h)
    {
        Base::await_suspend(h);
        m_awaitedTask.m_handle.promise().SetContinuation(h);
    }

    /// @brief Compiler contract: Resume action - do nothing, just restore
    /// AwaiterBase state.
    ///
    using Base::await_resume;

private:
    Task<R, T> &m_awaitedTask;
};

/// @brief Compiler contract: co_await operator implementation when a task
/// awaits for another task.
/// @tparam R Return value type of coroutine that awaits.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink.
/// @returns TaskLValueAwaier.
///
template <typename R, Concepts::TaskImpl T>
auto operator co_await(Task<R, T> &lvalue)
{
    return typename Task<R, T>::TaskLValueAwaier{lvalue};
}

/// @brief Awaiter that transfers coroutine execution to a default scheduler.
///
struct ResumeBackgroundAwaiter : AwaiterBase
{
    /// @brief Compiler contract: We indicate that a task is not ready to
    /// always transfer task to the scheduler.
    ///
    bool await_ready()
    {
        return false;
    }

    /// @brief Compiler contract: Suspend actions - suspend and move to a the
    /// scheduler.
    ///
    template <Concepts::BackgroundResumable T, typename R>
    void await_suspend(std::coroutine_handle<Detail::PromiseType<T, R>> h)
    {
        Base::await_suspend(h);

        T::GetDefaultBackgroundScheduler().Schedule(h);
    }

    /// @brief Compiler contract: Resume action - do nothing, just restore
    /// AwaiterBase state.
    ///
    using Base::await_resume;
};

/// @brief co_await shortcut for resuming on a different thread.
///
inline ResumeBackgroundAwaiter ResumeBackground()
{
    return {};
}

/// @brief Await for all tasks to complete.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink.
/// @tparam R Return value type of coroutine that awaits.
/// @tparam Args Other tasks.
/// @param first First task to await.
/// @param next Other tasks to await.
/// @return Task<void, T>.
///
template <Concepts::TaskImpl T, typename R, typename... Args>
    requires std::is_default_constructible_v<typename T::Allocator>
inline Task<void, T> WhenAll(Task<R, T> &first, Args &...next)
{
    using AllocatorT = typename T::Allocator;

    return WhenAll(AllocatorT{}, first, next...);
}

/// @brief Await for all tasks to complete.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink.
/// @tparam R Return value type of coroutine that awaits.
/// @tparam Args Other tasks.
/// @param alloc Coroutine allocator.
/// @param first First task to await.
/// @param next Other tasks to await.
/// @return Task<void, T>.
///
template <Concepts::TaskImpl T, typename R, typename... Args>
inline Task<void, T> WhenAll(typename T::Allocator alloc,
                             Task<R, T> &first,
                             Args &...next)
{
    co_await first;
    (void(co_await next), ...);
}

/// @brief Awaiter that transfers coroutine execution to a specified scheduler.
///
template <Concepts::CoroutineScheduler T>
struct CoroutineSchedulerAwaiter : AwaiterBase
{
    /// @brief Constructor. Saving a scheduler on which we will resume
    /// coroutine.
    /// @param sched The target scheduler.
    ///
    CoroutineSchedulerAwaiter(T &sched) : m_scheduler{sched}
    {
    }

    /// @brief Compiler contract: We indicate that a task is not ready to
    /// always transfer task to the scheduler.
    ///
    bool await_ready()
    {
        return false;
    }

    /// @brief Compiler contract: Suspend actions - suspend and move to a the
    /// scheduler.
    ///
    template <Concepts::TaskImpl TTask, typename R>
    void await_suspend(std::coroutine_handle<Detail::PromiseType<TTask, R>> h)
    {
        Base::await_suspend(h);

        m_scheduler.Schedule(h);
    }

    /// @brief Compiler contract: Resume action - do nothing, just restore
    /// AwaiterBase state.
    ///
    using AwaiterBase::await_resume;

private:
    T &m_scheduler;
};

/// @brief co_await implementation to transfer on specific scheduler.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink.
/// @param sched Scheduler to which coroutine is transfered.
/// @returns CoroutineSchedulerAwaiter.
///
template <Concepts::CoroutineScheduler T>
inline auto operator co_await(T &sched)
{
    return CoroutineSchedulerAwaiter{sched};
};

/// @brief Await for any task to complete.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink.
/// @tparam R Return value type of coroutine that awaits.
/// @tparam Args Other tasks.
/// @param alloc Coroutine allocator.
/// @param first First task to await.
/// @param next Other tasks to await.
/// @return Task<void, T>.
///
template <Concepts::TaskImpl T, typename R, typename... Args>
inline Task<void, T> WhenAny(typename T::Allocator alloc,
                             Task<R, T> &first,
                             Args &...next)
{
    using AtomicT = typename T::Atomic;

    struct RefCountedEvent :
        public Cortado::Detail::AtomicRefCount<AtomicT>,
        public AsyncEvent<AtomicT>
    {
    };

    auto refCountedEventDeleter = [&](RefCountedEvent *e)
    {
        if (e->Release() == 0)
        {
            e->~RefCountedEvent();
            alloc.deallocate(reinterpret_cast<std::byte *>(e),
                             sizeof(RefCountedEvent));
        }
    };

    using RefCountedEventPtr =
        std::unique_ptr<RefCountedEvent, decltype(refCountedEventDeleter)>;

    RefCountedEventPtr sharedEvent{
        reinterpret_cast<RefCountedEvent *>(alloc.allocate(sizeof(RefCountedEvent))),
                                   refCountedEventDeleter};

    ::new (sharedEvent.get()) RefCountedEvent{};

    /// @brief RAII guard that signals the shared event on destruction,
    /// ensuring Set() is called even if co_await throws.
    ///
    struct EventSetGuard
    {
        RefCountedEvent *Event;
        EventSetGuard(RefCountedEvent *e) : Event{e} { Event->AddRef(); }
        ~EventSetGuard() { Event->Set(); }
    };

    auto onCompleted = [](Task<R, T> &t, auto event) -> Task<void, T>
    {
        EventSetGuard guard{event.get()};
        co_await t;
    };

    onCompleted(first,
                RefCountedEventPtr{sharedEvent.get(), refCountedEventDeleter});
    (onCompleted(next,
                 RefCountedEventPtr{sharedEvent.get(), refCountedEventDeleter}),
     ...);

    co_await sharedEvent->WaitAsync();
}

/// @brief Await for any task to complete.
/// @tparam T @link Cortado::Concepts::TaskImpl TaskImpl@endlink.
/// @tparam R Return value type of coroutine that awaits.
/// @tparam Args Other tasks.
/// @param first First task to await.
/// @param next Other tasks to await.
/// @return Task<void, T>.
///
template <Concepts::TaskImpl T, typename R, typename... Args>
    requires std::is_default_constructible_v<typename T::Allocator>
inline Task<void, T> WhenAny(Task<R, T> &first, Args &...next)
{
    using AllocatorT = typename T::Allocator;

    return WhenAny(AllocatorT{}, first, next...);
}

} // namespace Cortado

#endif