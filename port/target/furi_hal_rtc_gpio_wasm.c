/*
 * rtc, gpio and pin resources for the webassembly target.
 * the rtc follows the browser clock (plus any offset set from settings);
 * the six buttons are real gpio pins as far as the input service can tell.
 * gpl-3.0-or-later.
 */
#include <string.h>
#include <strings.h>
#include <time.h>

#include <emscripten.h>

#include <furi.h>
#include <furi_hal.h>

/******************* pins *******************/

#define PIN(n) ((uint16_t)(1u << (n)))

const GpioPin gpio_swdio = {.port = WasmGpioPortA, .pin = PIN(13)};
const GpioPin gpio_swclk = {.port = WasmGpioPortA, .pin = PIN(14)};
const GpioPin gpio_vibro = {.port = WasmGpioPortA, .pin = PIN(8)};
const GpioPin gpio_ibutton = {.port = WasmGpioPortB, .pin = PIN(14)};
const GpioPin gpio_cc1101_g0 = {.port = WasmGpioPortA, .pin = PIN(1)};
const GpioPin gpio_rf_sw_0 = {.port = WasmGpioPortC, .pin = PIN(4)};
const GpioPin gpio_subghz_cs = {.port = WasmGpioPortD, .pin = PIN(0)};
const GpioPin gpio_display_cs = {.port = WasmGpioPortC, .pin = PIN(11)};
const GpioPin gpio_display_rst_n = {.port = WasmGpioPortB, .pin = PIN(0)};
const GpioPin gpio_display_di = {.port = WasmGpioPortB, .pin = PIN(1)};
const GpioPin gpio_sdcard_cs = {.port = WasmGpioPortC, .pin = PIN(12)};
const GpioPin gpio_sdcard_cd = {.port = WasmGpioPortC, .pin = PIN(10)};
const GpioPin gpio_nfc_cs = {.port = WasmGpioPortE, .pin = PIN(4)};
const GpioPin gpio_button_up = {.port = WasmGpioPortB, .pin = PIN(10)};
const GpioPin gpio_button_down = {.port = WasmGpioPortC, .pin = PIN(6)};
const GpioPin gpio_button_right = {.port = WasmGpioPortB, .pin = PIN(12)};
const GpioPin gpio_button_left = {.port = WasmGpioPortB, .pin = PIN(11)};
const GpioPin gpio_button_ok = {.port = WasmGpioPortH, .pin = PIN(3)};
const GpioPin gpio_button_back = {.port = WasmGpioPortC, .pin = PIN(13)};
const GpioPin gpio_spi_d_miso = {.port = WasmGpioPortC, .pin = PIN(2)};
const GpioPin gpio_spi_d_mosi = {.port = WasmGpioPortB, .pin = PIN(15)};
const GpioPin gpio_spi_d_sck = {.port = WasmGpioPortD, .pin = PIN(1)};
const GpioPin gpio_spi_r_miso = {.port = WasmGpioPortB, .pin = PIN(4)};
const GpioPin gpio_spi_r_mosi = {.port = WasmGpioPortB, .pin = PIN(5)};
const GpioPin gpio_spi_r_sck = {.port = WasmGpioPortA, .pin = PIN(5)};
const GpioPin gpio_ext_pc0 = {.port = WasmGpioPortC, .pin = PIN(0)};
const GpioPin gpio_ext_pc1 = {.port = WasmGpioPortC, .pin = PIN(1)};
const GpioPin gpio_ext_pc3 = {.port = WasmGpioPortC, .pin = PIN(3)};
const GpioPin gpio_ext_pb2 = {.port = WasmGpioPortB, .pin = PIN(2)};
const GpioPin gpio_ext_pb3 = {.port = WasmGpioPortB, .pin = PIN(3)};
const GpioPin gpio_ext_pa4 = {.port = WasmGpioPortA, .pin = PIN(4)};
const GpioPin gpio_ext_pa6 = {.port = WasmGpioPortA, .pin = PIN(6)};
const GpioPin gpio_ext_pa7 = {.port = WasmGpioPortA, .pin = PIN(7)};
const GpioPin gpio_nfc_irq_rfid_pull = {.port = WasmGpioPortA, .pin = PIN(2)};
const GpioPin gpio_rfid_carrier_out = {.port = WasmGpioPortB, .pin = PIN(13)};
const GpioPin gpio_rfid_data_in = {.port = WasmGpioPortC, .pin = PIN(5)};
const GpioPin gpio_rfid_carrier = {.port = WasmGpioPortA, .pin = PIN(15)};
const GpioPin gpio_infrared_rx = {.port = WasmGpioPortA, .pin = PIN(0)};
const GpioPin gpio_infrared_tx = {.port = WasmGpioPortB, .pin = PIN(9)};
const GpioPin gpio_usart_tx = {.port = WasmGpioPortB, .pin = PIN(6)};
const GpioPin gpio_usart_rx = {.port = WasmGpioPortB, .pin = PIN(7)};
const GpioPin gpio_i2c_power_sda = {.port = WasmGpioPortA, .pin = PIN(10)};
const GpioPin gpio_i2c_power_scl = {.port = WasmGpioPortA, .pin = PIN(9)};
const GpioPin gpio_speaker = {.port = WasmGpioPortB, .pin = PIN(8)};
const GpioPin gpio_periph_power = {.port = WasmGpioPortA, .pin = PIN(3)};
const GpioPin gpio_usb_dm = {.port = WasmGpioPortA, .pin = PIN(11)};
const GpioPin gpio_usb_dp = {.port = WasmGpioPortA, .pin = PIN(12)};

