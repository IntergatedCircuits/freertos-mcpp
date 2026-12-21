// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_CONDITION_VARIABLE_HPP
#define FREERTOS_MCPP_CONDITION_VARIABLE_HPP

#include "freertos/cpu.hpp"
#include "freertos/mutex.hpp"
#include "freertos/semaphore.hpp"

namespace freertos
{
/// @brief  This object allows thread(s) to wait on a condition
///         until they are notified of its change. Matches the std::condition_variable_any API.
class condition_variable_any final
{
  public:
    // kernel objects are neither copyable nor movable
    condition_variable_any(const condition_variable_any&) = delete;
    condition_variable_any& operator=(const condition_variable_any&) = delete;
    condition_variable_any(condition_variable_any&&) = delete;
    condition_variable_any& operator=(condition_variable_any&&) = delete;

    /// @brief  Constructs a condition_variable statically.
    /// @remark Thread context callable
    condition_variable_any();

    /// @brief  The destructor may only be called once no threads are waiting.
    /// @remark Thread context callable
    ~condition_variable_any();

    /// @brief  Unblocks the highest priority waiting thread (if any thread is waiting);
    ///         the longest waiting one among threads of equal priority.
    /// @remark Thread and ISR context callable
    void notify_one();

    /// @brief  Unblocks all threads that are waiting at the time of the call.
    /// @remark Thread and ISR context callable
    void notify_all();

    /// @brief  Atomically unlocks @ref lock, and blocks the thread until a notification is
    /// received.
    ///         When unblocked, the @ref lock is reacquired again.
    /// @param  lock: the mutex to unlock while waiting on the condition_variable
    /// @remark Thread context callable
    template <class Lock>
    void wait(Lock& lock)
    {
        (void)wait_for(lock, forever);
    }

    /// @brief  Atomically unlocks @ref lock, and blocks the thread
    ///         until the predicate is true after a notification is received.
    ///         When unblocked, the @ref lock is reacquired again.
    /// @param  lock: the mutex to unlock while waiting on the condition_variable
    /// @param  pred: the condition to wait on
    /// @remark Thread context callable
    template <class Lock, class Predicate>
    void wait(Lock& lock, Predicate pred)
    {
        while (!pred())
        {
            wait(lock);
        }
    }

    /// @brief  Atomically unlocks @ref lock, and blocks the thread
    ///         until a notification is received or until times out.
    ///         When unblocked, the @ref lock is reacquired again.
    /// @param  lock: the mutex to unlock while waiting on the condition_variable
    /// @param  rel_time: duration to wait for the notification
    /// @return timeout if timed out without any notification, or no_timeout otherwise
    /// @remark Thread context callable
    template <class Lock, class Rep, class Period>
    cv_status wait_for(Lock& lock, const std::chrono::duration<Rep, Period>& rel_time)
    {
        waiter w;
        enqueue(w);

        lock.unlock();

        const bool notified = block(w, detail::to_tick_duration(rel_time));

        lock.lock();

        return notified ? cv_status::no_timeout : cv_status::timeout;
    }

    /// @brief  Atomically unlocks @ref lock, and blocks the thread
    ///         until a notification is received or until times out.
    ///         When unblocked, the @ref lock is reacquired again.
    /// @param  lock: the mutex to unlock while waiting on the condition_variable
    /// @param  abs_time: deadline to wait for the notification
    /// @return timeout if timed out without any notification, or no_timeout otherwise
    /// @remark Thread context callable
    template <class Lock, class Clock, class Duration>
    cv_status wait_until(Lock& lock, const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return wait_for(lock, duration_until(abs_time));
    }

    /// @brief  Atomically unlocks @ref lock, and blocks the thread
    ///         until the predicate is true after a notification is received,
    ///         or until times out. When unblocked, the @ref lock is reacquired again.
    /// @param  lock: the mutex to unlock while waiting on the condition_variable
    /// @param  abs_time: deadline to wait for the notification
    /// @param  pred: the condition to wait on
    /// @return false if the predicate still evaluates to false after the timeout expired,
    ///         otherwise true.
    /// @remark Thread context callable
    template <class Lock, class Clock, class Duration, class Pred>
    bool wait_until(Lock& lock, const std::chrono::time_point<Clock, Duration>& abs_time, Pred pred)
    {
        while (!pred())
        {
            if (wait_until(lock, abs_time) == cv_status::timeout)
            {
                return pred();
            }
        }
        return true;
    }

    /// @brief  Atomically unlocks @ref lock, and blocks the thread
    ///         until the predicate is true after a notification is received,
    ///         or until times out. When unblocked, the @ref lock is reacquired again.
    /// @param  lock: the mutex to unlock while waiting on the condition_variable
    /// @param  rel_time: duration to wait for the notification
    /// @param  pred: the condition to wait on
    /// @return false if the predicate still evaluates to false after the timeout expired,
    ///         otherwise true.
    /// @remark Thread context callable
    template <class Lock, class Rep, class Period, class Pred>
    bool wait_for(Lock& lock, const std::chrono::duration<Rep, Period>& rel_time, Pred pred)
    {
        if (detail::to_tick_duration(rel_time) == forever)
        {
            // the deadline can't be represented
            wait(lock, std::move(pred));
            return true;
        }
        return wait_until(lock, tick_timer::now() + rel_time, std::move(pred));
    }

  private:
    /// @brief  A thread waiting on the condition variable, allocated on its stack.
    struct waiter
    {
        waiter* next = nullptr;
        ::UBaseType_t priority = 0;
        bool notified = false;
        binary_semaphore signal{};
    };

    cpu::critical_section lock_{};
    waiter* head_ = nullptr;

    void enqueue(waiter& w);
    bool block(waiter& w, tick_timer::duration rel_time);
    waiter* dequeue_locked();
};
} // namespace freertos

#endif // FREERTOS_MCPP_CONDITION_VARIABLE_HPP
