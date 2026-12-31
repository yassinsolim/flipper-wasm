/*
 * furi hal for the webassembly target.
 *
 * the browser has none of the flipper's peripherals. this file gives the
 * firmware a consistent, honest picture: a healthy battery, a present sd card
 * (see storage_ext_posix.c), no radios, and light/vibro/speaker state that
 * javascript can read to drive the 3d model. hardware-only features report
 * "not available" instead of pretending to work.
 *
 * gpl-3.0-or-later.
 */
#include <string.h>
#include <time.h>
#include <sys/time.h>

#include <emscripten.h>

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_memory.h>
#include <furi_hal_sd.h>
#include <toolbox/version.h>

#include "wasm_hw_state.h"

WasmHwState wasm_hw_state = {
    .battery_pct = 100,
    .usb_connected = 0,
};

WasmSpeakerLog wasm_speaker_log;

/******************* core init *******************/

void furi_hal_init_early(void) {
    furi_hal_rtc_init_early();
}

void furi_hal_deinit_early(void) {
}

void furi_hal_init(void) {
    furi_hal_rtc_init();
    furi_hal_light_init();
    furi_hal_version_init();
}

void furi_hal_switch(void* address) {
    UNUSED(address);
}

/******************* cortex *******************/

static uint32_t wasm_now_us(void) {
    return (uint32_t)(emscripten_get_now() * 1000.0);
}

void furi_hal_cortex_init_early(void) {
}

void furi_hal_cortex_delay_us(uint32_t microseconds) {
    /* busy waiting would freeze the tab and nothing here needs real timing */
    UNUSED(microseconds);
}

uint32_t furi_hal_cortex_instructions_per_microsecond(void) {
    return 64;
}

FuriHalCortexTimer furi_hal_cortex_timer_get(uint32_t timeout_us) {
    FuriHalCortexTimer timer = {.start = wasm_now_us(), .value = timeout_us};
    return timer;
}

bool furi_hal_cortex_timer_is_expired(FuriHalCortexTimer cortex_timer) {
    return (wasm_now_us() - cortex_timer.start) >= cortex_timer.value;
}

void furi_hal_cortex_timer_wait(FuriHalCortexTimer cortex_timer) {
    UNUSED(cortex_timer);
}

/******************* clock, bus, debug, interrupts *******************/

void furi_hal_clock_init_early(void) {
}
void furi_hal_clock_deinit_early(void) {
}
void furi_hal_clock_init(void) {
}
void furi_hal_clock_suspend_tick(void) {
}
void furi_hal_clock_resume_tick(void) {
}

void furi_hal_bus_init_early(void) {
}
void furi_hal_bus_deinit_early(void) {
}
void furi_hal_bus_enable(FuriHalBus bus) {
    UNUSED(bus);
}
void furi_hal_bus_reset(FuriHalBus bus) {
    UNUSED(bus);
}
void furi_hal_bus_disable(FuriHalBus bus) {
    UNUSED(bus);
}
bool furi_hal_bus_is_enabled(FuriHalBus bus) {
    UNUSED(bus);
    return true;
}

void furi_hal_debug_enable(void) {
}
void furi_hal_debug_disable(void) {
}
bool furi_hal_debug_is_gdb_session_active(void) {
    return false;
}

void furi_hal_interrupt_init(void) {
}
const char* furi_hal_interrupt_get_name(uint8_t exception_number) {
    UNUSED(exception_number);
    return "js";
}
uint32_t furi_hal_interrupt_get_time_in_isr_total(void) {
    return 0;
}

/******************* memory pool (sram2 on the device) *******************/

void furi_hal_memory_init(void) {
}
void* furi_hal_memory_alloc(size_t size) {
    UNUSED(size);
    return NULL;
}
size_t furi_hal_memory_get_free(void) {
    return 0;
}
size_t furi_hal_memory_max_pool_block(void) {
    return 0;
}

/******************* random *******************/

static uint32_t wasm_random_state = 0;

void furi_hal_random_init(void) {
}

uint32_t furi_hal_random_get(void) {
    if(wasm_random_state == 0) {
        wasm_random_state = (uint32_t)(emscripten_random() * 4294967295.0) | 1u;
    }
    /* xorshift32, reseeded from the browser now and then */
    uint32_t x = wasm_random_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    wasm_random_state = x;
    if((x & 0xff) == 0) {
        wasm_random_state ^= (uint32_t)(emscripten_random() * 4294967295.0);
        if(wasm_random_state == 0) wasm_random_state = 1;
    }
    return x;
}

