// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_CPU_HPP
#define FREERTOS_MCPP_CPU_HPP

#include "freertos/stdlib.hpp"
#include "freertos/tick_timer.hpp"

namespace freertos
{
class cpu
{
  public:
    /// @brief  A @ref BasicLockable class that prevents task and interrupt
    ///         context switches while locked.
    class critical_section final
    {
      public:
        /// @brief  Locks the CPU, preventing thread and interrupt switches.
        void lock();

        /// @brief  Unlocks the CPU, allowing other interrupts and threads
        ///         to preempt the current execution context.
        void unlock();

        constexpr critical_section() {}

      private:
#if ESP_PLATFORM
        // excludes the other core(s) too, and counts nesting by itself
        spinlock_t lock_ = portMUX_INITIALIZER_UNLOCKED;
#else
        // the interrupt mask to restore when the outermost ISR lock is released
        std::uintptr_t restore_{};
        // the ISR lock nesting depth, as interrupt masking doesn't nest by itself
        std::uintptr_t isr_depth_{};
#endif
    };
};

namespace this_cpu
{
/// @brief  Determines if the current execution context is inside
///         an interrupt service routine.
/// @note   The underlying port function (@ref xPortIsInsideInterrupt)
///         is only available for a subset of ports
///         but it could be extended to many targets
///         e.g. by checking if the current task's stack is being used
/// @return true if the current execution context is ISR, false otherwise
MCPP_NODISCARD bool is_in_isr();

} // namespace this_cpu
} // namespace freertos

#endif // FREERTOS_MCPP_CPU_HPP
