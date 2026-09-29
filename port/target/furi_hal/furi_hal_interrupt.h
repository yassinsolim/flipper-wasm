/* interrupt api for the webassembly target: only what the firmware queries. gpl-3.0-or-later. */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*FuriHalInterruptISR)(void* context);

typedef enum {
    FuriHalInterruptIdMax = 1,
} FuriHalInterruptId;

typedef enum {
    FuriHalInterruptPriorityLowest = -3,
    FuriHalInterruptPriorityLower = -2,
    FuriHalInterruptPriorityLow = -1,
    FuriHalInterruptPriorityNormal = 0,
    FuriHalInterruptPriorityHigh = 1,
    FuriHalInterruptPriorityHigher = 2,
    FuriHalInterruptPriorityHighest = 3,
    FuriHalInterruptPriorityKamiSama = 6,
} FuriHalInterruptPriority;

void furi_hal_interrupt_init(void);
const char* furi_hal_interrupt_get_name(uint8_t exception_number);
uint32_t furi_hal_interrupt_get_time_in_isr_total(void);

#ifdef __cplusplus
}
#endif
