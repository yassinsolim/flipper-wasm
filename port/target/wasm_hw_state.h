/*
 * peripheral state shared with javascript (read straight from wasm memory).
 * keep the layout in sync with web/flipper-worker.js. gpl-3.0-or-later.
 */
#pragma once

#include <stdint.h>

typedef struct {
    uint32_t light_seq; /* bumps on any led, backlight or vibro change */
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t backlight;
    uint8_t blink_active;
    uint8_t blink_light;
    uint8_t blink_brightness;
    uint8_t vibro;
    uint16_t blink_on_ms;
    uint16_t blink_period_ms;
    uint32_t speaker_seq;
    float speaker_frequency;
    float speaker_volume;
    uint8_t battery_pct;
    uint8_t usb_connected;
    uint8_t reserved[2];
} WasmHwState;

extern WasmHwState wasm_hw_state;

/*
 * every speaker change with the tick it happened on. javascript only looks at
 * the state between steps, so without this a note shorter than one step is
 * lost and every note length is rounded to the step size.
 */
#define WASM_SPEAKER_LOG_SIZE 64u

typedef struct {
    uint32_t tick;
    float frequency; /* 0 when the speaker stops */
    float volume;
} WasmSpeakerEvent;

typedef struct {
    uint32_t count; /* events ever logged, the newest is at (count - 1) % size */
    WasmSpeakerEvent events[WASM_SPEAKER_LOG_SIZE];
} WasmSpeakerLog;

extern WasmSpeakerLog wasm_speaker_log;
