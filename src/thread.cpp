// SPDX-License-Identifier: MIT
#include "freertos/thread.hpp"
#include "freertos/cpu.hpp"
#include "freertos/scheduler.hpp"
#include "freertos/semaphore.hpp"
#if ESP_PLATFORM
#include <freertos/task.h>
#else
#include <task.h>
#endif

/// @brief  The thread's execution enters this function when the thread function returns.
extern "C" void vTaskExitHandler(void)
{
    freertos::this_thread::terminate();
}

#ifdef configTASK_RETURN_ADDRESS
/// @brief  The ports' default return address, which the MCUXpresso SDK's generated
///         FreeRTOSConfig_Gen.h names explicitly. Threads must not return then,
///         as if configTASK_RETURN_ADDRESS wasn't defined. Only compared at compile time,
///         never referenced (it's static in the port).
extern "C" void prvTaskExitError(void);

namespace
{
constexpr bool same_function(void (*a)(void), void (*b)(void))
{
    return a == b;
}
} // namespace
static_assert(same_function(&configTASK_RETURN_ADDRESS, &vTaskExitHandler) ||
                  same_function(&configTASK_RETURN_ADDRESS, &prvTaskExitError),
              "Ensure that FreeRTOSConfig.h contains: "
              "#define configTASK_RETURN_ADDRESS vTaskExitHandler");
#endif

