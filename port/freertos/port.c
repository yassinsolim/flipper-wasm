/*
 * freertos port for webassembly (emscripten fibers + asyncify).
 *
 * how it works:
 * - each task gets an emscripten fiber with its own c stack and asyncify buffer.
 *   the pointer to that fiber is stored where a real port keeps the saved stack
 *   pointer (tcb->pxTopOfStack), so the kernel's tcb layout is untouched.
 * - javascript owns the clock. wasm_port_advance(ms) runs on the "main" context,
 *   feeds the kernel one tick per millisecond and swaps into ready tasks.
 * - when every task is blocked the idle task runs, and its idle hook swaps back
 *   to the main context, which returns control to the browser.
 * - calls coming from javascript (button presses) run as "interrupts": the
 *   kernel's FromISR paths are used and any yield is deferred until the next
 *   advance.
 *
 * part of flipper-wasm, gpl-3.0-or-later.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include <emscripten.h>
#include <emscripten/fiber.h>
#include <emscripten/heap.h>

#include <FreeRTOS.h>
#include <task.h>

#include "wasm_port.h"

#ifndef WASM_PORT_C_STACK_SIZE
#define WASM_PORT_C_STACK_SIZE (32 * 1024)
#endif

#ifndef WASM_PORT_ASYNC_STACK_SIZE
#define WASM_PORT_ASYNC_STACK_SIZE (32 * 1024)
#endif

#define PORT_THREAD_MAGIC 0x46495052u

typedef struct {
    emscripten_fiber_t fiber;
    TaskFunction_t code;
    void* params;
    void* c_stack;
    void* async_stack;
    UBaseType_t critical_nesting;
    uint32_t magic;
} PortThread;

/* the kernel's current task pointer, owned by tasks.c */
extern void* volatile pxCurrentTCB;

/* read by the cmsis stubs: non-zero means "interrupt" context */
volatile uint32_t wasm_port_ipsr = 0;
volatile uint32_t wasm_port_primask = 0;

static emscripten_fiber_t port_main_fiber;
static uint8_t port_main_async_stack[64 * 1024] __attribute__((aligned(16)));

/* null while the main (javascript facing) context is running */
static PortThread* port_running = NULL;
static UBaseType_t port_critical_nesting = 0;
static UBaseType_t port_main_critical_nesting = 0;
static volatile BaseType_t port_yield_pending = pdFALSE;
static BaseType_t port_started = pdFALSE;
static UBaseType_t port_irq_mask = 0;
static uint32_t port_switch_count = 0;
static uint32_t port_thread_count = 0;

static void port_fail(const char* message) {
    fprintf(stderr, "[wasm_port] fatal: %s\n", message);
    abort();
}

static inline PortThread* port_thread_of(void* tcb) {
    PortThread* thread = (PortThread*)(*(StackType_t* volatile*)tcb);
    if(!thread || thread->magic != PORT_THREAD_MAGIC) {
        port_fail("tcb without a fiber");
    }
    return thread;
}

static void port_task_entry(void* arg) {
    PortThread* thread = arg;
    thread->code(thread->params);
    /* freertos tasks must not return, clean up like the kernel expects */
    vTaskDelete(NULL);
    for(;;) {
        vPortYield();
    }
}

StackType_t* pxPortInitialiseStack(
    StackType_t* pxTopOfStack,
    TaskFunction_t pxCode,
    void* pvParameters) {
    (void)pxTopOfStack;

    PortThread* thread = emscripten_builtin_malloc(sizeof(PortThread));
    if(!thread) port_fail("out of memory for a task");
    memset(thread, 0, sizeof(PortThread));

    thread->code = pxCode;
    thread->params = pvParameters;
    thread->c_stack = emscripten_builtin_memalign(16, WASM_PORT_C_STACK_SIZE);
    thread->async_stack = emscripten_builtin_memalign(16, WASM_PORT_ASYNC_STACK_SIZE);
    if(!thread->c_stack || !thread->async_stack) port_fail("out of memory for task stacks");
    thread->magic = PORT_THREAD_MAGIC;

    emscripten_fiber_init(
        &thread->fiber,
        port_task_entry,
        thread,
        thread->c_stack,
        WASM_PORT_C_STACK_SIZE,
        thread->async_stack,
        WASM_PORT_ASYNC_STACK_SIZE);

    port_thread_count++;
    return (StackType_t*)thread;
}

