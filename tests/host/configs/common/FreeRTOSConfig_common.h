/* SPDX-License-Identifier: MIT */
/* Settings shared by every host test configuration (FreeRTOS POSIX port).
 * Each variant's FreeRTOSConfig.h sets its feature flags, then includes this file. */
#ifndef FREERTOS_CONFIG_COMMON_H
#define FREERTOS_CONFIG_COMMON_H

#ifdef __cplusplus
extern "C" {
#endif
/* Reports a failed configASSERT and terminates the test run (tests/host/port_shim.c). */
void test_config_assert(const char* file, int line);
/* The POSIX port doesn't provide this, tests/host/port_shim.c does.
 * The return type is the port's BaseType_t, which isn't defined yet at this point. */
long xPortIsInsideInterrupt(void);
#ifdef __cplusplus
}
#endif
#ifndef TEST_CONFIG_NO_ASSERT
#define configASSERT(x)                                                                            \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            test_config_assert(__FILE__, __LINE__);                                                \
        }                                                                                          \
    } while (0)
#endif

#define configUSE_PREEMPTION                    1
#define configUSE_TIME_SLICING                  1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configUSE_TICKLESS_IDLE                 0
#define configCPU_CLOCK_HZ                      1000000UL
#define configTICK_RATE_HZ                      1000
/* the POSIX port always uses unsigned long ticks: 64 bits on a 64-bit host */
#define configTICK_TYPE_WIDTH_IN_BITS           TICK_TYPE_WIDTH_64_BITS
/* start a minute before the tick counter wraps, so deadlines that wrap get tested */
#define TEST_TICKS_BEFORE_WRAP                  (60 * configTICK_RATE_HZ)
#define configINITIAL_TICK_COUNT                ((TickType_t)0 - (TickType_t)TEST_TICKS_BEFORE_WRAP)
#define configMAX_PRIORITIES                    8
/* in words; the POSIX port runs each task on its own pthread stack,
 * and only keeps its thread data at the top of this one */
#define configMINIMAL_STACK_SIZE                1024
#define configMAX_TASK_NAME_LEN                 16
#define configIDLE_SHOULD_YIELD                 1
#define configQUEUE_REGISTRY_SIZE               0
#define configENABLE_BACKWARD_COMPATIBILITY     0
#define configUSE_NEWLIB_REENTRANT              0
#define configUSE_EVENT_GROUPS                  1
#define configUSE_STREAM_BUFFERS                1
#define configUSE_QUEUE_SETS                    0
#define configUSE_CO_ROUTINES                   0
#define configUSE_APPLICATION_TASK_TAG          0

#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configUSE_MALLOC_FAILED_HOOK            0
#define configUSE_DAEMON_TASK_STARTUP_HOOK      0
#define configCHECK_FOR_STACK_OVERFLOW          0
#define configGENERATE_RUN_TIME_STATS           0
#define configUSE_STATS_FORMATTING_FUNCTIONS    0

#define configKERNEL_INTERRUPT_PRIORITY         0
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    0

#define INCLUDE_vTaskPrioritySet                1
#define INCLUDE_uxTaskPriorityGet               1
#define INCLUDE_vTaskDelete                     1
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_xTaskDelayUntil                 1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_xTaskGetSchedulerState          1
#define INCLUDE_xTaskGetCurrentTaskHandle       1
#define INCLUDE_eTaskGetState                   1
#define INCLUDE_xTaskResumeFromISR              1
#ifndef INCLUDE_xSemaphoreGetMutexHolder
#define INCLUDE_xSemaphoreGetMutexHolder        1
#endif
#define INCLUDE_xTimerPendFunctionCall          configUSE_TIMERS
#define INCLUDE_xTimerGetTimerDaemonTaskHandle  configUSE_TIMERS

#if (configUSE_TIMERS == 1)
/* below the test runner (configMAX_PRIORITIES - 3), as the daemon usually is */
#define configTIMER_TASK_PRIORITY               (configMAX_PRIORITIES - 4)
#define configTIMER_QUEUE_LENGTH                10
#define configTIMER_TASK_STACK_DEPTH            configMINIMAL_STACK_SIZE
#endif

#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)
#define configTOTAL_HEAP_SIZE                   (1024 * 1024)
#endif

#endif /* FREERTOS_CONFIG_COMMON_H */
