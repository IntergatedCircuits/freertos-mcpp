// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_MUTEX_HPP
#define FREERTOS_MCPP_MUTEX_HPP

#include "freertos/semaphore.hpp"
#include "freertos/stdlib.hpp"

namespace freertos
{
#if (configUSE_MUTEXES == 1)

/// @brief  A class implementing std::mutex and std::timed_mutex API.
class mutex : protected semaphore
{
  public:
    /// @brief  Locks the mutex, blocks until the mutex is lockable.
    /// @remark Thread context callable
    inline void lock() { semaphore::acquire(); }

    /// @brief  Attempts to lock the mutex.
    /// @return true if the mutex got locked, false if it's already locked
    /// @remark Thread context callable
    MCPP_NODISCARD inline bool try_lock() { return semaphore::try_acquire(); }

    /// @brief  Unlocks the mutex.
    /// @remark Thread context callable
    void unlock();

    /// @brief  Tries to lock the mutex within the given time duration.
    /// @param  rel_time: duration to wait for the mutex to become unlocked
    /// @return true if successful, false if the mutex is locked
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD inline bool try_lock_for(const std::chrono::duration<Rep, Period>& rel_time)
    {
        return semaphore::try_acquire_for(rel_time);
    }

    /// @brief  Tries to lock the mutex until the given deadline.
    /// @param  abs_time: deadline to wait until the mutex becomes unlocked
    /// @return true if successful, false if the mutex is locked
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD inline bool try_lock_until(const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return semaphore::try_acquire_until(abs_time);
    }

#if (INCLUDE_xSemaphoreGetMutexHolder == 1)
    /// @brief  Function to observe the mutex's current locking thread.
    /// @return The mutex's current holder thread, or nullptr if the mutex is unlocked
    /// @remark Thread and ISR context callable
    /// @note   Needs @c INCLUDE_xSemaphoreGetMutexHolder
    MCPP_NODISCARD inline thread* get_locking_thread() const { return semaphore::get_mutex_holder(); }
#endif

    /// @brief  Constructs a mutex statically.
    mutex();
};

/// @brief  A type alias since @ref mutex already implements std::timed_mutex API.
using timed_mutex = mutex;

#if (configUSE_RECURSIVE_MUTEXES == 1)

/// @brief  A class implementing std::recursive_mutex and std::recursive_timed_mutex API.
class recursive_mutex : protected semaphore
{
  public:
    /// @brief  Locks the mutex if the current thread isn't locking it already,
    ///         blocks until the mutex is lockable.
    /// @remark Thread context callable
    inline void lock() { (void)recursive_take(forever); }

    /// @brief  Attempts to lock the mutex if the current thread isn't locking it already.
    /// @return true if the mutex got locked, false if it's already locked by another thread
    /// @remark Thread context callable
    MCPP_NODISCARD inline bool try_lock() { return recursive_take(tick_timer::duration(0)); }

    /// @brief  Reduces the thread's lock count and unlocks the mutex when the lock count reaches
    /// zero.
    /// @remark Thread context callable
    void unlock();

    /// @brief  Tries to lock the mutex within the given time duration.
    /// @param  rel_time: duration to wait for the mutex to become unlocked
    /// @return true if successful, false if the mutex is locked
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD inline bool try_lock_for(const std::chrono::duration<Rep, Period>& rel_time)
    {
        return recursive_take(detail::to_tick_duration(rel_time));
    }

    /// @brief  Tries to lock the mutex until the given deadline.
    /// @param  abs_time: deadline to wait until the mutex becomes unlocked
    /// @return true if successful, false if the mutex is locked
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD inline bool try_lock_until(const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return try_lock_for(duration_until(abs_time));
    }

#if (INCLUDE_xSemaphoreGetMutexHolder == 1)
    /// @brief  Function to observe the mutex's current locking thread.
    /// @return The mutex's current holder thread, or nullptr if the mutex is unlocked
    /// @remark Thread and ISR context callable
    /// @note   Needs @c INCLUDE_xSemaphoreGetMutexHolder
    MCPP_NODISCARD inline thread* get_locking_thread() const { return semaphore::get_mutex_holder(); }
#endif

    /// @brief  Constructs a recursive mutex statically.
    recursive_mutex();

  private:
    bool recursive_take(tick_timer::duration timeout);
};

/// @brief  A type alias since @ref recursive_mutex already implements std::recursive_timed_mutex
/// API.
using recursive_timed_mutex = recursive_mutex;

#endif // (configUSE_RECURSIVE_MUTEXES == 1)

#endif // (configUSE_MUTEXES == 1)
} // namespace freertos

#endif // FREERTOS_MCPP_MUTEX_HPP
