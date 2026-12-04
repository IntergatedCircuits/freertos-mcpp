// SPDX-License-Identifier: MIT
#include "freertos/condition_variable.hpp"
#include "freertos/cpu.hpp"
#if ESP_PLATFORM
#include <freertos/task.h>
#else
#include <task.h>
#endif

namespace freertos
{

condition_variable_any::condition_variable_any()
{
    // construction not allowed in ISR
    configASSERT(!this_cpu::is_in_isr());
}

condition_variable_any::~condition_variable_any()
{
    configASSERT(head_ == nullptr);
}

void condition_variable_any::enqueue(waiter& w)
{
    configASSERT(!this_cpu::is_in_isr());
    w.priority = uxTaskPriorityGet(nullptr);

    lock_guard<cpu::critical_section> lock(lock_);

    // keep the list ordered by priority, and by arrival within the same priority
    waiter** link = &head_;
    while ((*link != nullptr) && ((*link)->priority >= w.priority))
    {
        link = &(*link)->next;
    }
    w.next = *link;
    *link = &w;
}

condition_variable_any::waiter* condition_variable_any::dequeue_locked()
{
    waiter* w = head_;
    if (w != nullptr)
    {
        head_ = w->next;
        w->next = nullptr;
        w->notified = true;
    }
    return w;
}

bool condition_variable_any::block(waiter& w, tick_timer::duration rel_time)
{
    if (w.signal.try_acquire_for(rel_time))
    {
        return true;
    }

    bool notified;
    {
        lock_guard<cpu::critical_section> lock(lock_);
        notified = w.notified;
        if (!notified)
        {
            // timed out: leave the list
            waiter** link = &head_;
            while (*link != &w)
            {
                link = &(*link)->next;
            }
            *link = w.next;
        }
    }
    if (notified)
    {
        // a notifier has taken this waiter off the list, but hasn't signalled it yet:
        // wait for that, so the semaphore isn't destroyed under it
        w.signal.acquire();
    }
    return notified;
}

void condition_variable_any::notify_one()
{
    waiter* w;
    {
        lock_guard<cpu::critical_section> lock(lock_);
        w = dequeue_locked();
    }
    if (w != nullptr)
    {
        w->signal.release();
    }
}

void condition_variable_any::notify_all()
{
    waiter* list;
    {
        // detach the current waiters, so threads that start waiting later aren't woken
        lock_guard<cpu::critical_section> lock(lock_);
        list = head_;
        head_ = nullptr;
        for (waiter* w = list; w != nullptr; w = w->next)
        {
            w->notified = true;
        }
    }
    while (list != nullptr)
    {
        // read the link first: once signalled, the waiter may return and free its node
        waiter* next = list->next;
        list->signal.release();
        list = next;
    }
}
} // namespace freertos
