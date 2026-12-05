// SPDX-License-Identifier: MIT
#include "freertos/mutex.hpp"
#include "freertos/cpu.hpp"
#include "freertos/thread.hpp"
#if ESP_PLATFORM
#include <freertos/semphr.h>
#else
#include <semphr.h>
#endif

namespace freertos
{
#if (configUSE_MUTEXES == 1)

void mutex::unlock()
{
    configASSERT(!this_cpu::is_in_isr());

#if (INCLUDE_xSemaphoreGetMutexHolder == 1)
    // the same thread must unlock the mutex that has locked it
    // (the kernel's priority disinheritance also checks this)
    configASSERT(get_locking_thread() == thread::get_current());
#endif

    semaphore::release();
}

mutex::mutex()
{
    // construction not allowed in ISR
    configASSERT(!this_cpu::is_in_isr());

    auto created = xSemaphoreCreateMutexStatic(this);
    configASSERT(created != nullptr);
    (void)created;
}

#if (configUSE_RECURSIVE_MUTEXES == 1)

void recursive_mutex::unlock()
{
    configASSERT(!this_cpu::is_in_isr());

#if (INCLUDE_xSemaphoreGetMutexHolder == 1)
    // the same thread must unlock the mutex that has locked it
    // (the kernel's priority disinheritance also checks this)
    configASSERT(get_locking_thread() == thread::get_current());
#endif

    xSemaphoreGiveRecursive(handle());
}

bool recursive_mutex::recursive_take(tick_timer::duration timeout)
{
    configASSERT(!this_cpu::is_in_isr());

    return xSemaphoreTakeRecursive(handle(), to_ticks(timeout));
}

recursive_mutex::recursive_mutex()
{
    // construction not allowed in ISR
    configASSERT(!this_cpu::is_in_isr());

    auto created = xSemaphoreCreateRecursiveMutexStatic(this);
    configASSERT(created != nullptr);
    (void)created;
}

#endif // (configUSE_RECURSIVE_MUTEXES == 1)

#endif // (configUSE_MUTEXES == 1)
} // namespace freertos
