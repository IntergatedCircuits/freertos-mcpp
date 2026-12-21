// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_THREAD_HPP
#define FREERTOS_MCPP_THREAD_HPP

#include "freertos/stdlib.hpp"
#include "freertos/tick_timer.hpp"

// opaque thread definition
struct tskTaskControlBlock;

namespace freertos
{
namespace detail
{
constexpr ::UBaseType_t TOP_PRIORITY = configMAX_PRIORITIES - 1;
constexpr uint32_t MIN_STACK_SIZE = configMINIMAL_STACK_SIZE;

/// @brief  Thread entry point that calls a member function on the object passed as parameter.
template <class T, void (T::*F)()>
void thread_member_entry(void* obj)
{
    (static_cast<T*>(obj)->*F)();
}
} // namespace detail

class binary_semaphore;
class thread;

namespace this_thread
{
[[noreturn]] void terminate();
}

namespace detail
{
/// @brief  Rejects thread entry objects that derive from @ref thread. The task is created
///         in the @ref thread base constructor, so it could start running before
///         the derived object is constructed.
template <typename T>
inline void check_thread_object()
{
    static_assert(!std::is_base_of<thread, T>::value,
                  "A thread subclass can't pass itself to its thread: the task may start running "
                  "before the subclass is constructed.");
}
} // namespace detail

using notify_value = std::uint32_t;

/// @brief A thread of execution (a FreeRTOS task).
///
/// A thread ends in one of two ways:
/// - by itself: its function returns, or calls @ref this_thread::terminate;
/// - from outside: its @ref static_thread object is destroyed.
///
/// Returning from the thread function needs
/// @c configTASK_RETURN_ADDRESS defined as @c vTaskExitHandler (see the README);
/// ports that ignore @c configTASK_RETURN_ADDRESS (e.g. the POSIX port) need
/// @ref this_thread::terminate instead.
///
/// Who owns the thread's memory decides the rest of its lifetime:
///
/// **@ref static_thread: the object owns the memory, the user owns the object.**
/// - When the thread ends by itself, it signals its exit (waking a @ref join),
///   and then stays suspended in the kernel. Its object deletes it when it is
///   destroyed. The kernel doesn't use the object's memory after that, so the object
///   may be destroyed at any time, also right after @ref join returns.
/// - @ref get_state reports a thread that ended by itself as @c terminated
///   if @c configTHREAD_EXIT_CONDITION_INDEX is defined, and as @c suspended otherwise.
///   @ref resume doesn't restart it.
///   Until the thread has suspended itself, @ref get_state reports the kernel's state
///   (typically @c ready), not the above: right after @ref join returns, since the
///   thread signals its exit before it suspends, and after @ref resume, which makes it
///   ready until it runs and suspends again. @ref joinable is false from the exit signal on.
/// - Destroying the object of a running thread stops it where it is: it doesn't
///   release the mutexes or other resources the thread holds. Prefer making the
///   thread end, and @ref join it, before destroying its object.
/// - The object can't be destroyed from its own thread: use @ref this_thread::terminate.
/// - Exception: when dynamic allocation is enabled and the kernel is older than
///   FreeRTOS V11 (no @c xTaskGetStaticBuffers), the library can't tell static and
///   dynamic threads apart. A static thread that ends by itself is then deleted
///   right away, and its object must not be destroyed before the idle task has
///   cleaned it up.
///
/// **@ref dynamic_thread (from @ref make_thread): the kernel owns the memory.**
/// - It is always detached: it can only end by itself, and the kernel frees its
///   memory when it does. It can't be joined or deleted; both are rejected at compile time.
/// - The returned pointer is only valid while the thread is running. Once it has
///   ended, the memory may already be freed, so use the pointer only while the thread
///   is known to be running (e.g. it is waiting for something the caller provides).
///   This also applies to a @c thread* converted from it, or from @ref get_current.
/// - To wait for a dynamic thread to finish, let it signal the waiting thread
///   (e.g. through a semaphore) before it ends.
///
class thread : private ::StaticTask_t
{
  public:
    // kernel objects are neither copyable nor movable
    thread(const thread&) = delete;
    thread& operator=(const thread&) = delete;
    thread(thread&&) = delete;
    thread& operator=(thread&&) = delete;

