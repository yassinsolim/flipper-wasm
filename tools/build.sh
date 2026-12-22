#!/bin/sh
# full build: firmware + assets, release wasm, sd image.
# usage: tools/build.sh [--debug]
set -eu
cd "$(dirname "$0")/.."

# FLIPPER_WASM_SYSTEM_EMSDK=1 builds with the emscripten already on PATH (emcc.bat in git
# bash on windows) instead of installing the pinned one into toolchain/
if [ "${FLIPPER_WASM_SYSTEM_EMSDK:-}" != 1 ]; then
    if [ ! -f toolchain/emsdk/emsdk_env.sh ]; then
        mkdir -p toolchain
        git clone --depth 1 https://github.com/emscripten-core/emsdk.git toolchain/emsdk
        (cd toolchain/emsdk && ./emsdk install 6.0.10 && ./emsdk activate 6.0.10)
    fi
    . toolchain/emsdk/emsdk_env.sh >/dev/null
fi
EMCMAKE=emcmake
command -v emcmake >/dev/null 2>&1 || EMCMAKE=emcmake.bat

./tools/fetch_firmware.sh

if [ "${1:-}" = "--debug" ]; then
    "$EMCMAKE" cmake -S . -B build/wasm-debug -G Ninja -DFLIPPER_WASM_DEBUG=ON
    ninja -C build/wasm-debug -j4
else
    "$EMCMAKE" cmake -S . -B build/wasm-release -G Ninja -DFLIPPER_WASM_DEBUG=OFF
    ninja -C build/wasm-release -j4
fi

./tools/build_sd.sh
