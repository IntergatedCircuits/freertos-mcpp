/* SPDX-License-Identifier: MIT */
/* Static allocation only: the library's primary profile. */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#define configSUPPORT_STATIC_ALLOCATION         1
#define configSUPPORT_DYNAMIC_ALLOCATION        0
/* src/helpers/tasks_static.c is built too, and must not clash with this */
#define configKERNEL_PROVIDED_STATIC_MEMORY     1
#define configUSE_TIMERS                        1
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             1
#define configUSE_COUNTING_SEMAPHORES           1
#define configUSE_TASK_NOTIFICATIONS            1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES   1
#define configUSE_TRACE_FACILITY                0

#include "FreeRTOSConfig_common.h"

#endif /* FREERTOS_CONFIG_H */
