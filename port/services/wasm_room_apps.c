/*
 * interactive browser apps for the webassembly build.
 *
 * instead of dead "no hardware" screens, Sub-GHz, Infrared, Bad USB, NFC and
 * GPIO present lightweight Flipper-style menus and emit a generic action event
 * to the host page via Module.onFlipperAction(kind, action) over postMessage.
 * any embedding page (or the standalone demo) can react to those signals while
 * keeping the GPL firmware strictly separated across the worker boundary.
 *
 * gpl-3.0-or-later.
 */
#include <stdio.h>
#include <string.h>

#include <emscripten.h>

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <input/input.h>
#include <notification/notification_messages.h>

#include "wasm_apps.h"

EM_JS(void, wasm_js_action_event, (const char* kind, const char* action), {
    if(Module["onFlipperAction"]) {
        Module["onFlipperAction"](UTF8ToString(kind), UTF8ToString(action));
    }
});

typedef struct {
    const char* label;
    const char* action;
    const char* detail;
    const NotificationSequence* blink;
} RoomMenuItem;

typedef struct {
    const char* title;
    const char* kind;
    const char* badge;
    const RoomMenuItem* items;
    size_t count;
} RoomAppSpec;

typedef struct {
    const RoomAppSpec* spec;
    size_t selected;
    uint32_t tx_until_tick;
    const RoomMenuItem* tx_item;
    uint8_t tx_phase;
} RoomAppState;

static const RoomMenuItem subghz_items[] = {
    {"Unlock Car", "car_unlock", "433.92 MHz Keyfob", &sequence_blink_yellow_100},
    {"Lock Car", "car_lock", "433.92 MHz Lock", &sequence_blink_blue_100},
    {"Remote Start", "car_start", "433.92 MHz Ignition", &sequence_blink_green_100},
    {"Panic / Alarm", "car_panic", "433.92 MHz Alarm", &sequence_blink_red_100},
    {"Headlights", "car_lights", "433.92 MHz Beams", &sequence_blink_white_100},
    {"Swap Car", "car_next", "Garage Car Cycle", &sequence_blink_cyan_100},
};

static const RoomMenuItem infrared_items[] = {
    {"Room Lights", "room_dim", "38 kHz Studio / Dim", &sequence_blink_yellow_100},
    {"PC RGB: Cycle", "led_cycle", "38 kHz Accent Color", &sequence_blink_magenta_100},
    {"PC RGB: Party", "led_party", "38 kHz Rainbow FX", &sequence_blink_cyan_100},
    {"TV-B-Gone", "screens_toggle", "38 kHz Monitors PWR", &sequence_blink_red_100},
};

static const RoomMenuItem badusb_items[] = {
    {"garage_hack.txt", "garage", "HID -> m3 + Car", &sequence_blink_green_100},
    {"dolphin.txt", "dolphin", "HID -> m3 ASCII", &sequence_blink_cyan_100},
    {"disco_mode.txt", "disco", "HID -> Full Party", &sequence_blink_magenta_100},
};

static const RoomMenuItem nfc_items[] = {
    {"Emulate VIP Key", "vip_welcome", "UID 04:A1:7F:2B:9E", &sequence_blink_cyan_100},
    {"Keyless Start", "vip_start", "13.56 MHz Ignition", &sequence_blink_green_100},
};

static const RoomMenuItem gpio_items[] = {
    {"Car Horn Beep", "horn", "5V Relay -> Horn", &sequence_blink_yellow_100},
    {"RF Wave Pulse", "wave", "5V Antenna Burst", &sequence_blink_blue_100},
};

static const RoomAppSpec subghz_spec = {
    .title = "Sub-GHz",
    .kind = "subghz",
    .badge = "433.92",
    .items = subghz_items,
    .count = COUNT_OF(subghz_items),
};

static const RoomAppSpec infrared_spec = {
    .title = "Infrared",
    .kind = "infrared",
    .badge = "38kHz",
    .items = infrared_items,
    .count = COUNT_OF(infrared_items),
};

static const RoomAppSpec badusb_spec = {
    .title = "Bad USB",
    .kind = "badusb",
    .badge = "HID",
    .items = badusb_items,
    .count = COUNT_OF(badusb_items),
};

static const RoomAppSpec nfc_spec = {
    .title = "NFC",
    .kind = "nfc",
    .badge = "13.56",
    .items = nfc_items,
    .count = COUNT_OF(nfc_items),
};

static const RoomAppSpec gpio_spec = {
    .title = "GPIO",
    .kind = "gpio",
    .badge = "5V",
    .items = gpio_items,
    .count = COUNT_OF(gpio_items),
};

#define ROOM_VISIBLE_ROWS 3u
#define ROOM_TX_DURATION_MS 750u

