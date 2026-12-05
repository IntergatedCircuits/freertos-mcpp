// SPDX-License-Identifier: MIT
#include "freertos/event_group.hpp"
#include "freertos/cpu.hpp"
#if ESP_PLATFORM
#include <freertos/event_groups.h>
#include <freertos/task.h>
#else
#include <event_groups.h>
#include <task.h>
#endif

namespace freertos
{

event_group::event_group()
{
    configASSERT(!this_cpu::is_in_isr());
    auto created = xEventGroupCreateStatic(this);
    configASSERT(created != nullptr);
    (void)created;
}

event_group::~event_group()
{
    configASSERT(!this_cpu::is_in_isr());
    vEventGroupDelete(handle());
}

events event_group::get() const
{
    if (!this_cpu::is_in_isr())
    {
        return events(xEventGroupGetBits(handle()));
    }
    else
    {
        return events(xEventGroupGetBitsFromISR(handle()));
    }
}

bool event_group::set(events flags)
{
    if (!this_cpu::is_in_isr())
    {
        (void)xEventGroupSetBits(handle(), flags.value());
        return true;
    }
    else
    {
#if (configUSE_TIMERS == 1)

        // deferred to the timer service thread, fails if its queue is full
        BaseType_t needs_yield = false;
        bool success = xEventGroupSetBitsFromISR(handle(), flags.value(), &needs_yield);
        portYIELD_FROM_ISR(needs_yield);
        return success;

#else

        // ISR use requires the timer service thread (configUSE_TIMERS)
        configASSERT(false);
        return false;

#endif // (configUSE_TIMERS == 1)
    }
}

bool event_group::clear(events flags)
{
    if (!this_cpu::is_in_isr())
    {
        (void)xEventGroupClearBits(handle(), flags.value());
        return true;
    }
    else
    {
#if (configUSE_TIMERS == 1)

        // deferred to the timer service thread, fails if its queue is full
        return xEventGroupClearBitsFromISR(handle(), flags.value());

#else

        // ISR use requires the timer service thread (configUSE_TIMERS)
        configASSERT(false);
        return false;

#endif // (configUSE_TIMERS == 1)
    }
}

events event_group::wait(events flags, const tick_timer::duration& rel_time, bool exclusive,
                         bool match_all)
{
    configASSERT(!this_cpu::is_in_isr());
    const events setflags{
        xEventGroupWaitBits(handle(), flags.value(), exclusive, match_all, to_ticks(rel_time))};
    // only return the flags that are relevant to the wait operation
    const events matched = flags & setflags;
    // on timeout, the currently set flags are returned, which may be a partial match
    if (match_all && (matched != flags))
    {
        return events::timeout();
    }
    return matched;
}
} // namespace freertos