const InputPin input_pins[] = {
    {.gpio = &gpio_button_up, .key = InputKeyUp, .inverted = true, .name = "Up"},
    {.gpio = &gpio_button_down, .key = InputKeyDown, .inverted = true, .name = "Down"},
    {.gpio = &gpio_button_right, .key = InputKeyRight, .inverted = true, .name = "Right"},
    {.gpio = &gpio_button_left, .key = InputKeyLeft, .inverted = true, .name = "Left"},
    {.gpio = &gpio_button_ok, .key = InputKeyOk, .inverted = false, .name = "OK"},
    {.gpio = &gpio_button_back, .key = InputKeyBack, .inverted = true, .name = "Back"},
};

const size_t input_pins_count = COUNT_OF(input_pins);

const GpioPinRecord gpio_pins[] = {
    {.pin = &gpio_ext_pa7, .name = "PA7", .channel = FuriHalAdcChannel12, .number = 2},
    {.pin = &gpio_ext_pa6, .name = "PA6", .channel = FuriHalAdcChannel11, .number = 3},
    {.pin = &gpio_ext_pa4, .name = "PA4", .channel = FuriHalAdcChannel9, .number = 4},
    {.pin = &gpio_ext_pb3, .name = "PB3", .channel = FuriHalAdcChannelNone, .number = 5},
    {.pin = &gpio_ext_pb2, .name = "PB2", .channel = FuriHalAdcChannelNone, .number = 6},
    {.pin = &gpio_ext_pc3, .name = "PC3", .channel = FuriHalAdcChannel4, .number = 7},
    {.pin = &gpio_swclk, .name = "PA14", .channel = FuriHalAdcChannelNone, .number = 10, .debug = true},
    {.pin = &gpio_swdio, .name = "PA13", .channel = FuriHalAdcChannelNone, .number = 12, .debug = true},
    {.pin = &gpio_usart_tx, .name = "PB6", .channel = FuriHalAdcChannelNone, .number = 13, .debug = true},
    {.pin = &gpio_usart_rx, .name = "PB7", .channel = FuriHalAdcChannelNone, .number = 14, .debug = true},
    {.pin = &gpio_ext_pc1, .name = "PC1", .channel = FuriHalAdcChannel2, .number = 15},
    {.pin = &gpio_ext_pc0, .name = "PC0", .channel = FuriHalAdcChannel1, .number = 16},
    {.pin = &gpio_ibutton, .name = "PB14", .channel = FuriHalAdcChannelNone, .number = 17, .debug = true},
};

const size_t gpio_pins_count = COUNT_OF(gpio_pins);

void furi_hal_resources_init_early(void) {
    /* idle button levels: pulled up (active low) except ok */
    for(size_t i = 0; i < input_pins_count; i++) {
        furi_hal_gpio_write(input_pins[i].gpio, input_pins[i].inverted);
    }
}

void furi_hal_resources_deinit_early(void) {
}

void furi_hal_resources_init(void) {
}

int32_t furi_hal_resources_get_ext_pin_number(const GpioPin* gpio) {
    for(size_t i = 0; i < gpio_pins_count; i++) {
        if(gpio_pins[i].pin == gpio) return gpio_pins[i].number;
    }
    return -1;
}