void furi_hal_random_fill_buf(uint8_t* buf, uint32_t len) {
    for(uint32_t i = 0; i < len; i++) {
        buf[i] = (uint8_t)furi_hal_random_get();
    }
}

/******************* crypto (secure enclave) *******************/

void furi_hal_crypto_init(void) {
}

bool furi_hal_crypto_enclave_verify(uint8_t* keys_nb, uint8_t* valid_keys_nb) {
    /* there is no enclave: report it as empty but consistent so the desktop boots */
    if(keys_nb) *keys_nb = 0;
    if(valid_keys_nb) *valid_keys_nb = 0;
    return true;
}

bool furi_hal_crypto_enclave_ensure_key(uint8_t key_slot) {
    UNUSED(key_slot);
    return false;
}

bool furi_hal_crypto_enclave_load_key(uint8_t slot, const uint8_t* iv) {
    UNUSED(slot);
    UNUSED(iv);
    return false;
}

bool furi_hal_crypto_enclave_unload_key(uint8_t slot) {
    UNUSED(slot);
    return false;
}

bool furi_hal_crypto_encrypt(const uint8_t* input, uint8_t* output, size_t size) {
    UNUSED(input);
    UNUSED(output);
    UNUSED(size);
    return false;
}

bool furi_hal_crypto_decrypt(const uint8_t* input, uint8_t* output, size_t size) {
    UNUSED(input);
    UNUSED(output);
    UNUSED(size);
    return false;
}

/******************* os *******************/

void furi_hal_os_init(void) {
}

/******************* sd card presence (data lives in storage_ext_posix.c) *******************/

void furi_hal_sd_presence_init(void) {
}

bool furi_hal_sd_is_present(void) {
    return true;
}

uint8_t furi_hal_sd_max_mount_retry_count(void) {
    return 1;
}

FuriStatus furi_hal_sd_init(bool power_reset) {
    UNUSED(power_reset);
    return FuriStatusOk;
}

FuriStatus furi_hal_sd_read_blocks(uint32_t* buff, uint32_t sector, uint32_t count) {
    UNUSED(buff);
    UNUSED(sector);
    UNUSED(count);
    return FuriStatusError;
}

FuriStatus furi_hal_sd_write_blocks(const uint32_t* buff, uint32_t sector, uint32_t count) {
    UNUSED(buff);
    UNUSED(sector);
    UNUSED(count);
    return FuriStatusError;
}

FuriStatus furi_hal_sd_info(FuriHalSdInfo* info) {
    memset(info, 0, sizeof(FuriHalSdInfo));
    info->capacity = 8ULL * 1024 * 1024 * 1024;
    info->block_size = 512;
    info->logical_block_count = (uint32_t)(info->capacity / 512);
    info->logical_block_size = 512;
    info->manufacturer_id = 0x00;
    memcpy(info->oem_id, "JS", 3);
    memcpy(info->product_name, "WASM ", 6);
    info->product_revision_major = 1;
    info->product_revision_minor = 0;
    info->product_serial_number = 0x20260929;
    info->manufacturing_month = 9;
    info->manufacturing_year = 2026;
    return FuriStatusOk;
}

FuriStatus furi_hal_sd_get_card_state(void) {
    return FuriStatusOk;
}

/******************* region *******************/

static const FuriHalRegion wasm_region_none = {
    .country_code = "--",
    .bands_count = 0,
};

void furi_hal_region_init(void) {
}

const FuriHalRegion* furi_hal_region_get(void) {
    return &wasm_region_none;
}

void furi_hal_region_set(FuriHalRegion* region) {
    UNUSED(region);
}

bool furi_hal_region_is_provisioned(void) {
    return false;
}

const char* furi_hal_region_get_name(void) {
    return "--";
}

bool furi_hal_region_is_frequency_allowed(uint32_t frequency) {
    UNUSED(frequency);
    return false;
}

const FuriHalRegionBand* furi_hal_region_get_band(uint32_t frequency) {
    UNUSED(frequency);
    return NULL;
}

/******************* light: status led + lcd backlight *******************/

void furi_hal_light_init(void) {
    wasm_hw_state.backlight = 0xff;
}

void furi_hal_light_set(Light light, uint8_t value) {
    if(light & LightRed) wasm_hw_state.red = value;
    if(light & LightGreen) wasm_hw_state.green = value;
    if(light & LightBlue) wasm_hw_state.blue = value;
    if(light & LightBacklight) wasm_hw_state.backlight = value;
    wasm_hw_state.light_seq++;
}

