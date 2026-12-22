/*
 * test access to the port layer, linked with the release objects by
 * tools/build_port_tests.mjs. never part of the firmware the page runs.
 * storage calls go through the public storage api on a furi thread, so they take
 * the same way through the storage service as those of an app.
 * gpl-3.0-or-later.
 */
#include <emscripten.h>

#include <furi.h>
#include <furi_hal.h>
#include <FreeRTOS.h>
#include <storage/storage.h>

extern void wasm_gpio_fire_interrupt(const GpioPin* gpio);

/******************* storage *******************/

/* keep in sync with OPS in test/node/core-port.test.mjs */
typedef enum {
    ProbeOpen,
    ProbeClose,
    ProbeRead,
    ProbeWrite,
    ProbeSeek,
    ProbeTell,
    ProbeSize,
    ProbeTruncate,
    ProbeDirOpen,
    ProbeDirClose,
    ProbeStat,
    ProbeMkdir,
    ProbeRemove,
    ProbeUsedBytes,
} ProbeOp;

static struct {
    FuriThread* thread;
    File* file;
    ProbeOp op;
    FuriString* path;
    uint32_t a;
    uint32_t b;
    double value;
    FS_Error error;
} probe;

static int32_t probe_storage_thread(void* context) {
    UNUSED(context);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!probe.file) probe.file = storage_file_alloc(storage);
    File* file = probe.file;
    const char* path = furi_string_get_cstr(probe.path);
    static uint8_t buffer[64];
    uint64_t total = 0;
    uint64_t available = 0;
    FileInfo info = {0};
    bool on_file = true;

    switch(probe.op) {
    case ProbeOpen:
        probe.value = storage_file_open(file, path, probe.a, probe.b);
        break;
    case ProbeClose:
        probe.value = storage_file_close(file);
        break;
    case ProbeRead:
        probe.value = storage_file_read(file, buffer, MIN(probe.a, sizeof(buffer)));
        break;
    case ProbeWrite:
        probe.value = storage_file_write(file, buffer, MIN(probe.a, sizeof(buffer)));
        break;
    case ProbeSeek:
        probe.value = storage_file_seek(file, probe.a, probe.b);
        break;
    case ProbeTell:
        probe.value = storage_file_tell(file);
        break;
    case ProbeSize:
        probe.value = storage_file_size(file);
        break;
    case ProbeTruncate:
        probe.value = storage_file_truncate(file);
        break;
    case ProbeDirOpen:
        probe.value = storage_dir_open(file, path);
        break;
    case ProbeDirClose:
        probe.value = storage_dir_close(file);
        break;
    default:
        on_file = false;
        break;
    }
    if(on_file) probe.error = storage_file_get_error(file);

    switch(probe.op) {
    case ProbeStat:
        probe.error = storage_common_stat(storage, path, &info);
        probe.value = info.size;
        break;
    case ProbeMkdir:
        probe.error = storage_common_mkdir(storage, path);
        break;
    case ProbeRemove:
        probe.error = storage_common_remove(storage, path);
        break;
    case ProbeUsedBytes:
        probe.error = storage_common_fs_info(storage, path, &total, &available);
        probe.value = total - available;
        break;
    default:
        break;
    }
    furi_record_close(RECORD_STORAGE);
    return 0;
}

/* javascript steps the firmware until probe_storage_done() */
EMSCRIPTEN_KEEPALIVE void
    probe_storage_start(uint32_t op, const char* path, uint32_t a, uint32_t b) {
    probe.op = op;
    probe.path = furi_string_alloc_set(path);
    probe.a = a;
    probe.b = b;
    probe.value = 0;
    probe.thread = furi_thread_alloc_ex("PortProbe", 4096, probe_storage_thread, NULL);
    furi_thread_start(probe.thread);
}

EMSCRIPTEN_KEEPALIVE bool probe_storage_done(void) {
    if(furi_thread_get_state(probe.thread) != FuriThreadStateStopped) return false;
    furi_string_free(probe.path);
    return true;
}

EMSCRIPTEN_KEEPALIVE double probe_storage_value(void) {
    return probe.value;
}

EMSCRIPTEN_KEEPALIVE uint32_t probe_storage_error(void) {
    return probe.error;
}

/******************* rtc *******************/

static uint32_t probe_alarm_count = 0;

static void probe_alarm_callback(void* context) {
    UNUSED(context);
    probe_alarm_count++;
}

/* takes the alarm over from the clock app, which would open its alarm screen */
EMSCRIPTEN_KEEPALIVE void probe_alarm_watch(void) {
    probe_alarm_count = 0;
    furi_hal_rtc_set_alarm_callback(NULL, NULL);
    furi_hal_rtc_set_alarm_callback(probe_alarm_callback, NULL);
}

EMSCRIPTEN_KEEPALIVE uint32_t probe_alarm_fired(void) {
    return probe_alarm_count;
}

EMSCRIPTEN_KEEPALIVE void probe_alarm_set(uint32_t hour, uint32_t minute, uint32_t second) {
    DateTime alarm = {.hour = hour, .minute = minute, .second = second};
    furi_hal_rtc_set_alarm(&alarm, true);
}

/* seconds since midnight, or -1 when the alarm is off */
EMSCRIPTEN_KEEPALIVE int32_t probe_alarm_get(void) {
    DateTime alarm;
    if(!furi_hal_rtc_get_alarm(&alarm)) return -1;
    return (alarm.hour * 60 + alarm.minute) * 60 + alarm.second;
}

EMSCRIPTEN_KEEPALIVE void probe_set_imperial(void) {
    furi_hal_rtc_set_locale_units(FuriHalRtcLocaleUnitsImperial);
}

EMSCRIPTEN_KEEPALIVE bool probe_is_imperial(void) {
    return furi_hal_rtc_get_locale_units() == FuriHalRtcLocaleUnitsImperial;
}

/* what settings > storage > factory reset does before it reboots */
EMSCRIPTEN_KEEPALIVE void probe_factory_reset(void) {
    furi_hal_rtc_reset_registers();
    furi_hal_rtc_set_flag(FuriHalRtcFlagStorageFormatInternal);
}

/******************* gpio and run time *******************/

static uint32_t probe_gpio_count = 0;

static void probe_gpio_callback(void* context) {
    UNUSED(context);
    probe_gpio_count++;
}

/* interrupts seen while enabled, disabled and enabled again, one decimal digit each */
EMSCRIPTEN_KEEPALIVE uint32_t probe_gpio_interrupts(void) {
    uint32_t seen = 0;
    furi_hal_gpio_add_int_callback(&gpio_ext_pa7, probe_gpio_callback, NULL);
    for(uint32_t round = 0; round < 3; round++) {
        if(round == 1) furi_hal_gpio_disable_int_callback(&gpio_ext_pa7);
        if(round == 2) furi_hal_gpio_enable_int_callback(&gpio_ext_pa7);
        probe_gpio_count = 0;
        wasm_gpio_fire_interrupt(&gpio_ext_pa7);
        seen = seen * 10 + probe_gpio_count;
    }
    furi_hal_gpio_remove_int_callback(&gpio_ext_pa7);
    return seen;
}

EMSCRIPTEN_KEEPALIVE uint32_t probe_run_time(void) {
    return portGET_RUN_TIME_COUNTER_VALUE();
}
