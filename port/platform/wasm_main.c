/*
 * entry points for javascript.
 *
 *   flipper_boot()            start furi, the services and the scheduler
 *   flipper_step(ms)          advance virtual time, run whatever became ready
 *   flipper_input(key, down)  change a button pin and raise its interrupt
 *   flipper_frame()           pointer to the last 128x64 frame (u8g2 tile layout)
 *   flipper_hw_state()        pointer to led, backlight, vibro and speaker state
 *   flipper_speaker_log()     pointer to the timestamped speaker events
 *
 * javascript owns the clock, so pausing is simply not calling flipper_step.
 * gpl-3.0-or-later.
 */
#include <stdio.h>
#include <string.h>

#include <emscripten.h>

#include <furi.h>
#include <furi_hal.h>
#include <flipper.h>
#include <gui/gui.h>
#include <notification/notification_messages.h>

#include "wasm_port.h"
#include "wasm_apps.h"
#include "wasm_hw_state.h"

typedef struct {
    uint32_t seq; /* bumps on every committed frame */
    uint32_t orientation; /* CanvasOrientation of the frame */
    uint8_t buffer[1024]; /* 8 pages of 128 bytes, bit 0 is the top pixel of a page */
} WasmFrame;

static WasmFrame wasm_frame;
static bool wasm_booted = false;

/******************* logging to the browser console *******************/

static char wasm_log_line[256];
static size_t wasm_log_len = 0;

static void wasm_log_flush(void) {
    if(!wasm_log_len) return;
    wasm_log_line[wasm_log_len] = '\0';
    printf("%s\n", wasm_log_line);
    wasm_log_len = 0;
}

static void wasm_log_callback(const uint8_t* data, size_t size, void* context) {
    UNUSED(context);
    for(size_t i = 0; i < size; i++) {
        char c = (char)data[i];
        if(c == '\r') continue;
        if(c == '\n' || wasm_log_len >= sizeof(wasm_log_line) - 1) {
            wasm_log_flush();
            if(c == '\n') continue;
        }
        wasm_log_line[wasm_log_len++] = c;
    }
}

/******************* display *******************/

static void wasm_framebuffer_callback(
    uint8_t* data,
    size_t size,
    CanvasOrientation orientation,
    void* context) {
    UNUSED(context);
    memcpy(wasm_frame.buffer, data, MIN(size, sizeof(wasm_frame.buffer)));
    wasm_frame.orientation = orientation;
    wasm_frame.seq++;
}

/******************* platform thread: backlight requests and the rtc alarm *******************/

#define WASM_FLAG_AWAKE_ON  (1u << 0)
#define WASM_FLAG_AWAKE_OFF (1u << 1)
#define WASM_FLAG_WAKE      (1u << 2)
#define WASM_FLAGS_ALL      (WASM_FLAG_AWAKE_ON | WASM_FLAG_AWAKE_OFF | WASM_FLAG_WAKE)

extern void wasm_rtc_alarm_poll(void);

static FuriThreadId wasm_platform_thread_id = NULL;
static volatile uint32_t wasm_pending_flags = 0;

static int32_t wasm_platform_task(void* context) {
    UNUSED(context);
    NotificationApp* notification = furi_record_open(RECORD_NOTIFICATION);
    bool awake = false;
    while(true) {
        uint32_t flags = furi_thread_flags_wait(WASM_FLAGS_ALL, FuriFlagWaitAny, 250);
        if(flags & FuriFlagError) flags = 0;
        flags |= wasm_pending_flags;
        wasm_pending_flags = 0;
        // the notification service counts enforce requests, so apps doing the same stay balanced
        if((flags & WASM_FLAG_AWAKE_ON) && !awake) {
            notification_message(notification, &sequence_display_backlight_enforce_on);
            awake = true;
        }
        if((flags & WASM_FLAG_AWAKE_OFF) && awake) {
            notification_message(notification, &sequence_display_backlight_enforce_auto);
            awake = false;
        }
        if(flags & WASM_FLAG_WAKE) {
            notification_message(notification, &sequence_display_backlight_on);
        }
        wasm_rtc_alarm_poll();
    }
    return 0;
}