void vPortCleanUpTCB(void* pxTCB) {
    PortThread* thread = (PortThread*)(*(StackType_t* volatile*)pxTCB);
    if(!thread || thread->magic != PORT_THREAD_MAGIC) return;
    if(thread == port_running) port_fail("freeing the running task");

    thread->magic = 0;
    emscripten_builtin_free(thread->c_stack);
    emscripten_builtin_free(thread->async_stack);
    emscripten_builtin_free(thread);
    port_thread_count--;
}

/* task to task switch, only called on a task fiber outside critical sections */
static void port_switch(void) {
    port_yield_pending = pdFALSE;

    void* prev_tcb = pxCurrentTCB;
    vTaskSwitchContext();
    void* next_tcb = pxCurrentTCB;
    if(next_tcb == prev_tcb) return;

    PortThread* prev = port_running;
    PortThread* next = port_thread_of(next_tcb);

    prev->critical_nesting = port_critical_nesting;
    port_running = next;
    port_critical_nesting = next->critical_nesting;
    port_switch_count++;

    emscripten_fiber_swap(&prev->fiber, &next->fiber);
}

static inline bool port_can_switch_now(void) {
    return port_started && wasm_port_ipsr == 0 && port_running != NULL &&
           port_critical_nesting == 0;
}

void vPortYield(void) {
    if(!port_started) return;
    if(!port_can_switch_now()) {
        port_yield_pending = pdTRUE;
        return;
    }
    port_switch();
}

void vPortYieldFromISR(void) {
    port_yield_pending = pdTRUE;
    if(port_can_switch_now()) port_switch();
}

void vPortEnterCritical(void) {
    port_critical_nesting++;
}

void vPortExitCritical(void) {
    if(port_critical_nesting == 0) return;
    port_critical_nesting--;
    if(port_critical_nesting == 0 && port_yield_pending && port_can_switch_now()) {
        port_switch();
    }
}

UBaseType_t ulPortSetInterruptMask(void) {
    UBaseType_t previous = port_irq_mask;
    port_irq_mask = 1;
    return previous;
}

void vPortClearInterruptMask(UBaseType_t ulMask) {
    port_irq_mask = ulMask;
}

BaseType_t xPortStartScheduler(void) {
    port_started = pdTRUE;
    port_irq_mask = 0;
    port_running = NULL;
    /* tasks start running from wasm_port_advance(), called by javascript */
    return pdTRUE;
}

void vPortEndScheduler(void) {
    port_started = pdFALSE;
}

/* microseconds, wraps every 71 minutes like any 32 bit counter. converting a larger
 * double straight to uint32_t is undefined and sticks at the maximum in webassembly */
uint32_t ulPortGetRunTime(void) {
    return (uint32_t)(uint64_t)(emscripten_get_now() * 1000.0);
}

/* all tasks are blocked: give the cpu back to the browser */
void vApplicationIdleHook(void) {
    PortThread* idle = port_running;
    if(!idle) return;

    idle->critical_nesting = port_critical_nesting;
    port_running = NULL;
    port_critical_nesting = port_main_critical_nesting;
    emscripten_fiber_swap(&idle->fiber, &port_main_fiber);
}

/* from the main context: run tasks until everything blocks again */
static void port_run_ready_tasks(void) {
    port_yield_pending = pdFALSE;
    vTaskSwitchContext();

    PortThread* next = port_thread_of(pxCurrentTCB);
    port_main_critical_nesting = port_critical_nesting;
    port_running = next;
    port_critical_nesting = next->critical_nesting;
    port_switch_count++;

    emscripten_fiber_swap(&port_main_fiber, &next->fiber);
}

void wasm_port_advance(uint32_t milliseconds) {
    if(!port_started) return;
    if(port_running != NULL) port_fail("advance called from a task");

    emscripten_fiber_init_from_current_context(
        &port_main_fiber, port_main_async_stack, sizeof(port_main_async_stack));

    /* first let tasks handle anything javascript queued since the last call */
    port_run_ready_tasks();

    for(uint32_t i = 0; i < milliseconds; i++) {
        wasm_port_ipsr++;
        BaseType_t switch_needed = xTaskIncrementTick();
        wasm_port_ipsr--;
        if(switch_needed != pdFALSE || port_yield_pending) {
            port_run_ready_tasks();
        }
    }
}

void wasm_port_isr_enter(void) {
    wasm_port_ipsr++;
}

void wasm_port_isr_exit(void) {
    if(wasm_port_ipsr) wasm_port_ipsr--;
}

bool wasm_port_in_task(void) {
    return port_running != NULL;
}

uint32_t wasm_port_switch_count(void) {
    return port_switch_count;
}

uint32_t wasm_port_thread_count(void) {
    return port_thread_count;
}