    static constexpr std::size_t NAME_MAX_SIZE =
        configMAX_TASK_NAME_LEN - 1; // exclude the terminating '\0'

    using function = ::TaskFunction_t;

    using id = std::uintptr_t;

    /// @brief  Number of threads that can run concurrently.
    /// @return The number of cores the kernel schedules threads on
    MCPP_NODISCARD static constexpr unsigned int hardware_concurrency()
    {
#if defined(configNUMBER_OF_CORES)
        return configNUMBER_OF_CORES;
#elif defined(portNUM_PROCESSORS)
        return portNUM_PROCESSORS;
#else
        return 1;
#endif
    }

    /// @brief  Signals the thread's exit (waking a @ref join), and deletes the thread,
    ///         stopping its execution if it hasn't ended yet (see the class description).
    /// @remark Thread context callable, but not from the thread's own context
    ~thread();

#ifdef configTHREAD_EXIT_CONDITION_INDEX

  private:
    binary_semaphore* get_exit_condition() const;
    void set_exit_condition(binary_semaphore* cond);

  public:
    /// @brief  Waits for the thread to finish execution.
    ///         Returns immediately if the thread has already finished.
    /// @note   Only one thread may join a thread, and not from the joined thread's context.
    ///         A @ref dynamic_thread can't be joined (see the class description).
    void join();

    /// @brief  Checks if the thread is joinable (potentially executing).
    /// @return true if the thread is valid and hasn't been joined, false otherwise
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD bool joinable() const;

#endif // configTHREAD_EXIT_CONDITION_INDEX

    // detach is not supported:
    // a dynamic_thread is always detached, a static_thread is owned by its object

    /// @brief  Suspends the execution of the thread, until @ref resume is called.
    /// @remark Thread context callable
    void suspend();

    /// @brief  Resumes the execution of the suspended thread.
    /// @remark Thread and ISR context callable
    void resume();

    /// @brief  Provides a unique identifier of the thread.
    /// @return The thread's unique identifier (0 is reserved as invalid),
    ///         which is valid while the thread exists
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD id get_id() const;

    /// @brief  Reads the thread's friendly name (the string's size is limited to @ref
    /// NAME_MAX_SIZE).
    /// @return Pointer to the thread's name
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD const char* get_name() const;

    /// @brief  Possible operating states of a thread.
    enum class state
    {
        running = 0,
        ready,
        suspended,
        terminated,
        blocked, ///< waiting for an event or a timeout
    };

    /// @brief  Reads the current state of the thread.
    /// @return The current state of the thread
    /// @remark Thread context callable
    /// @note   A thread that ended by itself is reported as ended only once it has
    ///         suspended itself; until then (e.g. right after @ref join returns, or after
    ///         @ref resume) its kernel state is reported, see @ref thread.
    MCPP_NODISCARD state get_state() const;

    /// @brief  Returns the currently executing thread.
    /// @return Pointer to the currently executing thread
    /// @remark Thread context callable (obviously)
    MCPP_NODISCARD static thread* get_current();

    /// @brief  Thin type wrapper for thread priority.
    /// @note   The value must be less than configMAX_PRIORITIES, the kernel asserts on it
    ///         when a thread is created or its priority is changed.
    class priority final
    {
      public:
        using value_type = ::UBaseType_t;

        /// @brief  Default priority is 1, to preempt the built-in IDLE thread of the RTOS.
        constexpr priority() : value_(1) {}
        constexpr explicit priority(value_type value) : value_(value) {}
        MCPP_NODISCARD constexpr value_type value() const { return value_; }

        static constexpr priority max() { return priority(detail::TOP_PRIORITY); }
        static constexpr priority min() { return priority(0); }