static void room_app_draw(Canvas* canvas, void* context) {
    RoomAppState* state = context;
    const RoomAppSpec* spec = state->spec;
    uint32_t now = furi_get_tick();
    bool tx_active = state->tx_item != NULL && (int32_t)(state->tx_until_tick - now) > 0;

    canvas_clear(canvas);

    /* header bar */
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, spec->title);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 125, 2, AlignRight, AlignTop, spec->badge);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    if(tx_active) {
        /* transmitting overlay */
        canvas_draw_rframe(canvas, 4, 16, 120, 44, 3);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 20, AlignCenter, AlignTop, state->tx_item->label);

        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 31, AlignCenter, AlignTop, state->tx_item->detail);

        uint32_t remaining = state->tx_until_tick - now;
        float progress = 1.0f - (float)remaining / (float)ROOM_TX_DURATION_MS;
        if(progress < 0.05f) progress = 0.05f;
        if(progress > 1.0f) progress = 1.0f;
        elements_progress_bar_with_text(canvas, 10, 43, 108, progress, "Sending...");
        return;
    }

    /* scrollable list (3 visible rows + bottom hint) */
    size_t first = 0;
    if(spec->count > ROOM_VISIBLE_ROWS && state->selected >= ROOM_VISIBLE_ROWS) {
        first = state->selected - ROOM_VISIBLE_ROWS + 1;
        if(first + ROOM_VISIBLE_ROWS > spec->count) {
            first = spec->count - ROOM_VISIBLE_ROWS;
        }
    }

    canvas_set_font(canvas, FontSecondary);
    for(size_t row = 0; row < ROOM_VISIBLE_ROWS && (first + row) < spec->count; row++) {
        size_t idx = first + row;
        int32_t y = 15 + (int32_t)row * 13;
        bool sel = (idx == state->selected);
        if(sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rbox(canvas, 1, y, 120, 12, 2);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }
        canvas_draw_str(canvas, 5, y + 9, spec->items[idx].label);
    }

    canvas_set_color(canvas, ColorBlack);
    if(spec->count > ROOM_VISIBLE_ROWS) {
        elements_scrollbar_pos(canvas, 126, 15, 38, state->selected, spec->count);
    }

    /* footer: show selected item's detail + OK send cue */
    canvas_draw_line(canvas, 0, 54, 127, 54);
    canvas_draw_str(canvas, 2, 63, spec->items[state->selected].detail);
    canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, "[OK]");
}

static void room_app_input(InputEvent* event, void* context) {
    FuriMessageQueue* queue = context;
    furi_message_queue_put(queue, event, 0);
}

static int32_t room_app_run(const RoomAppSpec* spec) {
    RoomAppState state = {
        .spec = spec,
        .selected = 0,
        .tx_until_tick = 0,
        .tx_item = NULL,
        .tx_phase = 0,
    };

    FuriMessageQueue* queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, room_app_draw, &state);
    view_port_input_callback_set(view_port, room_app_input, queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    NotificationApp* notif = furi_record_open(RECORD_NOTIFICATION);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    InputEvent event;
    bool running = true;
    while(running) {
        uint32_t wait_ticks = state.tx_item ? 60u : FuriWaitForever;
        FuriStatus status = furi_message_queue_get(queue, &event, wait_ticks);

        if(status == FuriStatusOk) {
            bool press = (event.type == InputTypeShort || event.type == InputTypeRepeat);
            if(event.key == InputKeyBack &&
               (event.type == InputTypeShort || event.type == InputTypeLong)) {
                running = false;
            } else if(event.key == InputKeyUp && press) {
                state.tx_item = NULL;
                state.selected = (state.selected == 0) ? (spec->count - 1) : (state.selected - 1);
                view_port_update(view_port);
            } else if(event.key == InputKeyDown && press) {
                state.tx_item = NULL;
                state.selected = (state.selected + 1) % spec->count;
                view_port_update(view_port);
            } else if(event.key == InputKeyOk && event.type == InputTypeShort) {
                const RoomMenuItem* item = &spec->items[state.selected];
                state.tx_item = item;
                state.tx_until_tick = furi_get_tick() + furi_ms_to_ticks(ROOM_TX_DURATION_MS);
                state.tx_phase++;
                wasm_js_action_event(spec->kind, item->action);
                if(item->blink) notification_message(notif, item->blink);
                notification_message(notif, &sequence_single_vibro);
                view_port_update(view_port);
            }
        } else if(state.tx_item) {
            uint32_t now = furi_get_tick();
            if((int32_t)(state.tx_until_tick - now) <= 0) {
                state.tx_item = NULL;
            }
            view_port_update(view_port);
        }
    }

    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_message_queue_free(queue);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    return 0;
}

int32_t wasm_subghz_app(void* p) {
    UNUSED(p);
    return room_app_run(&subghz_spec);
}

int32_t wasm_infrared_app(void* p) {
    UNUSED(p);
    return room_app_run(&infrared_spec);
}

int32_t wasm_badusb_app(void* p) {
    UNUSED(p);
    return room_app_run(&badusb_spec);
}

int32_t wasm_nfc_app(void* p) {
    UNUSED(p);
    return room_app_run(&nfc_spec);
}

int32_t wasm_gpio_app(void* p) {
    UNUSED(p);
    return room_app_run(&gpio_spec);
}