const GpioPinRecord* furi_hal_resources_pin_by_name(const char* name) {
    for(size_t i = 0; i < gpio_pins_count; i++) {
        if(strcasecmp(gpio_pins[i].name, name) == 0) return &gpio_pins[i];
    }
    return NULL;
}

const GpioPinRecord* furi_hal_resources_pin_by_number(uint8_t number) {
    for(size_t i = 0; i < gpio_pins_count; i++) {
        if(gpio_pins[i].number == number) return &gpio_pins[i];
    }
    return NULL;
}

/******************* gpio *******************/

volatile uint16_t wasm_gpio_level[WasmGpioPortCount];
static volatile GpioInterrupt gpio_interrupt[GPIO_NUMBER];
/* pins whose interrupt is let through, like the exti mask register */
static volatile uint16_t gpio_interrupt_mask = 0;

static uint8_t gpio_line(const GpioPin* gpio) {
    return (uint8_t)__builtin_ctz(gpio->pin);
}

void furi_hal_gpio_init_simple(const GpioPin* gpio, const GpioMode mode) {
    UNUSED(gpio);
    UNUSED(mode);
}

void furi_hal_gpio_init(
    const GpioPin* gpio,
    const GpioMode mode,
    const GpioPull pull,
    const GpioSpeed speed) {
    UNUSED(gpio);
    UNUSED(mode);
    UNUSED(pull);
    UNUSED(speed);
}

void furi_hal_gpio_init_ex(
    const GpioPin* gpio,
    const GpioMode mode,
    const GpioPull pull,
    const GpioSpeed speed,
    const GpioAltFn alt_fn) {
    UNUSED(gpio);
    UNUSED(mode);
    UNUSED(pull);
    UNUSED(speed);
    UNUSED(alt_fn);
}

void furi_hal_gpio_add_int_callback(const GpioPin* gpio, GpioExtiCallback cb, void* ctx) {
    uint8_t line = gpio_line(gpio);
    FURI_CRITICAL_ENTER();
    gpio_interrupt[line].callback = cb;
    gpio_interrupt[line].context = ctx;
    gpio_interrupt_mask |= gpio->pin;
    FURI_CRITICAL_EXIT();
}

void furi_hal_gpio_enable_int_callback(const GpioPin* gpio) {
    FURI_CRITICAL_ENTER();
    gpio_interrupt_mask |= gpio->pin;
    FURI_CRITICAL_EXIT();
}

void furi_hal_gpio_disable_int_callback(const GpioPin* gpio) {
    FURI_CRITICAL_ENTER();
    gpio_interrupt_mask &= ~gpio->pin;
    FURI_CRITICAL_EXIT();
}

void furi_hal_gpio_remove_int_callback(const GpioPin* gpio) {
    uint8_t line = gpio_line(gpio);
    FURI_CRITICAL_ENTER();
    gpio_interrupt_mask &= ~gpio->pin;
    gpio_interrupt[line].callback = NULL;
    gpio_interrupt[line].context = NULL;
    FURI_CRITICAL_EXIT();
}

void wasm_gpio_fire_interrupt(const GpioPin* gpio) {
    uint8_t line = gpio_line(gpio);
    GpioExtiCallback callback = gpio_interrupt[line].callback;
    if(callback && (gpio_interrupt_mask & gpio->pin)) callback(gpio_interrupt[line].context);
}

/******************* rtc *******************/

#define RTC_DATE_FORMAT_DEFAULT FuriHalRtcLocaleDateFormatYMD

static uint32_t rtc_registers[FuriHalRtcRegisterMAX];
/* bumps when something worth keeping across reloads changes */
static uint32_t rtc_backup_seq = 0;
static uint8_t rtc_log_level = 0; /* FuriLogLevelDefault */
static FuriHalRtcLogDevice rtc_log_device = FuriHalRtcLogDeviceUsart;
static FuriHalRtcLogBaudRate rtc_log_baud = FuriHalRtcLogBaudRate230400;
static uint32_t rtc_flags = 0;
static FuriHalRtcBootMode rtc_boot_mode = FuriHalRtcBootModeNormal;
static FuriHalRtcHeapTrackMode rtc_heap_track = FuriHalRtcHeapTrackModeNone;
static FuriHalRtcLocaleUnits rtc_units = FuriHalRtcLocaleUnitsMetric;
static FuriHalRtcLocaleTimeFormat rtc_time_format = FuriHalRtcLocaleTimeFormat24h;
static FuriHalRtcLocaleDateFormat rtc_date_format = RTC_DATE_FORMAT_DEFAULT;
static int64_t rtc_offset_seconds = 0;
static DateTime rtc_alarm; /* only the time of day, like alarm a of the device */
static bool rtc_alarm_enabled = false;
static int64_t rtc_alarm_checked = 0; /* clock time up to which the alarm was handled */
static FuriHalRtcAlarmCallback rtc_alarm_callback = NULL;
static void* rtc_alarm_context = NULL;

