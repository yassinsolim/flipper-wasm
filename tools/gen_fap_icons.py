#!/usr/bin/env python3
"""compile fap_icon pngs into c arrays with the firmware's own icon compiler.

the bytes match what fbt would put into a .fap manifest, so the apps browser
and the archive show the same icons as on a device.
"""
import os
import sys

FW = os.path.abspath(sys.argv[1])
OUT = os.path.abspath(sys.argv[2])
sys.path.insert(0, os.path.join(FW, "scripts"))

from flipper.assets.icon import file2image  # noqa: E402

ICONS = {
    "subghz": "applications/main/subghz/icon.png",
    "lfrfid": "applications/main/lfrfid/icon.png",
    "nfc": "applications/main/nfc/icon.png",
    "infrared": "applications/main/infrared/icon.png",
    "gpio": "applications/main/gpio/icon.png",
    "ibutton": "applications/main/ibutton/icon.png",
    "bad_usb": "applications/main/bad_usb/icon.png",
    "u2f": "applications/main/u2f/icon.png",
    "snake_game": "applications/system/snake_game/snake_10px.png",
}

os.makedirs(OUT, exist_ok=True)
header = ["#pragma once", "#include <stdint.h>", ""]
source = ['#include "wasm_fap_icons.h"', ""]
for name, rel in ICONS.items():
    image = file2image(os.path.join(FW, rel))
    data = bytes(image.data).ljust(32, b"\0")[:32]
    header.append(f"extern const uint8_t wasm_fap_icon_{name}[32];")
    body = ", ".join(f"0x{b:02x}" for b in data)
    source.append(f"const uint8_t wasm_fap_icon_{name}[32] = {{{body}}};")

with open(os.path.join(OUT, "wasm_fap_icons.h"), "w") as f:
    f.write("\n".join(header) + "\n")
with open(os.path.join(OUT, "wasm_fap_icons.c"), "w") as f:
    f.write("\n".join(source) + "\n")
print("fap icons:", ", ".join(ICONS))
