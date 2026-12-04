/* SPDX-License-Identifier: MIT */
/* Every optional feature the library supports with #if enabled. */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#define configSUPPORT_STATIC_ALLOCATION         1
#define configSUPPORT_DYNAMIC_ALLOCATION        1
/* the application memory callbacks come from src/helpers/tasks_static.c */
#define configKERNEL_PROVIDED_STATIC_MEMORY     0
#define configUSE_TIMERS                        1
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             1
#define configUSE_COUNTING_SEMAPHORES           1
#define configUSE_TASK_NOTIFICATIONS            1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES   3
#define configUSE_TRACE_FACILITY                1

/* thread termination by returning, and thread::join() */
#ifdef __cplusplus
extern "C"
#endif
void vTaskExitHandler(void);
#define configTASK_RETURN_ADDRESS               vTaskExitHandler
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS 1
#define configTHREAD_EXIT_CONDITION_INDEX       0

#include "FreeRTOSConfig_common.h"

#endif /* FREERTOS_CONFIG_H */