        /// @brief  Relative priorities, e.g. one level above another thread's.
        MCPP_NODISCARD constexpr priority operator+(value_type offset) const
        {
            return priority(value_ + offset);
        }
        MCPP_NODISCARD constexpr priority operator-(value_type offset) const
        {
            return priority(value_ - offset);
        }

        friend constexpr bool operator==(priority a, priority b) { return a.value_ == b.value_; }
        friend constexpr bool operator!=(priority a, priority b) { return a.value_ != b.value_; }
        friend constexpr bool operator<(priority a, priority b) { return a.value_ < b.value_; }
        friend constexpr bool operator<=(priority a, priority b) { return a.value_ <= b.value_; }
        friend constexpr bool operator>(priority a, priority b) { return a.value_ > b.value_; }
        friend constexpr bool operator>=(priority a, priority b) { return a.value_ >= b.value_; }

      private:
        value_type value_;
    };

    /// @brief  Returns the thread's current priority level.
    /// @return The priority of the thread
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD priority get_priority() const;

    /// @brief  Changes the thread's priority level.
    /// @param  prio: the new priority
    /// @remark Thread context callable
    void set_priority(priority prio);

    // use make_thread() instead
    void* operator new(size_t size) = delete;
    void* operator new[](size_t size) = delete;

    /// @brief  Empty delete operator, since the destructor does the memory freeing
    ///         if the object was dynamically allocated
    void operator delete(void*) {}
    void operator delete[](void*) {}

#if (configUSE_TASK_NOTIFICATIONS == 1)

    using notify_value = std::uint32_t;

    /// @brief A lightweight synchronization and inter-process communication mechanism
    /// for a single thread.
    /// @note  The object holds no state besides its target, so one object may be used
    ///        from any number of threads and ISRs. The sending operations can report
    ///        the thread's notification value from before the operation, through their
    ///        optional @p previous parameter.
    class notifier final
    {
      public:
        constexpr explicit notifier(thread& t = *thread::get_current()) : thread_(&t) {}

        using index_type = ::UBaseType_t;

#if (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)

        constexpr notifier(thread& t, index_type index) : thread_(&t), index_(index) {}

#endif // (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)

        /// @brief  Reads the thread's notification value.
        /// @remark Thread context callable
        MCPP_NODISCARD notify_value get_value() { return clear(0); }

        /// @brief  Notifies the thread without changing its notification value.
        /// @param  previous: if not null, receives the notification value
        /// @remark Thread and ISR context callable
        void signal(notify_value* previous = nullptr);

        /// @brief  Clears the thread's pending notification.
        /// @return true if a notification was pending
        /// @remark Thread context callable
        bool cancel_signal();

        /// @brief  Increments the thread's notification value.
        /// @param  previous: if not null, receives the notification value before the increment
        /// @remark Thread and ISR context callable
        void increment(notify_value* previous = nullptr);

        /// @brief  Sets flags in the thread's notification value.
        /// @param  flags: the flags to set
        /// @param  previous: if not null, receives the notification value before the change
        /// @remark Thread and ISR context callable
        void set_flags(notify_value flags, notify_value* previous = nullptr);
        template <typename T>
        void set_flags(T flags, notify_value* previous = nullptr)
        {
            const auto method =
                static_cast<void (notifier::*)(notify_value, notify_value*)>(&notifier::set_flags);
            (this->*method)(static_cast<notify_value>(flags), previous);
        }

        /// @brief  Clears flags in the thread's notification value.
        /// @param  flags: the flags to clear
        /// @return The notification value before the change
        /// @remark Thread context callable
        notify_value clear_flags(notify_value flags) { return clear(flags); }
        template <typename T>
        notify_value clear_flags(T flags)
        {
            const auto method =
                static_cast<notify_value (notifier::*)(notify_value)>(&notifier::clear_flags);
            return (this->*method)(static_cast<notify_value>(flags));
        }