void furi_hal_rtc_init_early(void) {
    furi_hal_resources_init_early();
}

void furi_hal_rtc_deinit_early(void) {
}

void furi_hal_rtc_init(void) {
    if(rtc_log_level) furi_log_set_level(rtc_log_level);
}

void furi_hal_rtc_prepare_for_shutdown(void) {
}

void furi_hal_rtc_sync_shadow(void) {
}

/* the settings below live in the system register on the device. the clock and its
 * alarm are not backup registers, a factory reset keeps them there too */
void furi_hal_rtc_reset_registers(void) {
    memset(rtc_registers, 0, sizeof(rtc_registers));
    rtc_log_level = 0;
    rtc_log_device = FuriHalRtcLogDeviceUsart;
    rtc_log_baud = FuriHalRtcLogBaudRate230400;
    rtc_flags = 0;
    rtc_boot_mode = FuriHalRtcBootModeNormal;
    rtc_heap_track = FuriHalRtcHeapTrackModeNone;
    rtc_units = FuriHalRtcLocaleUnitsMetric;
    rtc_time_format = FuriHalRtcLocaleTimeFormat24h;
    rtc_date_format = RTC_DATE_FORMAT_DEFAULT;
    rtc_backup_seq++;
}

uint32_t furi_hal_rtc_get_register(FuriHalRtcRegister reg) {
    return reg < FuriHalRtcRegisterMAX ? rtc_registers[reg] : 0;
}

void furi_hal_rtc_set_register(FuriHalRtcRegister reg, uint32_t value) {
    if(reg < FuriHalRtcRegisterMAX) rtc_registers[reg] = value;
}

void furi_hal_rtc_set_log_level(uint8_t level) {
    rtc_backup_seq++;
    rtc_log_level = level;
    furi_log_set_level(level);
}

uint8_t furi_hal_rtc_get_log_level(void) {
    return rtc_log_level;
}

void furi_hal_rtc_set_log_device(FuriHalRtcLogDevice device) {
    rtc_backup_seq++;
    rtc_log_device = device;
}

FuriHalRtcLogDevice furi_hal_rtc_get_log_device(void) {
    return rtc_log_device;
}

void furi_hal_rtc_set_log_baud_rate(FuriHalRtcLogBaudRate baud_rate) {
    rtc_backup_seq++;
    rtc_log_baud = baud_rate;
}

FuriHalRtcLogBaudRate furi_hal_rtc_get_log_baud_rate(void) {
    return rtc_log_baud;
}

void furi_hal_rtc_set_flag(FuriHalRtcFlag flag) {
    rtc_backup_seq++;
    rtc_flags |= flag;
}

void furi_hal_rtc_reset_flag(FuriHalRtcFlag flag) {
    rtc_backup_seq++;
    rtc_flags &= ~flag;
}

bool furi_hal_rtc_is_flag_set(FuriHalRtcFlag flag) {
    return (rtc_flags & flag) != 0;
}

void furi_hal_rtc_set_boot_mode(FuriHalRtcBootMode mode) {
    rtc_boot_mode = mode;
}

FuriHalRtcBootMode furi_hal_rtc_get_boot_mode(void) {
    return rtc_boot_mode;
}

void furi_hal_rtc_set_heap_track_mode(FuriHalRtcHeapTrackMode mode) {
    rtc_backup_seq++;
    rtc_heap_track = mode;
}

FuriHalRtcHeapTrackMode furi_hal_rtc_get_heap_track_mode(void) {
    return rtc_heap_track;
}

void furi_hal_rtc_set_locale_units(FuriHalRtcLocaleUnits value) {
    rtc_backup_seq++;
    rtc_units = value;
}

FuriHalRtcLocaleUnits furi_hal_rtc_get_locale_units(void) {
    return rtc_units;
}

void furi_hal_rtc_set_locale_timeformat(FuriHalRtcLocaleTimeFormat value) {
    rtc_backup_seq++;
    rtc_time_format = value;
}

