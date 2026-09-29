/*
 * furi memory manager for the webassembly build.
 * replaces furi/core/memmgr.c and furi/core/memmgr_heap.c: allocations go to the
 * emscripten allocator, but keep the furi contract (zeroed memory, crash on oom).
 * gpl-3.0-or-later.
 */
#include <string.h>
#include <stdlib.h>
#include <malloc.h>

#include <emscripten/heap.h>

#include <furi.h>
#include <core/memmgr.h>
#include <core/memmgr_heap.h>
#include <FreeRTOS.h>

/* what the firmware would see on a real device, used for free heap reporting */
#define WASM_HEAP_REPORT_SIZE configTOTAL_HEAP_SIZE

static size_t heap_used = 0;
static size_t heap_peak = 0;

static void heap_account(void* p, bool add) {
    if(!p) return;
    size_t size = malloc_usable_size(p);
    if(add) {
        heap_used += size;
        if(heap_used > heap_peak) heap_peak = heap_used;
    } else {
        heap_used = heap_used > size ? heap_used - size : 0;
    }
}

void* pvPortMalloc(size_t size) {
    void* p = emscripten_builtin_malloc(size ? size : 1);
    if(!p) furi_crash("out of memory");
    memset(p, 0, size);
    heap_account(p, true);
    return p;
}

void vPortFree(void* p) {
    if(!p) return;
    heap_account(p, false);
    emscripten_builtin_free(p);
}

void* malloc(size_t size) {
    return pvPortMalloc(size);
}

void free(void* ptr) {
    vPortFree(ptr);
}

void* calloc(size_t count, size_t size) {
    return pvPortMalloc(count * size);
}

void* realloc(void* ptr, size_t size) {
    if(size == 0) {
        vPortFree(ptr);
        return NULL;
    }
    void* p = pvPortMalloc(size);
    if(ptr) {
        size_t old_size = malloc_usable_size(ptr);
        memcpy(p, ptr, old_size < size ? old_size : size);
        vPortFree(ptr);
    }
    return p;
}

void* pvPortCalloc(size_t count, size_t size) {
    return pvPortMalloc(count * size);
}

size_t xPortGetFreeHeapSize(void) {
    return heap_used < WASM_HEAP_REPORT_SIZE ? WASM_HEAP_REPORT_SIZE - heap_used : 0;
}

size_t xPortGetMinimumEverFreeHeapSize(void) {
    return heap_peak < WASM_HEAP_REPORT_SIZE ? WASM_HEAP_REPORT_SIZE - heap_peak : 0;
}

void xPortResetHeapMinimumEverFreeHeapSize(void) {
    heap_peak = heap_used;
}

size_t xPortGetTotalHeapSize(void) {
    return WASM_HEAP_REPORT_SIZE;
}

size_t memmgr_get_free_heap(void) {
    return xPortGetFreeHeapSize();
}

size_t memmgr_get_total_heap(void) {
    return WASM_HEAP_REPORT_SIZE;
}

size_t memmgr_get_minimum_free_heap(void) {
    return xPortGetMinimumEverFreeHeapSize();
}

void* memmgr_alloc_from_pool(size_t size) {
    return malloc(size);
}

size_t memmgr_pool_get_free(void) {
    return 0;
}

size_t memmgr_pool_get_max_block(void) {
    return 0;
}

void* aligned_malloc(size_t size, size_t alignment) {
    void* p1;
    void** p2;
    int offset = alignment - 1 + sizeof(void*);
    if((p1 = malloc(size + offset)) == NULL) {
        return NULL;
    }
    p2 = (void**)(((size_t)(p1) + offset) & ~(alignment - 1));
    p2[-1] = p1;
    return p2;
}

void aligned_free(void* p) {
    if(p) {
        free(((void**)p)[-1]);
    }
}

void memmgr_heap_init(void) {
}

void memmgr_heap_enable_thread_trace(FuriThreadId thread_id) {
    UNUSED(thread_id);
}

void memmgr_heap_disable_thread_trace(FuriThreadId thread_id) {
    UNUSED(thread_id);
}

size_t memmgr_heap_get_thread_memory(FuriThreadId thread_id) {
    UNUSED(thread_id);
    return 0;
}

size_t memmgr_heap_get_max_free_block(void) {
    return xPortGetFreeHeapSize();
}

void memmgr_heap_printf_free_blocks(void) {
}
