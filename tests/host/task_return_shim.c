/* SPDX-License-Identifier: MIT */
/* The POSIX port ignores configTASK_RETURN_ADDRESS: a task function that returns
 * asserts in the port. The runtime tests link with --wrap=pxPortInitialiseStack,
 * so that every task starts in a trampoline that calls configTASK_RETURN_ADDRESS
 * when the task function returns, as the ports for real hardware do.
 * (A separate file from port_shim.c: the build checks don't link with --wrap.) */
#include "FreeRTOS.h"

#if (portHAS_STACK_OVERFLOW_CHECKING != 1) || (portSTACK_GROWTH >= 0)
#error "written for the POSIX port's pxPortInitialiseStack()"
#endif

typedef struct
{
    TaskFunction_t code;
    void* params;
} task_start_t;

StackType_t* __real_pxPortInitialiseStack(StackType_t* pxTopOfStack, StackType_t* pxEndOfStack,
                                          TaskFunction_t pxCode, void* pvParameters);
StackType_t* __wrap_pxPortInitialiseStack(StackType_t* pxTopOfStack, StackType_t* pxEndOfStack,
                                          TaskFunction_t pxCode, void* pvParameters);

static void task_trampoline(void* arg)
{
    const task_start_t* start = (const task_start_t*)arg;
    start->code(start->params);
#ifdef configTASK_RETURN_ADDRESS
    configTASK_RETURN_ADDRESS();
#endif
    /* without it, the port asserts, as it does unwrapped */
}

StackType_t* __wrap_pxPortInitialiseStack(StackType_t* pxTopOfStack, StackType_t* pxEndOfStack,
                                          TaskFunction_t pxCode, void* pvParameters)
{
    /* The POSIX port runs each task on its own pthread stack, and only keeps its thread data
     * at the top of this one. The start record goes above that, so it lives as long as the
     * task, and needs no other storage. */
    task_start_t* start = (task_start_t*)(pxTopOfStack + 1) - 1;
    start->code = pxCode;
    start->params = pvParameters;

    return __real_pxPortInitialiseStack((StackType_t*)start - 1, pxEndOfStack, &task_trampoline,
                                        start);
}
