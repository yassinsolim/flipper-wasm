/*
 * freertos port for webassembly (emscripten fibers + asyncify).
 *
 * every freertos task runs on its own emscripten fiber. there is no preemption:
 * context switches happen when the kernel asks for a yield (blocking calls, api
 * calls that wake a higher priority task, critical section exit with a pending
 * yield). the tick is driven from javascript through wasm_port_advance().
 *
 * part of flipper-wasm, gpl-3.0-or-later (same license as the flipper firmware).
 */
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <limits.h>

#ifdef __cplusplus
extern "C" {
#endif

#define portCHAR              char
#define portFLOAT             float
#define portDOUBLE            double
#define portLONG              long
#define portSHORT             short
#define portSTACK_TYPE        uint32_t
#define portBASE_TYPE         long
#define portPOINTER_SIZE_TYPE uint32_t

typedef portSTACK_TYPE StackType_t;
typedef long BaseType_t;
typedef unsigned long UBaseType_t;

typedef uint32_t TickType_t;
#define portMAX_DELAY           (TickType_t)0xffffffffUL
#define portTICK_TYPE_IS_ATOMIC 1

#define portSTACK_GROWTH   (-1)
#define portTICK_PERIOD_MS ((TickType_t)1000 / configTICK_RATE_HZ)
#define portBYTE_ALIGNMENT 8
#define portNOP()
#define portMEMORY_BARRIER() __asm__ volatile("" ::: "memory")

/* scheduler */
extern void vPortYield(void);
extern void vPortYieldFromISR(void);
#define portYIELD()            vPortYield()
#define portYIELD_WITHIN_API() vPortYield()
#define portEND_SWITCHING_ISR(xSwitchRequired) \
    do {                                       \
        if((xSwitchRequired) != 0) {           \
            vPortYieldFromISR();               \
        }                                      \
    } while(0)
#define portYIELD_FROM_ISR(x) portEND_SWITCHING_ISR(x)

/* critical sections */
extern void vPortEnterCritical(void);
extern void vPortExitCritical(void);
extern UBaseType_t ulPortSetInterruptMask(void);
extern void vPortClearInterruptMask(UBaseType_t ulMask);

#define portDISABLE_INTERRUPTS()                (void)ulPortSetInterruptMask()
#define portENABLE_INTERRUPTS()                 vPortClearInterruptMask(0)
#define portENTER_CRITICAL()                    vPortEnterCritical()
#define portEXIT_CRITICAL()                     vPortExitCritical()
#define portSET_INTERRUPT_MASK_FROM_ISR()       ulPortSetInterruptMask()
#define portCLEAR_INTERRUPT_MASK_FROM_ISR(mask) vPortClearInterruptMask(mask)

/* task cleanup: frees the fiber stacks */
extern void vPortCleanUpTCB(void* pxTCB);
#define portCLEAN_UP_TCB(pxTCB) vPortCleanUpTCB(pxTCB)

#define portTASK_FUNCTION_PROTO(vFunction, pvParameters) void vFunction(void* pvParameters)
#define portTASK_FUNCTION(vFunction, pvParameters)       void vFunction(void* pvParameters)

/* run time stats use a counter advanced with the tick */
extern uint32_t ulPortGetRunTime(void);
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS()
#define portGET_RUN_TIME_COUNTER_VALUE() ulPortGetRunTime()

#ifdef __cplusplus
}
#endif
