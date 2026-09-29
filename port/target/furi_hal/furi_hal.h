/**
 * @file furi_hal.h
 * furi hal umbrella for the webassembly target. same api surface as
 * targets/furi_hal_include/furi_hal.h, minus usb, serial and the radio stack.
 * gpl-3.0-or-later.
 */
#pragma once

#include <furi_hal_cortex.h>
#include <furi_hal_clock.h>
#include <furi_hal_adc.h>
#include <furi_hal_bus.h>
#include <furi_hal_crypto.h>
#include <furi_hal_debug.h>
#include <furi_hal_os.h>
#include <furi_hal_sd.h>
#include <furi_hal_i2c.h>
#include <furi_hal_region.h>
#include <furi_hal_resources.h>
#include <furi_hal_rtc.h>
#include <furi_hal_speaker.h>
#include <furi_hal_gpio.h>
#include <furi_hal_light.h>
#include <furi_hal_power.h>
#include <furi_hal_interrupt.h>
#include <furi_hal_version.h>
#include <furi_hal_bt.h>
#include <furi_hal_spi.h>
#include <furi_hal_flash.h>
#include <furi_hal_vibro.h>
#include <furi_hal_info.h>
#include <furi_hal_random.h>
#include <furi_hal_target_hw.h>

#ifdef __cplusplus
extern "C" {
#endif

void furi_hal_init_early(void);
void furi_hal_deinit_early(void);
void furi_hal_init(void);
void furi_hal_switch(void* address);

#ifdef __cplusplus
}
#endif
