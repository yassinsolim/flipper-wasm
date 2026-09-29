/* platform side of the webassembly freertos port. gpl-3.0-or-later. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* advance kernel time by the given number of 1 ms ticks, running tasks as needed */
void wasm_port_advance(uint32_t milliseconds);

/* bracket code called from javascript that may touch kernel objects */
void wasm_port_isr_enter(void);
void wasm_port_isr_exit(void);

bool wasm_port_in_task(void);
uint32_t wasm_port_switch_count(void);
uint32_t wasm_port_thread_count(void);

#ifdef __cplusplus
}
#endif
