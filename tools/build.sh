#!/bin/sh
# full build: firmware + assets, release wasm, sd image.
# usage: tools/build.sh [--debug]
set -eu
cd "$(dirname "$0")/.."

if [ ! -f toolchain/emsdk/emsdk_env.sh ]; then
    mkdir -p toolchain
    git clone --depth 1 https://github.com/emscripten-core/emsdk.git toolchain/emsdk
    (cd toolchain/emsdk && ./emsdk install 6.0.10 && ./emsdk activate 6.0.10)
fi
. toolchain/emsdk/emsdk_env.sh >/dev/null

./tools/fetch_firmware.sh

if [ "${1:-}" = "--debug" ]; then
    emcmake cmake -S . -B build/wasm-debug -G Ninja -DFLIPPER_WASM_DEBUG=ON
    ninja -C build/wasm-debug -j4
else
    emcmake cmake -S . -B build/wasm-release -G Ninja -DFLIPPER_WASM_DEBUG=OFF
    ninja -C build/wasm-release -j4
fi

./tools/build_sd.sh
