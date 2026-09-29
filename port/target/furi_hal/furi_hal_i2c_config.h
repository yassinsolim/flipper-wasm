/* i2c bus handles for the webassembly target: there is nothing on the bus. gpl-3.0-or-later. */
#pragma once

#include <furi_hal_i2c_types.h>

#ifdef __cplusplus
extern "C" {
#endif

extern FuriHalI2cBus furi_hal_i2c_bus_power;
extern FuriHalI2cBus furi_hal_i2c_bus_external;

extern const FuriHalI2cBusHandle furi_hal_i2c_handle_power;
extern const FuriHalI2cBusHandle furi_hal_i2c_handle_external;

#ifdef __cplusplus
}
#endif