FuriHalRtcLocaleTimeFormat furi_hal_rtc_get_locale_timeformat(void) {
    return rtc_time_format;
}

void furi_hal_rtc_set_locale_dateformat(FuriHalRtcLocaleDateFormat value) {
    rtc_backup_seq++;
    rtc_date_format = value;
}

FuriHalRtcLocaleDateFormat furi_hal_rtc_get_locale_dateformat(void) {
    return rtc_date_format;
}

static int64_t rtc_local_now(void) {
    time_t now = time(NULL);
    struct tm local;
    localtime_r(&now, &local);
    /* the device keeps local wall time in the rtc, treat it as if it were utc */
    return (int64_t)now + (int64_t)local.tm_gmtoff + rtc_offset_seconds;
}

void furi_hal_rtc_get_datetime(DateTime* datetime) {
    datetime_timestamp_to_datetime((uint32_t)rtc_local_now(), datetime);
}

void furi_hal_rtc_set_datetime(DateTime* datetime) {
    rtc_backup_seq++;
    int64_t wanted = datetime_datetime_to_timestamp(datetime);
    int64_t current = rtc_local_now() - rtc_offset_seconds;
    rtc_offset_seconds = wanted - current;
    rtc_alarm_checked = wanted;
}

void furi_hal_rtc_set_alarm(const DateTime* datetime, bool enabled) {
    if(datetime) {
        rtc_alarm = (DateTime){
            .hour = datetime->hour,
            .minute = datetime->minute,
            .second = datetime->second,
        };
    }
    rtc_alarm_enabled = enabled;
    rtc_alarm_checked = rtc_local_now();
    rtc_backup_seq++;
}

bool furi_hal_rtc_get_alarm(DateTime* datetime) {
    if(datetime) *datetime = rtc_alarm;
    return rtc_alarm_enabled;
}

void furi_hal_rtc_set_alarm_callback(FuriHalRtcAlarmCallback callback, void* context) {
    rtc_alarm_callback = callback;
    rtc_alarm_context = context;
    rtc_alarm_checked = rtc_local_now();
}

void furi_hal_rtc_set_fault_data(uint32_t value) {
    rtc_registers[FuriHalRtcRegisterFaultData] = value;
}

uint32_t furi_hal_rtc_get_fault_data(void) {
    return rtc_registers[FuriHalRtcRegisterFaultData];
}

void furi_hal_rtc_set_pin_fails(uint32_t value) {
    rtc_registers[FuriHalRtcRegisterPinFails] = value;
}

uint32_t furi_hal_rtc_get_pin_fails(void) {
    return rtc_registers[FuriHalRtcRegisterPinFails];
}

void furi_hal_rtc_set_pin_value(uint32_t value) {
    rtc_registers[FuriHalRtcRegisterPinValue] = value;
}

uint32_t furi_hal_rtc_get_pin_value(void) {
    return rtc_registers[FuriHalRtcRegisterPinValue];
}

uint32_t furi_hal_rtc_get_timestamp(void) {
    return (uint32_t)rtc_local_now();
}

/* the device's rtc raises the alarm interrupt every day when the clock reaches the
 * alarm's hour, minute and second. this is polled, so look at the time that went by
 * since the last poll. an alarm missed by more than this (a paused tab) is skipped */
#define RTC_ALARM_LATE_SECONDS 60
#define SECONDS_PER_DAY        (24 * 60 * 60)

void wasm_rtc_alarm_poll(void) {
    int64_t now = rtc_local_now();
    int64_t checked = rtc_alarm_checked;
    rtc_alarm_checked = now;
    if(!rtc_alarm_enabled || !rtc_alarm_callback) return;

    int32_t alarm = (rtc_alarm.hour * 60 + rtc_alarm.minute) * 60 + rtc_alarm.second;
    int32_t late = ((int32_t)(now % SECONDS_PER_DAY) - alarm + SECONDS_PER_DAY) % SECONDS_PER_DAY;
    if(late >= RTC_ALARM_LATE_SECONDS || now - late <= checked) return;

    extern void wasm_port_isr_enter(void);
    extern void wasm_port_isr_exit(void);
    wasm_port_isr_enter();
    rtc_alarm_callback(rtc_alarm_context);
    wasm_port_isr_exit();
}

/******************* backup registers across reloads *******************/

