#!/bin/sh
# fetch the official firmware at the pinned tag, apply the webassembly patch and
# compile the assets (icons, dolphin animations) with the firmware's own scripts.
set -eu
cd "$(dirname "$0")/.."

TAG=1.4.3
if [ ! -d vendor/ofw ]; then
    git clone --depth 1 --branch "$TAG" https://github.com/flipperdevices/flipperzero-firmware.git vendor/ofw
    (cd vendor/ofw && git submodule update --init --depth 1 lib/mlib lib/FreeRTOS-Kernel lib/heatshrink)
    (cd vendor/ofw && git apply ../../patches/ofw-$TAG-wasm.patch)
fi

if [ ! -d .venv ]; then
    python3 -m venv .venv
    .venv/bin/pip install -q pillow heatshrink2 ansi colorlog
fi

OUT=build/assets
mkdir -p "$OUT/compiled" "$OUT/dolphin_ext"
(
    cd vendor/ofw
    ../../.venv/bin/python scripts/assets.py icons assets/icons "../../$OUT/compiled" --filename assets_icons
    ../../.venv/bin/python scripts/assets.py dolphin -s dolphin_internal assets/dolphin/internal "../../$OUT/compiled"
    ../../.venv/bin/python scripts/assets.py dolphin -s dolphin_blocking assets/dolphin/blocking "../../$OUT/compiled"
    ../../.venv/bin/python scripts/assets.py dolphin assets/dolphin/external "../../$OUT/dolphin_ext/dolphin"
)
.venv/bin/python tools/gen_fap_icons.py vendor/ofw build/generated

COMMIT=$(cd vendor/ofw && git rev-parse --short HEAD)
cat > build/generated/version.inc.h <<EOF
#define GIT_COMMIT "$COMMIT"
#define GIT_BRANCH "wasm-port"
#define BUILD_DATE "$(date +%d-%m-%Y)"
#define VERSION "$TAG"
#define TARGET 7
#define BUILD_DIRTY 1
#define FIRMWARE_ORIGIN "Official"
#define GIT_ORIGIN "https://github.com/flipperdevices/flipperzero-firmware.git"
EOF
echo "firmware $TAG ($COMMIT) ready"