void furi_hal_light_blink_start(Light light, uint8_t brightness, uint16_t on_time, uint16_t period) {
    wasm_hw_state.blink_light = (uint8_t)light;
    wasm_hw_state.blink_brightness = brightness;
    wasm_hw_state.blink_on_ms = on_time;
    wasm_hw_state.blink_period_ms = period;
    wasm_hw_state.blink_active = 1;
    wasm_hw_state.light_seq++;
}

void furi_hal_light_blink_stop(void) {
    wasm_hw_state.blink_active = 0;
    wasm_hw_state.light_seq++;
}

void furi_hal_light_blink_set_color(Light light) {
    wasm_hw_state.blink_light = (uint8_t)light;
    wasm_hw_state.light_seq++;
}

void furi_hal_light_sequence(const char* sequence) {
    UNUSED(sequence);
}

/******************* vibro *******************/

void furi_hal_vibro_init(void) {
}

void furi_hal_vibro_on(bool value) {
    wasm_hw_state.vibro = value ? 1 : 0;
    wasm_hw_state.light_seq++;
}

/******************* speaker *******************/

static FuriThreadId wasm_speaker_owner = NULL;

void furi_hal_speaker_init(void) {
}

void furi_hal_speaker_deinit(void) {
}

bool furi_hal_speaker_acquire(uint32_t timeout) {
    uint32_t start = furi_get_tick();
    while(wasm_speaker_owner != NULL) {
        if(furi_get_tick() - start >= timeout) return false;
        furi_delay_tick(1);
    }
    wasm_speaker_owner = furi_thread_get_current_id();
    return true;
}

void furi_hal_speaker_release(void) {
    furi_hal_speaker_stop();
    wasm_speaker_owner = NULL;
}

bool furi_hal_speaker_is_mine(void) {
    return wasm_speaker_owner != NULL && wasm_speaker_owner == furi_thread_get_current_id();
}

static void wasm_speaker_set(float frequency, float volume) {
    wasm_hw_state.speaker_frequency = frequency;
    wasm_hw_state.speaker_volume = volume;
    wasm_hw_state.speaker_seq++;

    WasmSpeakerEvent* event =
        &wasm_speaker_log.events[wasm_speaker_log.count % WASM_SPEAKER_LOG_SIZE];
    event->tick = furi_get_tick();
    event->frequency = frequency;
    event->volume = volume;
    wasm_speaker_log.count++;
}

void furi_hal_speaker_start(float frequency, float volume) {
    wasm_speaker_set(frequency, volume);
}

void furi_hal_speaker_set_volume(float volume) {
    wasm_speaker_set(wasm_hw_state.speaker_frequency, volume);
}

void furi_hal_speaker_stop(void) {
    /* release stops again, one event is enough */
    if(wasm_hw_state.speaker_frequency == 0 && wasm_hw_state.speaker_volume == 0) return;
    wasm_speaker_set(0, 0);
}

/******************* power: a healthy battery that never runs out *******************/

EM_JS(void, wasm_js_power_event, (int event), {
    if(Module["onFlipperPower"]) Module["onFlipperPower"](event === 0 ? "off" : "reset");
});

static uint16_t wasm_insomnia = 0;

void furi_hal_power_init(void) {
}

bool furi_hal_power_gauge_is_ok(void) {
    return true;
}

bool furi_hal_power_is_shutdown_requested(void) {
    return false;
}

uint16_t furi_hal_power_insomnia_level(void) {
    return wasm_insomnia;
}

void furi_hal_power_insomnia_enter(void) {
    wasm_insomnia++;
}

void furi_hal_power_insomnia_exit(void) {
    if(wasm_insomnia) wasm_insomnia--;
}

bool furi_hal_power_sleep_available(void) {
    return false;
}

void furi_hal_power_sleep(void) {
}

uint8_t furi_hal_power_get_pct(void) {
    return wasm_hw_state.battery_pct;
}

uint8_t furi_hal_power_get_bat_health_pct(void) {
    return 100;
}

bool furi_hal_power_is_charging(void) {
    return wasm_hw_state.usb_connected && wasm_hw_state.battery_pct < 100;
}

bool furi_hal_power_is_charging_done(void) {
    return wasm_hw_state.usb_connected && wasm_hw_state.battery_pct >= 100;
}

void furi_hal_power_shutdown(void) {
    furi_hal_power_off();
}

void furi_hal_power_off(void) {
    wasm_js_power_event(0);
}

FURI_NORETURN void furi_hal_power_reset(void) {
    wasm_js_power_event(1);
    furi_crash("Reboot");
}

bool furi_hal_power_enable_otg(void) {
    return false;
}

