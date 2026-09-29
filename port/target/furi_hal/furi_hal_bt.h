/*
 * bluetooth hal for the webassembly target. the ble radio core does not exist in
 * the browser, so the stack always reports that it is not running.
 * gpl-3.0-or-later.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <core/string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the about screen reads the radio core info through this ble_glue type */
typedef struct {
    const char* StackTypeString;
} BleGlueC2Info;

typedef enum {
    FuriHalBtStackUnknown,
    FuriHalBtStackLight,
    FuriHalBtStackFull,
} FuriHalBtStack;

bool furi_hal_bt_is_alive(void);
bool furi_hal_bt_is_active(void);
bool furi_hal_bt_is_gatt_gap_supported(void);
FuriHalBtStack furi_hal_bt_get_radio_stack(void);
const uint8_t* furi_hal_version_get_ble_mac(void);

#ifdef __cplusplus
}
#endif
