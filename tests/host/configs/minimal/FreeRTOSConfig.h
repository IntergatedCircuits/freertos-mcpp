/* SPDX-License-Identifier: MIT */
/* Optional features disabled, to check the library's #if guards. */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#define configSUPPORT_STATIC_ALLOCATION         1
#define configSUPPORT_DYNAMIC_ALLOCATION        0
#define configKERNEL_PROVIDED_STATIC_MEMORY     1
#define configUSE_TIMERS                        0
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             0
#define configUSE_COUNTING_SEMAPHORES           0
#define configUSE_TASK_NOTIFICATIONS            1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES   1
#define configUSE_TRACE_FACILITY                0
#define INCLUDE_xSemaphoreGetMutexHolder        0
/* no configASSERT: the library must build without it */
#define TEST_CONFIG_NO_ASSERT                   1

#include "FreeRTOSConfig_common.h"

#endif /* FREERTOS_CONFIG_H */
