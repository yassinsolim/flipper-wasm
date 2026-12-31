/*
 * app glue for the webassembly build.
 *
 * 1. a static stand-in for lib/flipper_application. the device loads .fap elf
 *    files from the sd card; the browser can't run arm code, so the apps that
 *    this build ships are linked in and looked up by file name. the loader, the
 *    apps browser and the archive run unmodified on top of this.
 * 2. an honest screen for apps that need real hardware (radios, usb, gpio).
 * 3. the cli_vcp record the desktop expects (there is no usb serial here).
 *
 * gpl-3.0-or-later.
 */
#include <string.h>

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <input/input.h>
#include <storage/storage.h>
#include <assets_icons.h>
#include <toolbox/path.h>
#include <flipper_application/flipper_application.h>
#include <loader/firmware_api/firmware_api.h>
#include <cli/cli_vcp.h>

#include "wasm_fap_icons.h"
#include "wasm_apps.h"

extern int32_t snake_game_app(void* p);

/******************* registry *******************/

static const WasmFap wasm_faps[] = {
    {"subghz.fap", "Sub-GHz", "subghz", wasm_subghz_app, 2048, wasm_fap_icon_subghz, NULL},
    {"lfrfid.fap", "125 kHz RFID", "lfrfid", NULL, 2048, wasm_fap_icon_lfrfid, "the RFID antenna"},
    {"nfc.fap", "NFC", "nfc", wasm_nfc_app, 2048, wasm_fap_icon_nfc, NULL},
    {"infrared.fap", "Infrared", "infrared", wasm_infrared_app, 2048, wasm_fap_icon_infrared, NULL},
    {"gpio.fap", "GPIO", "gpio", wasm_gpio_app, 2048, wasm_fap_icon_gpio, NULL},
    {"ibutton.fap", "iButton", "ibutton", NULL, 2048, wasm_fap_icon_ibutton, "the iButton pad"},
    {"bad_usb.fap", "Bad USB", "bad_usb", wasm_badusb_app, 2048, wasm_fap_icon_bad_usb, NULL},
    {"u2f.fap", "U2F", "u2f", NULL, 2048, wasm_fap_icon_u2f, "a USB cable"},
    {"snake_game.fap", "Snake Game", "snake_game", snake_game_app, 1024, wasm_fap_icon_snake_game, NULL},
};

static const WasmFap wasm_bt_settings = {
    NULL, "Bluetooth", "bt_settings", NULL, 1024, NULL, "the Bluetooth radio"};
static const WasmFap wasm_expansion_settings = {
    NULL, "Expansion Modules", "expansion_settings", NULL, 1024, NULL, "a serial module"};

const WasmFap* wasm_fap_find(const char* path) {
    if(!path) return NULL;
    const char* file_name = strrchr(path, '/');
    file_name = file_name ? file_name + 1 : path;
    for(size_t i = 0; i < COUNT_OF(wasm_faps); i++) {
        if(strcmp(wasm_faps[i].file_name, file_name) == 0) return &wasm_faps[i];
    }
    return NULL;
}

size_t wasm_fap_count(void) {
    return COUNT_OF(wasm_faps);
}

const WasmFap* wasm_fap_get(size_t index) {
    return index < COUNT_OF(wasm_faps) ? &wasm_faps[index] : NULL;
}

/******************* "no hardware" app *******************/

static void wasm_no_hw_draw(Canvas* canvas, void* context) {
    const WasmFap* fap = context;
    canvas_clear(canvas);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 1, AlignCenter, AlignTop, fap->name);

    canvas_draw_icon(canvas, 0, 22, &I_WarningDolphin_45x42);

    canvas_set_font(canvas, FontSecondary);
    char text[96];
    snprintf(text, sizeof(text), "This needs\n%s.\nNone in a\nbrowser, sorry.", fap->hardware);
    elements_multiline_text_aligned(canvas, 88, 18, AlignCenter, AlignTop, text);
}

static void wasm_no_hw_input(InputEvent* event, void* context) {
    FuriMessageQueue* queue = context;
    furi_message_queue_put(queue, event, FuriWaitForever);
}

static int32_t wasm_no_hardware_run(const WasmFap* fap) {
    FuriMessageQueue* queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, wasm_no_hw_draw, (void*)fap);
    view_port_input_callback_set(view_port, wasm_no_hw_input, queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    InputEvent event;
    while(furi_message_queue_get(queue, &event, FuriWaitForever) == FuriStatusOk) {
        if(event.key == InputKeyBack &&
           (event.type == InputTypeShort || event.type == InputTypeLong)) {
            break;
        }
        if(event.key == InputKeyOk && event.type == InputTypeShort) break;
    }

    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_message_queue_free(queue);
    furi_record_close(RECORD_GUI);
    return 0;
}

