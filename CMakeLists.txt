# flipper-wasm: the official flipper zero firmware (1.4.3) compiled to webassembly.
# gpl-3.0-or-later, like the firmware it is built from.
cmake_minimum_required(VERSION 3.20)
project(flipper_wasm C)

set(FW ${CMAKE_SOURCE_DIR}/vendor/ofw)
set(PORT ${CMAKE_SOURCE_DIR}/port)
set(GEN ${CMAKE_SOURCE_DIR}/build/generated)
set(ASSETS ${CMAKE_SOURCE_DIR}/build/assets/compiled)

option(FLIPPER_WASM_DEBUG "furi asserts, stack checks, assertions" OFF)

# ---------------------------------------------------------------- sources

set(FREERTOS_SRC
    ${FW}/lib/FreeRTOS-Kernel/tasks.c
    ${FW}/lib/FreeRTOS-Kernel/queue.c
    ${FW}/lib/FreeRTOS-Kernel/list.c
    ${FW}/lib/FreeRTOS-Kernel/timers.c
    ${FW}/lib/FreeRTOS-Kernel/event_groups.c
    ${FW}/lib/FreeRTOS-Kernel/stream_buffer.c
    ${PORT}/freertos/port.c
)

file(GLOB FURI_CORE_SRC ${FW}/furi/core/*.c)
list(REMOVE_ITEM FURI_CORE_SRC
    ${FW}/furi/core/check.c
    ${FW}/furi/core/memmgr.c
    ${FW}/furi/core/memmgr_heap.c
)
set(FURI_SRC ${FURI_CORE_SRC} ${FW}/furi/furi.c ${FW}/furi/flipper.c
    ${PORT}/furi/check_wasm.c ${PORT}/furi/memmgr_wasm.c)

file(GLOB TOOLBOX_SRC
    ${FW}/lib/toolbox/*.c
    ${FW}/lib/toolbox/stream/*.c
    ${FW}/lib/toolbox/settings_helpers/*.c
)
list(REMOVE_ITEM TOOLBOX_SRC
    ${FW}/lib/toolbox/md5_calc.c
    ${FW}/lib/toolbox/profiler.c
)
file(GLOB LIB_SRC
    ${FW}/lib/u8g2/*.c
    ${FW}/lib/flipper_format/*.c
    ${FW}/lib/datetime/*.c
    ${FW}/lib/heatshrink/heatshrink_decoder.c
    ${FW}/lib/heatshrink/heatshrink_encoder.c
)

set(APPS ${FW}/applications)
file(GLOB_RECURSE SERVICES_SRC
    ${APPS}/services/gui/*.c
    ${APPS}/services/input/*.c
    ${APPS}/services/notification/*.c
    ${APPS}/services/storage/*.c
    ${APPS}/services/dolphin/*.c
    ${APPS}/services/desktop/*.c
    ${APPS}/services/loader/*.c
    ${APPS}/services/dialogs/*.c
    ${APPS}/services/power/power_service/*.c
    ${APPS}/services/locale/*.c
)
list(FILTER SERVICES_SRC EXCLUDE REGEX ".*_cli\\.c$")
list(REMOVE_ITEM SERVICES_SRC
    ${APPS}/services/storage/storages/storage_ext.c
)

file(GLOB_RECURSE APPS_SRC
    ${APPS}/settings/about/*.c
    ${APPS}/settings/desktop_settings/*.c
    ${APPS}/settings/dolphin_passport/*.c
    ${APPS}/settings/notification_settings/*.c
    ${APPS}/settings/power_settings_app/*.c
    ${APPS}/settings/storage_settings/*.c
    ${APPS}/settings/system/*.c
    ${APPS}/settings/clock_settings/*.c
    ${APPS}/main/archive/*.c
    ${APPS}/system/snake_game/*.c
)

file(GLOB ASSETS_SRC ${ASSETS}/*.c)

set(PORT_SRC
    ${PORT}/target/furi_hal_wasm.c
    ${PORT}/target/furi_hal_rtc_gpio_wasm.c
    ${FW}/targets/f7/furi_hal/furi_hal_version_device.c
    ${PORT}/services/storage_ext_posix.c
    ${PORT}/services/wasm_apps.c
    ${PORT}/services/wasm_room_apps.c
    ${PORT}/platform/applications.c
    ${PORT}/platform/wasm_main.c
    ${GEN}/wasm_fap_icons.c
)

add_executable(flipper
    ${FREERTOS_SRC} ${FURI_SRC} ${TOOLBOX_SRC} ${LIB_SRC}
    ${SERVICES_SRC} ${APPS_SRC} ${ASSETS_SRC} ${PORT_SRC})

# ---------------------------------------------------------------- flags

target_include_directories(flipper PRIVATE
    ${PORT}/include
    ${PORT}/freertos
    ${PORT}/target
    ${PORT}/target/furi_hal
    ${PORT}/services
    ${GEN}
    ${ASSETS}
    ${FW}
    ${FW}/furi
    ${FW}/applications/services
    ${FW}/applications/main
    ${FW}/targets/furi_hal_include
    ${FW}/lib
    ${FW}/lib/FreeRTOS-Kernel/include
    ${FW}/lib/FreeRTOS-glue
    ${FW}/lib/mlib
    ${FW}/lib/u8g2
    ${FW}/lib/heatshrink
    ${FW}/lib/toolbox
    ${FW}/lib/datetime
)

target_compile_definitions(flipper PRIVATE
    FURI_WASM
    _GNU_SOURCE
    "M_MEMORY_FULL(x)=abort()"
    FW_ORIGIN_Official
    FW_CFG_default
    SRV_GUI SRV_INPUT SRV_LOADER SRV_DOLPHIN SRV_POWER SRV_LOCALE
    SRV_NOTIFICATION SRV_STORAGE SRV_DESKTOP SRV_DIALOGS
    APP_ARCHIVE APP_ABOUT APP_PASSPORT
)

if(FLIPPER_WASM_DEBUG)
    target_compile_definitions(flipper PRIVATE FURI_DEBUG)
    target_compile_options(flipper PRIVATE -O1 -g)
else()
    target_compile_definitions(flipper PRIVATE FURI_NDEBUG NDEBUG)
    target_compile_options(flipper PRIVATE -Os)
endif()

target_compile_options(flipper PRIVATE
    -std=gnu2x
    -include ${PORT}/include/wasm_compat.h
    -fno-common
    -Wno-incompatible-pointer-types
    -Wall -Wextra
    -Wno-unused-parameter
    -Wno-address-of-packed-member
    -Wno-gnu-folding-constant
    -Wno-unknown-pragmas
    -Wno-sign-compare
    -Wno-missing-field-initializers
    -Wno-gnu-variable-sized-type-not-at-end
    -Wno-deprecated-declarations
    -Wno-unused-function
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-incompatible-pointer-types-discards-qualifiers
    -Wno-int-conversion
)

set(EXPORTS
    _flipper_boot _flipper_step _flipper_input _flipper_frame _flipper_hw_state
    _flipper_set_battery _flipper_set_name _flipper_thread_count _flipper_switch_count
    _flipper_tick _flipper_set_awake _flipper_wake
    _flipper_rtc_seq _flipper_rtc_size _flipper_rtc_save _flipper_rtc_restore _malloc _free)
string(REPLACE ";" "," EXPORTS_CSV "${EXPORTS}")

target_link_options(flipper PRIVATE
    -sASYNCIFY=1
    -sASYNCIFY_STACK_SIZE=65536
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=33554432
    -sSTACK_SIZE=262144
    -sMODULARIZE=1
    -sEXPORT_ES6=1
    -sEXPORT_NAME=createFlipper
    -sENVIRONMENT=web,worker,node
    -sFORCE_FILESYSTEM=1
    -sEXPORTED_FUNCTIONS=${EXPORTS_CSV}
    -sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,HEAPU32,HEAPF32,UTF8ToString,stringToNewUTF8
    -sINVOKE_RUN=0
    -sEXIT_RUNTIME=0
    -sDYNAMIC_EXECUTION=0
)

if(FLIPPER_WASM_DEBUG)
    target_link_options(flipper PRIVATE -sASSERTIONS=1 -sSTACK_OVERFLOW_CHECK=1 -g)
else()
    target_link_options(flipper PRIVATE -Os)
endif()

set_target_properties(flipper PROPERTIES SUFFIX ".mjs")