void furi_hal_power_disable_otg(void) {
}

bool furi_hal_power_check_otg_fault(void) {
    return false;
}

void furi_hal_power_check_otg_status(void) {
}

bool furi_hal_power_is_otg_enabled(void) {
    return false;
}

float furi_hal_power_get_battery_charge_voltage_limit(void) {
    return 4.208f;
}

void furi_hal_power_set_battery_charge_voltage_limit(float voltage) {
    UNUSED(voltage);
}

uint32_t furi_hal_power_get_battery_remaining_capacity(void) {
    return 2100u * wasm_hw_state.battery_pct / 100u;
}

uint32_t furi_hal_power_get_battery_full_capacity(void) {
    return 2100;
}

uint32_t furi_hal_power_get_battery_design_capacity(void) {
    return 2100;
}

float furi_hal_power_get_battery_voltage(FuriHalPowerIC ic) {
    UNUSED(ic);
    return 3.6f + 0.6f * (float)wasm_hw_state.battery_pct / 100.0f;
}

float furi_hal_power_get_battery_current(FuriHalPowerIC ic) {
    UNUSED(ic);
    return wasm_hw_state.usb_connected ? 0.2f : -0.02f;
}

float furi_hal_power_get_battery_temperature(FuriHalPowerIC ic) {
    UNUSED(ic);
    return 25.0f;
}

float furi_hal_power_get_usb_voltage(void) {
    return wasm_hw_state.usb_connected ? 5.0f : 0.0f;
}

void furi_hal_power_enable_external_3_3v(void) {
}

void furi_hal_power_disable_external_3_3v(void) {
}

void furi_hal_power_suppress_charge_enter(void) {
}

void furi_hal_power_suppress_charge_exit(void) {
}

void furi_hal_power_info_get(PropertyValueCallback out, char sep, void* context) {
    UNUSED(out);
    UNUSED(sep);
    UNUSED(context);
}

void furi_hal_power_debug_get(PropertyValueCallback out, void* context) {
    UNUSED(out);
    UNUSED(context);
}

/******************* info *******************/

void furi_hal_info_get_api_version(uint16_t* major, uint16_t* minor) {
    *major = 87;
    *minor = 1;
}

void furi_hal_info_get(PropertyValueCallback out, char sep, void* context) {
    UNUSED(out);
    UNUSED(sep);
    UNUSED(context);
}

/******************* bluetooth: no radio core *******************/

bool furi_hal_bt_is_alive(void) {
    return false;
}

bool furi_hal_bt_is_active(void) {
    return false;
}

bool furi_hal_bt_is_gatt_gap_supported(void) {
    return false;
}

FuriHalBtStack furi_hal_bt_get_radio_stack(void) {
    return FuriHalBtStackUnknown;
}

/******************* spi / i2c: nothing on the buses *******************/

FuriHalSpiBus furi_hal_spi_bus_r = {0};
FuriHalSpiBus furi_hal_spi_bus_d = {0};

const FuriHalSpiBusHandle furi_hal_spi_bus_handle_subghz = {.bus = &furi_hal_spi_bus_r};
const FuriHalSpiBusHandle furi_hal_spi_bus_handle_nfc = {.bus = &furi_hal_spi_bus_r};
const FuriHalSpiBusHandle furi_hal_spi_bus_handle_external = {.bus = &furi_hal_spi_bus_r};
const FuriHalSpiBusHandle furi_hal_spi_bus_handle_display = {.bus = &furi_hal_spi_bus_d};
const FuriHalSpiBusHandle furi_hal_spi_bus_handle_sd_fast = {.bus = &furi_hal_spi_bus_d};
const FuriHalSpiBusHandle furi_hal_spi_bus_handle_sd_slow = {.bus = &furi_hal_spi_bus_d};

