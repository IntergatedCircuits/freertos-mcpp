// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_SEMAPHORE_HPP
#define FREERTOS_MCPP_SEMAPHORE_HPP

#include "freertos/queue.hpp"

namespace freertos
{
class thread;

/// @brief  An abstract base class for semaphores. Implements std::counting_semaphore API.
///         An important distinction is that this class is non-copyable and non-movable,
///         since FreeRTOS mutexes inherit from semaphores (that is, they're both null-size queues).
class semaphore : protected queue
{
  public:
    using count_type = queue::size_type;

    /// @brief  Waits indefinitely until the semaphore is available, then takes it.
    /// @remark Thread context callable
    inline void acquire() { (void)take(forever); }

    /// @brief  Tries to take the semaphore if it is available.
    /// @return true if successful, false if the semaphore is unavailable
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD inline bool try_acquire() { return take(tick_timer::duration(0)); }

    /// @brief  Tries to take the semaphore within the given time duration.
    /// @param  rel_time: duration to wait for the semaphore to become available
    /// @return true if successful, false if the semaphore is unavailable
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD inline bool try_acquire_for(const std::chrono::duration<Rep, Period>& rel_time)
    {
        return take(detail::to_tick_duration(rel_time));
    }

    /// @brief  Tries to take the semaphore until the given deadline.
    /// @param  abs_time: deadline to wait until the semaphore becomes available
    /// @return true if successful, false if the semaphore is unavailable
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD inline bool try_acquire_until(const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return try_acquire_for(duration_until(abs_time));
    }

    /// @brief  Makes the semaphore available a given number of times.
    /// @param  update: the number of available signals to send
    /// @return true if all signals were sent, false if the count reached its maximum
    /// @remark Thread and ISR context callable
    inline bool release(count_type update = 1) { return give(update); }

    /// @brief  Function to observe the semaphore's current acquirable count.
    /// @return The semaphore's acquirable count
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD inline count_type get_count() const { return queue::size(); }

  protected:
    // actual FreeRTOS operations
    bool take(tick_timer::duration timeout);
    bool give(count_type update);

    // empty constructor is used by mutexes, since the underlying API create calls differ
    semaphore() {}

#if (INCLUDE_xSemaphoreGetMutexHolder == 1)
    // only for mutexes
    thread* get_mutex_holder() const;
#endif

#if (configUSE_COUNTING_SEMAPHORES == 1)

    // used to create counting_semaphore
    semaphore(count_type max, count_type desired);

#endif // (configUSE_COUNTING_SEMAPHORES == 1)
};

#if (configUSE_COUNTING_SEMAPHORES == 1)

/// @brief  Counting semaphore class.
template <const semaphore::count_type MAX_VALUE = 1>
class counting_semaphore : public semaphore
{
  public:
    /// @brief  Maximum value of the internal counter.
    MCPP_NODISCARD static constexpr count_type max() { return MAX_VALUE; }

    /// @brief  Constructs a counting semaphore statically.
    counting_semaphore(count_type desired = 0) : semaphore(MAX_VALUE, desired) {}
};

#endif // (configUSE_COUNTING_SEMAPHORES == 1)

/// @brief  Binary semaphore class.
// using binary_semaphore = std::counting_semaphore<1>;
class binary_semaphore : public semaphore
{
  public:
    /// @brief  Maximum value of the internal counter.
    MCPP_NODISCARD static constexpr count_type max() { return 1; }

    /// @brief  Constructs a binary semaphore statically.
    binary_semaphore(count_type desired = 0);
};
} // namespace freertos

#endif // FREERTOS_MCPP_SEMAPHORE_HPP