int32_t wasm_bt_settings_app(void* p) {
    UNUSED(p);
    return wasm_no_hardware_run(&wasm_bt_settings);
}

int32_t wasm_expansion_settings_app(void* p) {
    UNUSED(p);
    return wasm_no_hardware_run(&wasm_expansion_settings);
}

/******************* flipper_application stand-in *******************/

struct FlipperApplication {
    const WasmFap* fap;
    FuriThread* thread;
    char* args;
    FlipperApplicationManifest manifest;
};

const ElfApiInterface* const firmware_api_interface = NULL;

FlipperApplication*
    flipper_application_alloc(Storage* storage, const ElfApiInterface* api_interface) {
    UNUSED(storage);
    UNUSED(api_interface);
    return malloc(sizeof(FlipperApplication));
}

void flipper_application_free(FlipperApplication* app) {
    furi_check(app);
    if(app->thread) {
        furi_thread_join(app->thread);
        furi_thread_free(app->thread);
    }
    if(app->args) free(app->args);
    free(app);
}

FlipperApplicationPreloadStatus
    flipper_application_preload(FlipperApplication* app, const char* path) {
    app->fap = wasm_fap_find(path);
    if(!app->fap) return FlipperApplicationPreloadStatusInvalidFile;
    app->manifest.stack_size = app->fap->stack_size;
    snprintf(app->manifest.name, sizeof(app->manifest.name), "%s", app->fap->name);
    if(app->fap->icon) {
        memcpy(app->manifest.icon, app->fap->icon, FAP_MANIFEST_MAX_ICON_SIZE);
        app->manifest.has_icon = 1;
    }
    return FlipperApplicationPreloadStatusSuccess;
}

FlipperApplicationPreloadStatus
    flipper_application_preload_manifest(FlipperApplication* app, const char* path) {
    return flipper_application_preload(app, path);
}

const FlipperApplicationManifest* flipper_application_get_manifest(FlipperApplication* app) {
    return &app->manifest;
}

FlipperApplicationLoadStatus flipper_application_map_to_memory(FlipperApplication* app) {
    return app->fap ? FlipperApplicationLoadStatusSuccess :
                      FlipperApplicationLoadStatusUnspecifiedError;
}

bool flipper_application_is_plugin(FlipperApplication* app) {
    UNUSED(app);
    return false;
}

static int32_t wasm_fap_thread(void* context) {
    FlipperApplication* app = context;
    if(app->fap->entry) return app->fap->entry(app->args);
    return wasm_no_hardware_run(app->fap);
}

FuriThread* flipper_application_alloc_thread(FlipperApplication* app, const char* args) {
    furi_check(app && app->fap && app->thread == NULL);
    if(args) app->args = strdup(args);
    app->thread =
        furi_thread_alloc_ex(app->fap->name, MAX(app->fap->stack_size, 2048u), wasm_fap_thread, app);
    return app->thread;
}

const FlipperAppPluginDescriptor*
    flipper_application_plugin_get_descriptor(FlipperApplication* app) {
    UNUSED(app);
    return NULL;
}

const char* flipper_application_preload_status_to_string(FlipperApplicationPreloadStatus status) {
    switch(status) {
    case FlipperApplicationPreloadStatusSuccess:
        return "Success";
    case FlipperApplicationPreloadStatusInvalidFile:
        return "Not available in the browser build";
    default:
        return "Unknown error";
    }
}

const char* flipper_application_load_status_to_string(FlipperApplicationLoadStatus status) {
    return status == FlipperApplicationLoadStatusSuccess ? "Success" : "Unknown error";
}

bool flipper_application_load_name_and_icon(
    FuriString* path,
    Storage* storage,
    uint8_t** icon_ptr,
    FuriString* item_name) {
    UNUSED(storage);
    const WasmFap* fap = wasm_fap_find(furi_string_get_cstr(path));
    if(!fap) return false;
    if(fap->icon && icon_ptr && *icon_ptr) {
        memcpy(*icon_ptr, fap->icon, FAP_MANIFEST_MAX_ICON_SIZE);
    }
    furi_string_set(item_name, fap->name);
    return true;
}

/******************* updater stand-in *******************/

/* the power service disarms pending firmware updates on reboot; there are none here */
void update_operation_disarm(void) {
    furi_hal_rtc_set_boot_mode(FuriHalRtcBootModeNormal);
}

/******************* cli_vcp stand-in *******************/

struct CliVcp {
    bool enabled;
};

static CliVcp wasm_cli_vcp;

void cli_vcp_enable(CliVcp* cli_vcp) {
    cli_vcp->enabled = true;
}

void cli_vcp_disable(CliVcp* cli_vcp) {
    cli_vcp->enabled = false;
}

void wasm_apps_register_records(void) {
    furi_record_create(RECORD_CLI_VCP, &wasm_cli_vcp);
}
