/*
 * freertos config for the webassembly build. mirrors targets/f7/inc/FreeRTOSConfig.h
 * so the tcb layout seen by lib/FreeRTOS-glue stays identical, minus the cortex-m bits.
 * gpl-3.0-or-later.
 */
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <errno.h>

#define configENABLE_FPU 0
#define configENABLE_MPU 0

#define configUSE_PREEMPTION             1
#define configSUPPORT_STATIC_ALLOCATION  1
#define configSUPPORT_DYNAMIC_ALLOCATION 1
#define configENABLE_HEAP_PROTECTOR      0
#define configHEAP_CLEAR_MEMORY_ON_FREE  0
#define configUSE_MALLOC_FAILED_HOOK     0
#define configUSE_IDLE_HOOK              1
#define configUSE_TICK_HOOK              0
#define configCPU_CLOCK_HZ               (64000000UL)
#define configTICK_RATE_HZ_RAW           1000
#define configTICK_RATE_HZ               ((TickType_t)configTICK_RATE_HZ_RAW)
#define configUSE_16_BIT_TICKS           0
#define configMAX_PRIORITIES             (32)
#define configMINIMAL_STACK_SIZE         ((uint16_t)128)
#define configUSE_POSIX_ERRNO            1

/* only used for reporting, real allocations come from the emscripten heap */
#define configTOTAL_HEAP_SIZE   ((size_t)(192 * 1024))
#define configMAX_TASK_NAME_LEN (32)

#define configGENERATE_RUN_TIME_STATS 1

#define configUSE_TRACE_FACILITY                1
#define configUSE_MUTEXES                       1
#define configQUEUE_REGISTRY_SIZE               0
#define configCHECK_FOR_STACK_OVERFLOW          0
#define configUSE_RECURSIVE_MUTEXES             1
#define configUSE_COUNTING_SEMAPHORES           1
#define configENABLE_BACKWARD_COMPATIBILITY     0
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configUSE_TICKLESS_IDLE                 0
#define configRECORD_STACK_HIGH_ADDRESS         1
#define configUSE_NEWLIB_REENTRANT              0

#define configMESSAGE_BUFFER_LENGTH_TYPE        size_t
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS 1

#define configUSE_CO_ROUTINES 0

#define configUSE_TIMERS              1
#define configTIMER_TASK_PRIORITY     (2)
#define configTIMER_QUEUE_LENGTH      32
#define configTIMER_TASK_STACK_DEPTH  256
#define configTIMER_SERVICE_TASK_NAME "TimersSrv"

#define configIDLE_TASK_NAME        "(-_-)"
#define configIDLE_TASK_STACK_DEPTH 128

#define INCLUDE_xTaskGetHandle              1
#define INCLUDE_eTaskGetState               1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_uxTaskPriorityGet           1
#define INCLUDE_vTaskCleanUpResources       0
#define INCLUDE_vTaskDelay                  1
#define INCLUDE_vTaskDelayUntil             1
#define INCLUDE_vTaskDelete                 1
#define INCLUDE_vTaskPrioritySet            1
#define INCLUDE_vTaskSuspend                1
#define INCLUDE_xQueueGetMutexHolder        1
#define INCLUDE_xTaskGetCurrentTaskHandle   1
#define INCLUDE_xTaskGetSchedulerState      1
#define INCLUDE_xTimerPendFunctionCall      1
#define INCLUDE_xTaskGetIdleTaskHandle      1

/* same notification slots as the device: system primitives, thread flags, event loop */
#define configTASK_NOTIFICATION_ARRAY_ENTRIES 3

#define USE_FreeRTOS_HEAP_4

#ifdef FURI_DEBUG
#define configASSERT(x)                \
    if((x) == 0) {                     \
        furi_crash("FreeRTOS Assert"); \
    }
#endif

// must be last because of recursion
#include <core/check.h>