void furi_hal_spi_config_init_early(void) {
}
void furi_hal_spi_config_deinit_early(void) {
}
void furi_hal_spi_config_init(void) {
}
void furi_hal_spi_dma_init(void) {
}
void furi_hal_spi_bus_init(FuriHalSpiBus* bus) {
    UNUSED(bus);
}
void furi_hal_spi_bus_deinit(FuriHalSpiBus* bus) {
    UNUSED(bus);
}
void furi_hal_spi_bus_handle_init(const FuriHalSpiBusHandle* handle) {
    UNUSED(handle);
}
void furi_hal_spi_bus_handle_deinit(const FuriHalSpiBusHandle* handle) {
    UNUSED(handle);
}
void furi_hal_spi_acquire(const FuriHalSpiBusHandle* handle) {
    UNUSED(handle);
}
void furi_hal_spi_release(const FuriHalSpiBusHandle* handle) {
    UNUSED(handle);
}
bool furi_hal_spi_bus_rx(
    const FuriHalSpiBusHandle* handle,
    uint8_t* buffer,
    size_t size,
    uint32_t timeout) {
    UNUSED(handle);
    UNUSED(timeout);
    memset(buffer, 0xff, size);
    return true;
}
bool furi_hal_spi_bus_tx(
    const FuriHalSpiBusHandle* handle,
    const uint8_t* buffer,
    size_t size,
    uint32_t timeout) {
    UNUSED(handle);
    UNUSED(buffer);
    UNUSED(size);
    UNUSED(timeout);
    return true;
}
bool furi_hal_spi_bus_trx(
    const FuriHalSpiBusHandle* handle,
    const uint8_t* tx_buffer,
    uint8_t* rx_buffer,
    size_t size,
    uint32_t timeout) {
    UNUSED(handle);
    UNUSED(tx_buffer);
    UNUSED(timeout);
    if(rx_buffer) memset(rx_buffer, 0xff, size);
    return true;
}

FuriHalI2cBus furi_hal_i2c_bus_power = {0};
FuriHalI2cBus furi_hal_i2c_bus_external = {0};
const FuriHalI2cBusHandle furi_hal_i2c_handle_power = {.bus = &furi_hal_i2c_bus_power};
const FuriHalI2cBusHandle furi_hal_i2c_handle_external = {.bus = &furi_hal_i2c_bus_external};

void furi_hal_i2c_init_early(void) {
}
void furi_hal_i2c_deinit_early(void) {
}
void furi_hal_i2c_init(void) {
}
void furi_hal_i2c_acquire(const FuriHalI2cBusHandle* handle) {
    UNUSED(handle);
}
void furi_hal_i2c_release(const FuriHalI2cBusHandle* handle) {
    UNUSED(handle);
}

/******************* version: an f7b9c6 white unit *******************/

static char wasm_device_name[FURI_HAL_VERSION_DEVICE_NAME_LENGTH] = "Flipper Browser";
static char wasm_name[FURI_HAL_VERSION_ARRAY_NAME_LENGTH] = "Browser";
static const uint8_t wasm_uid[8] = {0x46, 0x5a, 0x57, 0x41, 0x53, 0x4d, 0x26, 0x09};
static const uint8_t wasm_ble_mac[6] = {0x80, 0xe1, 0x26, 0x00, 0x57, 0x41};

void furi_hal_version_init(void) {
}

FuriHalVersionOtpVersion furi_hal_version_get_otp_version(void) {
    return FuriHalVersionOtpVersion2;
}

uint8_t furi_hal_version_get_hw_version(void) {
    return 12;
}

uint8_t furi_hal_version_get_hw_target(void) {
    return 7;
}

uint8_t furi_hal_version_get_hw_body(void) {
    return 9;
}

FuriHalVersionColor furi_hal_version_get_hw_color(void) {
    return FuriHalVersionColorWhite;
}

uint8_t furi_hal_version_get_hw_connect(void) {
    return 6;
}

FuriHalVersionRegion furi_hal_version_get_hw_region(void) {
    return FuriHalVersionRegionUsCaAu;
}

const char* furi_hal_version_get_hw_region_name(void) {
    return "R02";
}

FuriHalVersionDisplay furi_hal_version_get_hw_display(void) {
    return FuriHalVersionDisplayErc;
}

uint32_t furi_hal_version_get_hw_timestamp(void) {
    return 1759104000;
}

const char* furi_hal_version_get_name_ptr(void) {
    return wasm_name;
}

const char* furi_hal_version_get_device_name_ptr(void) {
    return wasm_device_name;
}

const char* furi_hal_version_get_ble_local_device_name_ptr(void) {
    return wasm_device_name;
}

const uint8_t* furi_hal_version_get_ble_mac(void) {
    return wasm_ble_mac;
}

const struct Version* furi_hal_version_get_firmware_version(void) {
    return version_get();
}

size_t furi_hal_version_uid_size(void) {
    return sizeof(wasm_uid);
}

const uint8_t* furi_hal_version_uid(void) {
    return wasm_uid;
}

EMSCRIPTEN_KEEPALIVE void flipper_set_name(const char* name) {
    if(!name || !name[0]) return;
    snprintf(wasm_name, sizeof(wasm_name), "%s", name);
    snprintf(wasm_device_name, sizeof(wasm_device_name), "Flipper %s", wasm_name);
}