        /// @brief  Sets the thread's notification value, unless a notification is pending.
        /// @param  new_value: the value to set
        /// @param  previous: if not null, receives the notification value before the call
        /// @return true if the value was set
        /// @remark Thread and ISR context callable
        MCPP_NODISCARD bool try_set_value(notify_value new_value, notify_value* previous = nullptr);

        /// @brief  Sets the thread's notification value, overwriting it.
        /// @param  new_value: the value to set
        /// @param  previous: if not null, receives the notification value before the change
        /// @remark Thread and ISR context callable
        void set_value(notify_value new_value, notify_value* previous = nullptr);

        /// @brief  Clears the thread's notification value.
        /// @return The notification value before the change
        /// @remark Thread context callable
        notify_value reset_value() { return clear(~notify_value(0)); }

        MCPP_NODISCARD thread* get_thread() const { return thread_; }

      private:
        thread* const thread_;

#if (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)

        const index_type index_ = 0;

#endif // (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)

        ::tskTaskControlBlock* handle() const { return const_cast<thread*>(thread_)->handle(); }

        constexpr index_type index() const
        {
#if (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)
            return index_;
#else
            return 0;
#endif
        }

        bool notify(unsigned action, notify_value value, notify_value* previous);
        notify_value clear(notify_value flags);
    };

#endif // (configUSE_TASK_NOTIFICATIONS == 1)

    static constexpr const char* DEFAULT_NAME = "anonym";
    static constexpr size_t DEFAULT_STACK_SIZE = detail::MIN_STACK_SIZE * sizeof(::StackType_t);

  protected:
    thread(::StackType_t* pstack, std::uint32_t stack_size, function func, void* param,
           priority prio, const char* name);

    ::tskTaskControlBlock* handle() const
    {
        return reinterpret_cast<::tskTaskControlBlock*>(const_cast<thread*>(this));
    }

  private:
    friend void this_thread::terminate();

