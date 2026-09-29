/*
 * gpio for the webassembly target. pins are bits in a per-port level table;
 * javascript flips button pins and fires the matching exti callback.
 * gpl-3.0-or-later.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GPIO_NUMBER (16U)

typedef void (*GpioExtiCallback)(void* ctx);

typedef struct {
    GpioExtiCallback callback;
    void* context;
} GpioInterrupt;

typedef enum {
    GpioModeInput,
    GpioModeOutputPushPull,
    GpioModeOutputOpenDrain,
    GpioModeAltFunctionPushPull,
    GpioModeAltFunctionOpenDrain,
    GpioModeAnalog,
    GpioModeInterruptRise,
    GpioModeInterruptFall,
    GpioModeInterruptRiseFall,
    GpioModeEventRise,
    GpioModeEventFall,
    GpioModeEventRiseFall,
} GpioMode;

typedef enum {
    GpioPullNo,
    GpioPullUp,
    GpioPullDown,
} GpioPull;

typedef enum {
    GpioSpeedLow,
    GpioSpeedMedium,
    GpioSpeedHigh,
    GpioSpeedVeryHigh,
} GpioSpeed;

typedef enum {
    GpioAltFn0MCO = 0,
    GpioAltFn1TIM1 = 1,
    GpioAltFn1TIM2 = 1,
    GpioAltFn1LPTIM1 = 1,
    GpioAltFn2TIM1 = 2,
    GpioAltFn2TIM2 = 2,
    GpioAltFn3TIM1 = 3,
    GpioAltFn4I2C1 = 4,
    GpioAltFn5SPI1 = 5,
    GpioAltFn5SPI2 = 5,
    GpioAltFn6SPI2 = 6,
    GpioAltFn7USART1 = 7,
    GpioAltFn8LPUART1 = 8,
    GpioAltFn10USB = 10,
    GpioAltFn14LPTIM2 = 14,
    GpioAltFn14TIM16 = 14,
    GpioAltFn14TIM17 = 14,
    GpioAltFnUnused = 16,
} GpioAltFn;

typedef enum {
    WasmGpioPortA,
    WasmGpioPortB,
    WasmGpioPortC,
    WasmGpioPortD,
    WasmGpioPortE,
    WasmGpioPortH,
    WasmGpioPortCount,
} WasmGpioPort;

typedef struct {
    uint8_t port;
    uint16_t pin;
} GpioPin;

extern volatile uint16_t wasm_gpio_level[WasmGpioPortCount];

void furi_hal_gpio_init_simple(const GpioPin* gpio, const GpioMode mode);

void furi_hal_gpio_init(
    const GpioPin* gpio,
    const GpioMode mode,
    const GpioPull pull,
    const GpioSpeed speed);

void furi_hal_gpio_init_ex(
    const GpioPin* gpio,
    const GpioMode mode,
    const GpioPull pull,
    const GpioSpeed speed,
    const GpioAltFn alt_fn);

void furi_hal_gpio_add_int_callback(const GpioPin* gpio, GpioExtiCallback cb, void* ctx);
void furi_hal_gpio_enable_int_callback(const GpioPin* gpio);
void furi_hal_gpio_disable_int_callback(const GpioPin* gpio);
void furi_hal_gpio_remove_int_callback(const GpioPin* gpio);

static inline void furi_hal_gpio_write(const GpioPin* gpio, const bool state) {
    if(state) {
        wasm_gpio_level[gpio->port] |= gpio->pin;
    } else {
        wasm_gpio_level[gpio->port] &= (uint16_t)~gpio->pin;
    }
}

static inline bool furi_hal_gpio_read(const GpioPin* gpio) {
    return (wasm_gpio_level[gpio->port] & gpio->pin) != 0;
}

/* raise the exti line of a pin from "interrupt" context */
void wasm_gpio_fire_interrupt(const GpioPin* gpio);

#ifdef __cplusplus
}
#endif
