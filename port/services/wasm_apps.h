/* app glue for the webassembly build. gpl-3.0-or-later. */
#pragma once

#include <furi.h>

typedef struct {
    const char* file_name; /* fap file name on the fake sd card */
    const char* name;
    const char* appid;
    FuriThreadCallback entry; /* null: show the "needs hardware" screen */
    size_t stack_size;
    const uint8_t* icon; /* 10x10 fap manifest icon */
    const char* hardware; /* what the real device would use */
} WasmFap;

const WasmFap* wasm_fap_find(const char* path);
size_t wasm_fap_count(void);
const WasmFap* wasm_fap_get(size_t index);

int32_t wasm_bt_settings_app(void* p);
int32_t wasm_expansion_settings_app(void* p);

int32_t wasm_subghz_app(void* p);
int32_t wasm_infrared_app(void* p);
int32_t wasm_badusb_app(void* p);
int32_t wasm_nfc_app(void* p);
int32_t wasm_gpio_app(void* p);

void wasm_apps_register_records(void);