    void signal_exit();
};

#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)

/// @brief  A thread created by @ref make_thread. The kernel owns its memory, and frees it
///         when the thread ends, so it is always detached (see @ref thread).
///         It can't be joined or deleted: the pointer may already be dangling by then.
/// @note   The conversion to @c thread* is allowed, so it can be passed where a thread
///         is expected, but the same rules apply to the converted pointer.
class dynamic_thread final : public thread
{
  public:
    ~dynamic_thread() = delete;
#ifdef configTHREAD_EXIT_CONDITION_INDEX
    void join() = delete;
    bool joinable() const = delete;
#endif
};

/// @brief  Creates a new thread by allocating memory on the heap, and initializing it.
///         The thread becomes ready to execute within this call, meaning that it might
///         have started running (or even ended) by the time this call returns.
/// @param  func:      the function to execute in the thread context
/// @param  param:     opaque parameter to pass to the thread function,
///                    which must be fully constructed
/// @param  stacksize: size of the thread's stack in bytes
/// @param  prio:      thread priority level
/// @param  name:      short label for identifying the thread
/// @return pointer to the newly created thread, valid only while it is running,
///         or nullptr if allocation failed
MCPP_NODISCARD dynamic_thread* make_thread(thread::function func, void* param,
                                           size_t stacksize = thread::DEFAULT_STACK_SIZE,
                                           thread::priority prio = thread::priority(),
                                           const char* name = thread::DEFAULT_NAME);

template <typename T>
MCPP_NODISCARD static
    typename std::enable_if<(sizeof(T) == sizeof(std::uintptr_t)), dynamic_thread*>::type
    make_thread(void (*func)(T), T arg, size_t stacksize = thread::DEFAULT_STACK_SIZE,
                thread::priority prio = thread::priority(), const char* name = thread::DEFAULT_NAME)
{
    return make_thread(bit_cast<thread::function>(func), bit_cast<void*>(arg), stacksize, prio,
                       name);
}

template <typename T>
MCPP_NODISCARD dynamic_thread*
make_thread(void (*func)(T*), T* arg, size_t stacksize = thread::DEFAULT_STACK_SIZE,
            thread::priority prio = thread::priority(), const char* name = thread::DEFAULT_NAME)
{
    return make_thread(reinterpret_cast<thread::function>(func), static_cast<void*>(arg), stacksize,
                       prio, name);
}

template <typename T>
MCPP_NODISCARD dynamic_thread*
make_thread(void (*func)(T*), T& arg, size_t stacksize = thread::DEFAULT_STACK_SIZE,
            thread::priority prio = thread::priority(), const char* name = thread::DEFAULT_NAME)
{
    return make_thread(reinterpret_cast<thread::function>(func), static_cast<void*>(&arg),
                       stacksize, prio, name);
}

/// @brief  Creates a new thread that executes a member function of an object.
/// @param  obj:       the object whose member function the thread executes
/// @param  (unnamed): the member function, e.g. @c member<&T::run> (C++17) or
///                    @c member_function<decltype(&T::run), &T::run>{} (C++14)
/// @param  stacksize: size of the thread's stack in bytes
/// @param  prio:      thread priority level
/// @param  name:      short label for identifying the thread
/// @return pointer to the newly created thread, valid only while it is running,
///         or nullptr if allocation failed
template <class T, void (T::*F)()>
MCPP_NODISCARD dynamic_thread*
make_thread(typename detail::non_deduced<T>::type& obj, member_function<void (T::*)(), F>,
            size_t stacksize = thread::DEFAULT_STACK_SIZE,
            thread::priority prio = thread::priority(), const char* name = thread::DEFAULT_NAME)
{
    return make_thread(&detail::thread_member_entry<T, F>, static_cast<void*>(&obj), stacksize,
                       prio, name);
}

#endif // (configSUPPORT_DYNAMIC_ALLOCATION == 1)

/// @brief  A thread with statically allocated stack.
///
/// @attention The task is created in the constructor, and it may start running
/// before the constructor returns: immediately if its priority is higher than
/// the creator's, at the next tick if it's equal (with time slicing), and at any
/// time on another core in SMP configurations. Everything the thread function
/// uses must therefore be fully constructed before the thread object.
///
/// - A subclass of @ref thread can't pass itself (or a member function of itself)
///   to its own thread; this is rejected at compile time.
/// - When the thread object is a member of the object it passes to its thread
///   (e.g. @c *this with a member function), declare the thread as the last member,
///   and don't rely on anything that the enclosing constructor's body sets up.
///   The same applies to a pointer passed through the untyped @c void* constructor,
///   which can't be checked.
template <const std::size_t STACK_SIZE_BYTES>
class static_thread final : public thread
{
  public:
    static constexpr std::size_t STACK_SIZE = STACK_SIZE_BYTES;

    /// @brief  Constructs a static thread. The thread becomes ready to execute
    ///         within this call, meaning that it might have started running
    ///         by the time this call returns.
    /// @param  func:      the function to execute in the thread context
    /// @param  param:     opaque parameter to pass to the thread function,
    ///                    which must be fully constructed (see @ref static_thread)
    /// @param  prio:      thread priority level
    /// @param  name:      short label for identifying the thread
    static_thread(function func, void* param, priority prio = priority(),
                  const char* name = DEFAULT_NAME)
        : thread(stack_, sizeof(stack_) / sizeof(stack_[0]), func, param, prio, name)
    {}

    template <typename T>
    static_thread(
        typename std::enable_if<(sizeof(T) == sizeof(std::uintptr_t)), void (*)(T)>::type func,
        T arg, priority prio = priority(), const char* name = DEFAULT_NAME)
        : static_thread(bit_cast<function>(func), bit_cast<void*>(arg), prio, name)
    {}

    template <typename T>
    static_thread(void (*func)(T*), T* arg, priority prio = priority(),
                  const char* name = DEFAULT_NAME)
        : static_thread(reinterpret_cast<function>(func), static_cast<void*>(arg), prio, name)
    {
        detail::check_thread_object<T>();
    }