namespace freertos
{
#ifdef configTHREAD_EXIT_CONDITION_INDEX

#if (configNUM_THREAD_LOCAL_STORAGE_POINTERS <= configTHREAD_EXIT_CONDITION_INDEX)
#error "Thread exit condition storage must be allowed."
#endif

namespace
{
/// @brief  Serializes joining with exiting, on every core.
cpu::critical_section exit_lock;

/// @brief  The exit condition value that marks a thread that has finished.
binary_semaphore* exited_marker()
{
    return reinterpret_cast<binary_semaphore*>(&exit_lock);
}
} // namespace

#endif // configTHREAD_EXIT_CONDITION_INDEX

namespace
{
/// @brief  Who owns a thread's memory, as far as the library can tell.
enum class allocation
{
    static_tcb,  ///< the thread object, i.e. a static_thread
    dynamic_tcb, ///< the kernel, i.e. a dynamic_thread
    unknown,     ///< dynamic allocation is enabled, and the kernel can't tell
};

allocation get_allocation(TaskHandle_t task)
{
#if (configSUPPORT_DYNAMIC_ALLOCATION == 0)
    (void)task;
    return allocation::static_tcb;
#elif (configSUPPORT_STATIC_ALLOCATION == 1) &&                                                    \
    ((tskKERNEL_VERSION_MAJOR >= 11) || defined(ESP_PLATFORM))
    // ESP-IDF's V10.5.1 kernel has it too, with the same semantics
    StackType_t* stack = nullptr;
    StaticTask_t* tcb = nullptr;
    // returns pdTRUE with a null TCB if only the stack is static
    if ((xTaskGetStaticBuffers(task, &stack, &tcb) == pdTRUE) && (tcb != nullptr))
    {
        return allocation::static_tcb;
    }
    return allocation::dynamic_tcb;
#else
    (void)task;
    return allocation::unknown;
#endif
}
} // namespace

thread::~thread()
{
    // a thread that has ended by itself is already deleted, unless the kernel could tell
    // that it's statically allocated (then it's suspended, see this_thread::terminate())
    if (eTaskGetState(handle()) == eDeleted)
    {
        return;
    }
    // before the scheduler starts, the "current" task is just the highest priority one,
    // and nothing runs
    const bool scheduler_started = xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED;

    // deleting the current task would leave it to the idle task's cleanup,
    // which would still use this object's memory after it's gone
    configASSERT(!scheduler_started || (handle() != xTaskGetCurrentTaskHandle()));

    signal_exit();

    if ((hardware_concurrency() > 1) && scheduler_started)
    {
        // the task may be running on another core: either still in its function,
        // or between signalling its exit and suspending itself in this_thread::terminate().
        // Deleting a running task also leaves it to the idle task's cleanup,
        // so wait until it's off its core.
        vTaskSuspend(handle());
        while (eTaskGetState(handle()) == eRunning)
        {
        }
    }

    // the task isn't running, so it's freed right away, without the idle task
    vTaskDelete(handle());
}

void thread::signal_exit()
{
#ifdef configTHREAD_EXIT_CONDITION_INDEX

    binary_semaphore* cond;
    {
        const lock_guard<cpu::critical_section> lock(exit_lock);

        // at task creation, this pointer is set to NULL
        cond = get_exit_condition();
        set_exit_condition(exited_marker());
    }
    if ((cond != nullptr) && (cond != exited_marker()))
    {
        // a thread is joining, signal it
        cond->release();
    }

#endif // configTHREAD_EXIT_CONDITION_INDEX
}

#ifdef configTHREAD_EXIT_CONDITION_INDEX

binary_semaphore* thread::get_exit_condition() const
{
    return reinterpret_cast<binary_semaphore*>(
        pvTaskGetThreadLocalStoragePointer(handle(), configTHREAD_EXIT_CONDITION_INDEX));
}

void thread::set_exit_condition(binary_semaphore* cond)
{
    vTaskSetThreadLocalStoragePointer(handle(), configTHREAD_EXIT_CONDITION_INDEX,
                                      reinterpret_cast<void*>(cond));
}

bool thread::joinable() const
{
    return (nullptr == get_exit_condition()) && (get_state() != state::terminated);
}

void thread::join()
{
    configASSERT(this->get_id() !=
                 freertos::this_thread::get_id()); // else resource_deadlock_would_occur

    // a dynamic_thread's memory is freed when it ends, it can't be joined
    configASSERT(get_allocation(handle()) != allocation::dynamic_tcb);

    binary_semaphore exit_signal;
    {
        const lock_guard<cpu::critical_section> lock(exit_lock);

        auto cond = get_exit_condition();
        if (cond == exited_marker())
        {
            // the thread has already finished
            return;
        }
        configASSERT(cond == nullptr); // cannot have multiple threads joining
        set_exit_condition(&exit_signal);
    }

    // wait for signal from thread exit
    exit_signal.acquire();
}

#endif // configTHREAD_EXIT_CONDITION_INDEX

void thread::suspend()
{
    configASSERT(!this_cpu::is_in_isr());
    {
        vTaskSuspend(handle());
    }
}

void thread::resume()
{
    if (!this_cpu::is_in_isr())
    {
        vTaskResume(handle());
    }
    else
    {
        BaseType_t needs_yield = xTaskResumeFromISR(handle());
        portYIELD_FROM_ISR(needs_yield);
    }
}

thread::priority thread::get_priority() const
{
    if (!this_cpu::is_in_isr())
    {
        return priority(uxTaskPriorityGet(handle()));
    }
    else
    {
        return priority(uxTaskPriorityGetFromISR(handle()));
    }
}

void thread::set_priority(priority prio)
{
    configASSERT(!this_cpu::is_in_isr());
    {
        vTaskPrioritySet(handle(), prio.value());
    }
}

thread::id thread::get_id() const
{
    // the kernel's own task number isn't readable, and uxTaskGetTaskNumber()
    // returns a value that only trace tools set
    return reinterpret_cast<id>(handle());
}

const char* thread::get_name() const
{
    return const_cast<const char*>(pcTaskGetName(handle()));
}

thread::state thread::get_state() const
{
    configASSERT(!this_cpu::is_in_isr());
    {
        state s;
        switch (eTaskGetState(handle()))
        {
        case eTaskState::eRunning:
            s = state::running;
            break;
        case eTaskState::eReady:
            s = state::ready;
            break;
        case eTaskState::eBlocked:
            s = state::blocked;
            break;
        case eTaskState::eSuspended:
#ifdef configTHREAD_EXIT_CONDITION_INDEX
            // a static_thread that has ended by itself stays suspended until its object is
            // destroyed. Before it suspends itself (after signal_exit(), or when resume()
            // made it ready again) its kernel state is reported instead: checking the
            // exit marker before the kernel state would report it as terminated right away.
            s = (get_exit_condition() == exited_marker()) ? state::terminated : state::suspended;
#else
            s = state::suspended;
#endif
            break;
        case eTaskState::eDeleted:
        case eTaskState::eInvalid:
        default:
            s = state::terminated;
            break;
        }
        return s;
    }
}

thread* thread::get_current()
{
    configASSERT(!this_cpu::is_in_isr());
    configASSERT(scheduler::get_state() != scheduler::state::uninitialized);

    return reinterpret_cast<thread*>(xTaskGetCurrentTaskHandle());
}

#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)

dynamic_thread* make_thread(thread::function func, void* param, size_t stacksize,
                            thread::priority prio, const char* name)
{
    TaskHandle_t t = nullptr;
    if (xTaskCreate(func, name, stacksize / sizeof(StackType_t), param, prio.value(), &t) != pdPASS)
    {
        return nullptr;
    }
    return reinterpret_cast<dynamic_thread*>(t);
}

#endif // (configSUPPORT_DYNAMIC_ALLOCATION == 1)

thread::thread(StackType_t* pstack, std::uint32_t stack_size, function func, void* param,
               priority prio, const char* name)
{
    auto created = xTaskCreateStatic(func, name, stack_size, param, prio.value(), pstack, this);
    configASSERT(created != nullptr);
    (void)created;
}

#if (configUSE_TASK_NOTIFICATIONS == 1)

bool thread::notifier::notify(unsigned action, notify_value value, notify_value* previous)
{
    if (!this_cpu::is_in_isr())
    {
        return xTaskNotifyAndQueryIndexed(handle(), index(), value,
                                          static_cast<eNotifyAction>(action), previous);
    }
    else
    {
        BaseType_t needs_yield = false;
        bool success = xTaskNotifyAndQueryIndexedFromISR(
            handle(), index(), value, static_cast<eNotifyAction>(action), previous, &needs_yield);
        portYIELD_FROM_ISR(needs_yield);
        return success;
    }
}

void thread::notifier::signal(notify_value* previous)
{
    notify(eNoAction, 0, previous);
}

bool thread::notifier::cancel_signal()
{
    configASSERT(!this_cpu::is_in_isr());
    return xTaskNotifyStateClearIndexed(handle(), index());
}

void thread::notifier::increment(notify_value* previous)
{
    notify(eIncrement, 0, previous);
}

void thread::notifier::set_flags(notify_value flags, notify_value* previous)
{
    notify(eSetBits, flags, previous);
}

notify_value thread::notifier::clear(notify_value flags)
{
    configASSERT(!this_cpu::is_in_isr());
    return ulTaskNotifyValueClearIndexed(handle(), index(), flags);
}

bool thread::notifier::try_set_value(notify_value new_value, notify_value* previous)
{
    return notify(eSetValueWithoutOverwrite, new_value, previous);
}

void thread::notifier::set_value(notify_value new_value, notify_value* previous)
{
    notify(eSetValueWithOverwrite, new_value, previous);
}

bool this_thread::wait_notification_for(const tick_timer::duration& rel_time,
                                        thread::notify_value* value,
                                        thread::notify_value clear_flags_before,
                                        thread::notify_value clear_flags_after)
{
    configASSERT(!this_cpu::is_in_isr());
    return xTaskNotifyWait(clear_flags_before, clear_flags_after, value, to_ticks(rel_time));
}

thread::notify_value this_thread::try_acquire_notification_for(const tick_timer::duration& rel_time,
                                                               bool acquire_single)
{
    configASSERT(!this_cpu::is_in_isr());
    return ulTaskNotifyTake(!acquire_single, to_ticks(rel_time));
}

#if (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)

bool this_thread::wait_notification_for(thread::notifier::index_type index,
                                        const tick_timer::duration& rel_time,
                                        thread::notify_value* value,
                                        thread::notify_value clear_flags_before,
                                        thread::notify_value clear_flags_after)
{
    configASSERT(!this_cpu::is_in_isr());
    return xTaskNotifyWaitIndexed(index, clear_flags_before, clear_flags_after, value,
                                  to_ticks(rel_time));
}

thread::notify_value this_thread::try_acquire_notification_for(thread::notifier::index_type index,
                                                               const tick_timer::duration& rel_time,
                                                               bool acquire_single)
{
    configASSERT(!this_cpu::is_in_isr());
    return ulTaskNotifyTakeIndexed(index, !acquire_single, to_ticks(rel_time));
}

#endif // (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)

#endif // (configUSE_TASK_NOTIFICATIONS == 1)

void this_thread::yield()
{
    configASSERT(!this_cpu::is_in_isr());
    configASSERT(scheduler::get_state() != scheduler::state::uninitialized);

    taskYIELD();
}

thread::id this_thread::get_id()
{
    return thread::get_current()->get_id();
}

void this_thread::sleep_for(tick_timer::duration rel_time)
{
    configASSERT(!this_cpu::is_in_isr());
    configASSERT(scheduler::get_state() == scheduler::state::running);

    vTaskDelay(to_ticks(rel_time));
}

[[noreturn]] void this_thread::terminate()
{
    thread* t = thread::get_current();
    t->signal_exit();

    if (get_allocation(t->handle()) == allocation::static_tcb)
    {
        // the task's memory is its object's: leave the task to the object's destructor,
        // which deletes it without the idle task. resume() mustn't restart it.
        for (;;)
        {
            vTaskSuspend(nullptr);
        }
    }

    // the idle task frees a dynamic thread's memory
    vTaskDelete(nullptr);
    __builtin_unreachable();
}

} // namespace freertos
