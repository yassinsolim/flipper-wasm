/* bus clock gating api for the webassembly target: nothing to gate. gpl-3.0-or-later. */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FuriHalBusAHB1_GRP1,
    FuriHalBusMAX,
} FuriHalBus;

void furi_hal_bus_init_early(void);
void furi_hal_bus_deinit_early(void);
void furi_hal_bus_enable(FuriHalBus bus);
void furi_hal_bus_reset(FuriHalBus bus);
void furi_hal_bus_disable(FuriHalBus bus);
bool furi_hal_bus_is_enabled(FuriHalBus bus);

#ifdef __cplusplus
}
#endif