    template <typename T>
    static_thread(void (*func)(T*), T& arg, priority prio = priority(),
                  const char* name = DEFAULT_NAME)
        : static_thread(reinterpret_cast<function>(func), static_cast<void*>(&arg), prio, name)
    {
        detail::check_thread_object<T>();
    }

    /// @brief  Constructs a static thread that executes a member function of an object.
    /// @param  obj:       the object whose member function the thread executes,
    ///                    which must be fully constructed (see @ref static_thread)
    /// @param  (unnamed): the member function, e.g. @c member<&T::run> (C++17) or
    ///                    @c member_function<decltype(&T::run), &T::run>{} (C++14)
    /// @param  prio:      thread priority level
    /// @param  name:      short label for identifying the thread
    template <class T, void (T::*F)()>
    static_thread(typename detail::non_deduced<T>::type& obj, member_function<void (T::*)(), F>,
                  priority prio = priority(), const char* name = DEFAULT_NAME)
        : static_thread(&detail::thread_member_entry<T, F>, static_cast<void*>(&obj), prio, name)
    {
        detail::check_thread_object<T>();
    }

  private:
    ::StackType_t stack_[STACK_SIZE_BYTES / sizeof(::StackType_t)];
};

/// @brief  Namespace offering control on the current thread of execution.
namespace this_thread
{
/// @brief  Yields execution of the current thread so the OS can schedule
///         other thread(s) for the remainder of the time slice.
void yield();

/// @brief  Provides a unique identifier of the current thread.
/// @return The current thread's unique identifier
MCPP_NODISCARD thread::id get_id();

void sleep_for(tick_timer::duration rel_time);

/// @brief  Blocks the current thread's execution for a given duration.
/// @param  rel_time: duration to block the current thread
template <class Rep, class Period>
inline void sleep_for(const std::chrono::duration<Rep, Period>& rel_time)
{
    // workaround to prevent this function calling itself
    const auto ticks_sleep_for = static_cast<void (*)(tick_timer::duration)>(&sleep_for);
    ticks_sleep_for(detail::to_tick_duration(rel_time));
}

/// @brief  Blocks the current thread's execution until the given deadline.
/// @param  abs_time: deadline to block the current thread
template <class Clock, class Duration>
inline void sleep_until(const std::chrono::time_point<Clock, Duration>& abs_time)
{
    sleep_for(duration_until(abs_time));
}

/// @brief  Ends the current thread. Its exit is signalled (waking a @ref thread::join).
///         A @ref static_thread then stays suspended until its object is destroyed,
///         a @ref dynamic_thread is deleted and its memory freed by the kernel
///         (see @ref thread).
[[noreturn]]
void terminate();

#if (configUSE_TASK_NOTIFICATIONS == 1)

/// @brief  Wait for a notifier to signal the current thread.
/// @param  rel_time: maximum duration to wait for the notification
/// @param  value: it is set to the value of the notification as it is received
/// @param  clear_flags_before: these flags are cleared from the notification value
///         before the waiting begins
/// @param  clear_flags_after: these flags are cleared from the notification value
///         after the signal was received (only if it was received)
/// @return true if a notification was received, false if timed out
MCPP_NODISCARD bool wait_notification_for(const tick_timer::duration& rel_time,
                                          thread::notify_value* value,
                                          thread::notify_value clear_flags_before = 0,
                                          thread::notify_value clear_flags_after = 0);

template <class Rep, class Period>
MCPP_NODISCARD inline auto wait_notification_for(const std::chrono::duration<Rep, Period>& rel_time,
                                                 thread::notify_value* value,
                                                 thread::notify_value clear_flags_before = 0,
                                                 thread::notify_value clear_flags_after = 0)
{
    // workaround to prevent this function calling itself
    const auto ticks_wait_notification_for =
        static_cast<bool (*)(const tick_timer::duration&, thread::notify_value*,
                             thread::notify_value, thread::notify_value)>(&wait_notification_for);
    return ticks_wait_notification_for(detail::to_tick_duration(rel_time), value,
                                       clear_flags_before, clear_flags_after);
}

template <class Clock, class Duration>
MCPP_NODISCARD inline auto
wait_notification_until(const std::chrono::time_point<Clock, Duration>& abs_time,
                        thread::notify_value* value, thread::notify_value clear_flags_before = 0,
                        thread::notify_value clear_flags_after = 0)
{
    return wait_notification_for(duration_until(abs_time), value, clear_flags_before,
                                 clear_flags_after);
}

inline void wait_notification(thread::notify_value* value,
                              thread::notify_value clear_flags_before = 0,
                              thread::notify_value clear_flags_after = 0)
{
    (void)wait_notification_for(forever, value, clear_flags_before, clear_flags_after);
}

/// @brief  Wait for a notifier to signal the current thread.
/// @param  rel_time: maximum duration to wait for the notification
/// @return true if a notification was received, false if timed out
MCPP_NODISCARD inline bool wait_signal_for(const tick_timer::duration& rel_time)
{
    return wait_notification_for(rel_time, nullptr);
}

template <class Rep, class Period>
MCPP_NODISCARD inline auto wait_signal_for(const std::chrono::duration<Rep, Period>& rel_time)
{
    // workaround to prevent this function calling itself
    const auto ticks_wait_signal_for =
        static_cast<bool (*)(const tick_timer::duration&)>(&wait_signal_for);
    return ticks_wait_signal_for(detail::to_tick_duration(rel_time));
}

template <class Clock, class Duration>
MCPP_NODISCARD inline auto
wait_signal_until(const std::chrono::time_point<Clock, Duration>& abs_time)
{
    return wait_signal_for(duration_until(abs_time));
}

inline void wait_signal()
{
    (void)wait_signal_for(forever);
}

MCPP_NODISCARD notify_value try_acquire_notification_for(const tick_timer::duration& rel_time,
                                                         bool acquire_single = false);

template <class Rep, class Period>
MCPP_NODISCARD inline auto
try_acquire_notification_for(const std::chrono::duration<Rep, Period>& rel_time,
                             bool acquire_single = false)
{
    // workaround to prevent this function calling itself
    const auto ticks_try_acquire_notification_for =
        static_cast<notify_value (*)(const tick_timer::duration&, bool)>(
            &try_acquire_notification_for);
    return ticks_try_acquire_notification_for(detail::to_tick_duration(rel_time), acquire_single);
}

template <class Clock, class Duration>
MCPP_NODISCARD inline auto
try_acquire_notification_until(const std::chrono::time_point<Clock, Duration>& abs_time,
                               bool acquire_single = false)
{
    return try_acquire_notification_for(duration_until(abs_time), acquire_single);
}

inline notify_value acquire_notification(bool acquire_single = false)
{
    return try_acquire_notification_for(forever, acquire_single);
}

#if (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)

/// @brief  Wait for a notifier to signal the current thread.
/// @param  index: notification selector index
/// @param  rel_time: maximum duration to wait for the notification
/// @param  value: it is set to the value of the notification as it is received
/// @param  clear_flags_before: these flags are cleared from the notification value
///         before the waiting begins
/// @param  clear_flags_after: these flags are cleared from the notification value
///         after the signal was received (only if it was received)
/// @return true if a notification was received, false if timed out
MCPP_NODISCARD bool wait_notification_for(thread::notifier::index_type index,
                                          const tick_timer::duration& rel_time,
                                          thread::notify_value* value,
                                          thread::notify_value clear_flags_before = 0,
                                          thread::notify_value clear_flags_after = 0);

template <class Rep, class Period>
MCPP_NODISCARD inline auto wait_notification_for(thread::notifier::index_type index,
                                                 const std::chrono::duration<Rep, Period>& rel_time,
                                                 thread::notify_value* value,
                                                 thread::notify_value clear_flags_before = 0,
                                                 thread::notify_value clear_flags_after = 0)
{
    // workaround to prevent this function calling itself
    const auto ticks_wait_notification_for =
        static_cast<bool (*)(thread::notifier::index_type, const tick_timer::duration&,
                             thread::notify_value*, thread::notify_value, thread::notify_value)>(
            &wait_notification_for);
    return ticks_wait_notification_for(index, detail::to_tick_duration(rel_time), value,
                                       clear_flags_before, clear_flags_after);
}

template <class Clock, class Duration>
MCPP_NODISCARD inline auto
wait_notification_until(thread::notifier::index_type index,
                        const std::chrono::time_point<Clock, Duration>& abs_time,
                        thread::notify_value* value, thread::notify_value clear_flags_before = 0,
                        thread::notify_value clear_flags_after = 0)
{
    return wait_notification_for(index, duration_until(abs_time), value, clear_flags_before,
                                 clear_flags_after);
}

inline void wait_notification(thread::notifier::index_type index, thread::notify_value* value,
                              thread::notify_value clear_flags_before = 0,
                              thread::notify_value clear_flags_after = 0)
{
    (void)wait_notification_for(index, forever, value, clear_flags_before, clear_flags_after);
}

/// @brief  Wait for a notifier to signal the current thread.
/// @param  index: notification selector index
/// @param  rel_time: maximum duration to wait for the notification
/// @return true if a notification was received, false if timed out
MCPP_NODISCARD inline bool wait_signal_for(thread::notifier::index_type index,
                                           const tick_timer::duration& rel_time)
{
    return wait_notification_for(index, rel_time, nullptr);
}

template <class Rep, class Period>
MCPP_NODISCARD inline auto wait_signal_for(thread::notifier::index_type index,
                                           const std::chrono::duration<Rep, Period>& rel_time)
{
    // workaround to prevent this function calling itself
    const auto ticks_wait_signal_for =
        static_cast<bool (*)(thread::notifier::index_type, const tick_timer::duration&)>(
            &wait_signal_for);
    return ticks_wait_signal_for(index, detail::to_tick_duration(rel_time));
}

template <class Clock, class Duration>
MCPP_NODISCARD inline auto
wait_signal_until(thread::notifier::index_type index,
                  const std::chrono::time_point<Clock, Duration>& abs_time)
{
    return wait_signal_for(index, duration_until(abs_time));
}

inline void wait_signal(thread::notifier::index_type index)
{
    (void)wait_signal_for(index, forever);
}

MCPP_NODISCARD notify_value try_acquire_notification_for(thread::notifier::index_type index,
                                                         const tick_timer::duration& rel_time,
                                                         bool acquire_single = false);

template <class Rep, class Period>
MCPP_NODISCARD inline auto
try_acquire_notification_for(thread::notifier::index_type index,
                             const std::chrono::duration<Rep, Period>& rel_time,
                             bool acquire_single = false)
{
    // workaround to prevent this function calling itself
    const auto ticks_try_acquire_notification_for =
        static_cast<notify_value (*)(thread::notifier::index_type, const tick_timer::duration&,
                                     bool)>(&try_acquire_notification_for);
    return ticks_try_acquire_notification_for(index, detail::to_tick_duration(rel_time),
                                              acquire_single);
}

template <class Clock, class Duration>
MCPP_NODISCARD inline auto
try_acquire_notification_until(thread::notifier::index_type index,
                               const std::chrono::time_point<Clock, Duration>& abs_time,
                               bool acquire_single = false)
{
    return try_acquire_notification_for(index, duration_until(abs_time), acquire_single);
}

inline notify_value acquire_notification(thread::notifier::index_type index,
                                         bool acquire_single = false)
{
    return try_acquire_notification_for(index, forever, acquire_single);
}

#endif // (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)

#endif // (configUSE_TASK_NOTIFICATIONS == 1)
} // namespace this_thread
} // namespace freertos

#endif // FREERTOS_MCPP_THREAD_HPP