/* a reload is like the device's reset: settings kept in backup registers survive
 * (hand orientation, log level, locale, heap tracking, the clock's offset and its
 * alarm, a factory reset that waits for the next boot), while one-shot and security
 * state starts clear (boot mode, fault data, update index, the lock flag, pin value
 * and pin fails, so a pin is forgotten on reload) */
#define WASM_RTC_BACKUP_MAGIC   0x52544342u
#define WASM_RTC_BACKUP_VERSION 1u
#define WASM_RTC_KEPT_FLAGS                                                         \
    (FuriHalRtcFlagDebug | FuriHalRtcFlagHandOrient | FuriHalRtcFlagLegacySleep | \
     FuriHalRtcFlagStealthMode | FuriHalRtcFlagDetailedFilename |                 \
     FuriHalRtcFlagStorageFormatInternal)

/* values of alarm_state. backups from before the alarm was kept have a 0 there */
#define WASM_RTC_ALARM_OFF 1u
#define WASM_RTC_ALARM_ON  2u

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t flags;
    uint8_t log_level;
    uint8_t log_device;
    uint8_t log_baud;
    uint8_t heap_track;
    uint8_t units;
    uint8_t time_format;
    uint8_t date_format;
    uint8_t alarm_state;
    uint8_t alarm_hour;
    uint8_t alarm_minute;
    uint8_t alarm_second;
    uint8_t reserved;
    int64_t offset_seconds;
} WasmRtcBackup;

/* the page drops a saved backup of any other size */
_Static_assert(sizeof(WasmRtcBackup) == 32, "WasmRtcBackup size");

static WasmRtcBackup rtc_backup;

EMSCRIPTEN_KEEPALIVE uint32_t flipper_rtc_seq(void) {
    return rtc_backup_seq;
}

EMSCRIPTEN_KEEPALIVE uint32_t flipper_rtc_size(void) {
    return sizeof(WasmRtcBackup);
}

EMSCRIPTEN_KEEPALIVE const WasmRtcBackup* flipper_rtc_save(void) {
    rtc_backup = (WasmRtcBackup){
        .magic = WASM_RTC_BACKUP_MAGIC,
        .version = WASM_RTC_BACKUP_VERSION,
        .flags = rtc_flags & WASM_RTC_KEPT_FLAGS,
        .log_level = rtc_log_level,
        .log_device = (uint8_t)rtc_log_device,
        .log_baud = (uint8_t)rtc_log_baud,
        .heap_track = (uint8_t)rtc_heap_track,
        .units = (uint8_t)rtc_units,
        .time_format = (uint8_t)rtc_time_format,
        .date_format = (uint8_t)rtc_date_format,
        .alarm_state = rtc_alarm_enabled ? WASM_RTC_ALARM_ON : WASM_RTC_ALARM_OFF,
        .alarm_hour = rtc_alarm.hour,
        .alarm_minute = rtc_alarm.minute,
        .alarm_second = rtc_alarm.second,
        .offset_seconds = rtc_offset_seconds,
    };
    return &rtc_backup;
}

/* called before boot; returns false for anything that isn't a backup of ours */
EMSCRIPTEN_KEEPALIVE bool flipper_rtc_restore(const uint8_t* data, uint32_t size) {
    if(!data || size != sizeof(WasmRtcBackup)) return false;
    WasmRtcBackup backup;
    memcpy(&backup, data, sizeof(backup));
    if(backup.magic != WASM_RTC_BACKUP_MAGIC || backup.version != WASM_RTC_BACKUP_VERSION) {
        return false;
    }
    rtc_flags = backup.flags & WASM_RTC_KEPT_FLAGS;
    rtc_log_level = backup.log_level;
    rtc_log_device = (FuriHalRtcLogDevice)backup.log_device;
    rtc_log_baud = (FuriHalRtcLogBaudRate)backup.log_baud;
    rtc_heap_track = (FuriHalRtcHeapTrackMode)backup.heap_track;
    rtc_units = (FuriHalRtcLocaleUnits)backup.units;
    rtc_time_format = (FuriHalRtcLocaleTimeFormat)backup.time_format;
    rtc_date_format = (FuriHalRtcLocaleDateFormat)backup.date_format;
    rtc_offset_seconds = backup.offset_seconds;
    if(backup.alarm_state != 0) {
        rtc_alarm = (DateTime){
            .hour = backup.alarm_hour,
            .minute = backup.alarm_minute,
            .second = backup.alarm_second,
        };
        rtc_alarm_enabled = backup.alarm_state == WASM_RTC_ALARM_ON;
    }
    return true;
}