static void wasm_platform_request(uint32_t flag) {
    wasm_port_isr_enter();
    if(wasm_platform_thread_id) {
        furi_thread_flags_set(wasm_platform_thread_id, flag);
    } else {
        wasm_pending_flags |= flag;
    }
    wasm_port_isr_exit();
}

/* keep the backlight on while the page has the device zoomed in */
EMSCRIPTEN_KEEPALIVE void flipper_set_awake(uint32_t awake) {
    wasm_platform_request(awake ? WASM_FLAG_AWAKE_ON : WASM_FLAG_AWAKE_OFF);
}

/* backlight on, as if a button was pressed (hover in the room) */
EMSCRIPTEN_KEEPALIVE void flipper_wake(void) {
    wasm_platform_request(WASM_FLAG_WAKE);
}

/******************* boot *******************/

static int32_t wasm_init_task(void* context) {
    UNUSED(context);

    furi_hal_init();
    wasm_apps_register_records();
    flipper_init();

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_framebuffer_callback(gui, wasm_framebuffer_callback, NULL);
    furi_record_close(RECORD_GUI);

    FuriThread* platform = furi_thread_alloc_ex("WasmSrv", 2048, wasm_platform_task, NULL);
    furi_thread_start(platform);
    wasm_platform_thread_id = furi_thread_get_id(platform);

    /* same as the device: this thread becomes the thread scrubber */
    furi_background();
    return 0;
}

EMSCRIPTEN_KEEPALIVE void flipper_boot(void) {
    if(wasm_booted) return;
    wasm_booted = true;

    furi_init();
    FuriLogHandler handler = {.callback = wasm_log_callback, .context = NULL};
    furi_log_add_handler(handler);

    furi_hal_init_early();

    FuriThread* init_thread = furi_thread_alloc_ex("InitSrv", 1024, wasm_init_task, NULL);
    furi_thread_set_priority(init_thread, FuriThreadPriorityInit);
    furi_thread_start(init_thread);

    /* returns right away in the webassembly port: tasks run inside flipper_step */
    furi_run();
}

EMSCRIPTEN_KEEPALIVE void flipper_step(uint32_t milliseconds) {
    wasm_port_advance(milliseconds);
    wasm_log_flush();
}

EMSCRIPTEN_KEEPALIVE void flipper_input(uint32_t key, uint32_t pressed) {
    for(size_t i = 0; i < input_pins_count; i++) {
        const InputPin* pin = &input_pins[i];
        if((uint32_t)pin->key != key) continue;
        bool level = pressed ? !pin->inverted : pin->inverted;
        wasm_port_isr_enter();
        furi_hal_gpio_write(pin->gpio, level);
        wasm_gpio_fire_interrupt(pin->gpio);
        wasm_port_isr_exit();
        return;
    }
}

EMSCRIPTEN_KEEPALIVE WasmFrame* flipper_frame(void) {
    return &wasm_frame;
}

EMSCRIPTEN_KEEPALIVE WasmHwState* flipper_hw_state(void) {
    return &wasm_hw_state;
}

EMSCRIPTEN_KEEPALIVE WasmSpeakerLog* flipper_speaker_log(void) {
    return &wasm_speaker_log;
}

EMSCRIPTEN_KEEPALIVE void flipper_set_battery(uint32_t percent, uint32_t usb_connected) {
    wasm_hw_state.battery_pct = (uint8_t)MIN(percent, 100u);
    wasm_hw_state.usb_connected = usb_connected ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE uint32_t flipper_thread_count(void) {
    return wasm_port_thread_count();
}

EMSCRIPTEN_KEEPALIVE uint32_t flipper_switch_count(void) {
    return wasm_port_switch_count();
}

EMSCRIPTEN_KEEPALIVE uint32_t flipper_tick(void) {
    return furi_get_tick();
}

/* bytes the firmware holds right now, to watch for leaks from javascript */
EMSCRIPTEN_KEEPALIVE uint32_t flipper_heap_used(void) {
    return (uint32_t)(memmgr_get_total_heap() - memmgr_get_free_heap());
}
