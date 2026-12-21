// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_SCHEDULER_HPP
#define FREERTOS_MCPP_SCHEDULER_HPP

#include "freertos/stdlib.hpp"
#include "freertos/thread.hpp"

namespace freertos
{
/// @brief  Static class that allows FreeRTOS scheduler control.
class scheduler final
{
  public:
    /// @brief  Possible operating states of the scheduler.
    enum class state : ::BaseType_t
    {
        suspended = 0,
        uninitialized = 1,
        running = 2
    };

    /// @brief  Starts the scheduler. Doesn't return while the scheduler runs.
    /// @note   Returns only in two cases:
    ///         - the idle or timer service task couldn't be created
    ///           (the kernel asserts on this when configASSERT is defined)
    ///         - a thread called vTaskEndScheduler(), which simulator ports such as
    ///           POSIX support. The application must then delete the threads that are left.
    ///         Code that needs a non-returning call wraps it: `scheduler::start(); for (;;) {}`
    /// @remark Thread context callable
    static void start();

    /// @brief  Reads the current state of the scheduler.
    /// @return The current state of the scheduler
    /// @remark Thread context callable
    MCPP_NODISCARD static state get_state();

    /// @brief  Reads the total number of existing threads.
    /// @return The number of threads
    /// @remark Thread context callable
    MCPP_NODISCARD static size_t get_threads_count();

    /// @brief  @ref Lockable critical section that manipulates the scheduler's state.
    class critical_section final
    {
      public:
        /// @brief  Suspends the scheduler, allowing the caller thread to operate without
        ///         the possibility of context switches. Blocking operations are forbidden
        ///         while the scheduler is suspended.
        /// @remark Thread context callable
        void lock();

        /// @brief  Resumes the scheduler, allowing thread context switches.
        /// @remark Thread context callable
        void unlock();

        constexpr critical_section() {}
    };

  private:
    scheduler();
};

} // namespace freertos

#endif // FREERTOS_MCPP_SCHEDULER_HPP
