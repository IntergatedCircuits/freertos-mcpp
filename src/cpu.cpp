// SPDX-License-Identifier: MIT
#include "freertos/cpu.hpp"
#if ESP_PLATFORM
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#else
#include <FreeRTOS.h>
#include <task.h>
#endif

namespace freertos
{
#if ESP_PLATFORM

void cpu::critical_section::lock()
{
    // works in both thread and ISR context, and nests
    portENTER_CRITICAL_SAFE(&lock_);
}

void cpu::critical_section::unlock()
{
    portEXIT_CRITICAL_SAFE(&lock_);
}

#else

void cpu::critical_section::lock()
{
    if (!this_cpu::is_in_isr())
    {
        // nesting is counted by the kernel
        taskENTER_CRITICAL();
    }
    else
    {
        const auto restore = std::uintptr_t(taskENTER_CRITICAL_FROM_ISR());
        // interrupts are masked from here, so the members can't be accessed concurrently
        if (isr_depth_++ == 0)
        {
            restore_ = restore;
        }
    }
}

void cpu::critical_section::unlock()
{
    if (!this_cpu::is_in_isr())
    {
        taskEXIT_CRITICAL();
    }
    else
    {
        configASSERT(isr_depth_ > 0);
        if (--isr_depth_ == 0)
        {
            taskEXIT_CRITICAL_FROM_ISR(restore_);
        }
    }
}

#endif // ESP_PLATFORM

bool this_cpu::is_in_isr()
{
#if ESP_PLATFORM
    return xPortInIsrContext();
#else
    return xPortIsInsideInterrupt();
#endif
}

} // namespace freertos
