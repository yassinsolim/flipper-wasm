#!/bin/sh
# build the emulated sd card image (build/sd-web.tar):
# level 1 dolphin animations, the resources manifest and placeholder .fap entries.
set -eu
cd "$(dirname "$0")/.."

SRC=build/assets/dolphin_ext/dolphin
OUT=build/sd-web
rm -rf "$OUT"
mkdir -p "$OUT/dolphin"

python3 - "$SRC" "$OUT/dolphin" <<'EOF'
import os, re, shutil, sys
src, dst = sys.argv[1], sys.argv[2]
text = open(os.path.join(src, "manifest.txt")).read()
header, _, rest = text.partition("\nName:")
keep = []
for block in ("Name:" + rest).split("\n\n"):
    block = block.strip()
    name = re.search(r"Name: (\S+)", block)
    level = re.search(r"Min level: (\d+)", block)
    # a fresh dolphin is level 1, higher levels need days of use
    if name and level and int(level.group(1)) <= 1:
        keep.append(block)
        shutil.copytree(os.path.join(src, name.group(1)), os.path.join(dst, name.group(1)))
with open(os.path.join(dst, "manifest.txt"), "w") as f:
    f.write(header.strip() + "\n\n" + "\n\n".join(keep) + "\n")
print("animations:", len(keep))
EOF

# the desktop shows a "no databases" nag until this file exists
printf 'V:0\nT:1759104000\n' > "$OUT/Manifest"

# faps are linked into the wasm build, these entries make them show up in menus
for app in Sub-GHz/subghz RFID/lfrfid NFC/nfc Infrared/infrared GPIO/gpio \
           iButton/ibutton USB/bad_usb USB/u2f Games/snake_game; do
    mkdir -p "$OUT/apps/$(dirname "$app")"
    printf 'linked into flipper.wasm\n' > "$OUT/apps/$app.fap"
done

# fatfs lists entries in creation order; write them sorted like a card set up by qflipper
python3 - "$OUT" build/sd-web.tar <<'EOF'
import os, sys, tarfile
root, out = sys.argv[1], sys.argv[2]
with tarfile.open(out, "w", format=tarfile.USTAR_FORMAT) as tar:
    def add(rel):
        full = os.path.join(root, rel)
        info = tar.gettarinfo(full, arcname=rel)
        info.uid = info.gid = 0
        info.uname = info.gname = ""
        info.mtime = 1759104000
        if info.isdir():
            tar.addfile(info)
            for name in sorted(os.listdir(full), key=str.lower):
                add(os.path.join(rel, name))
        else:
            with open(full, "rb") as f:
                tar.addfile(info, f)
    for name in sorted(os.listdir(root), key=str.lower):
        add(name)
EOF
ls -la build/sd-web.tar
gzip -9 -n -c build/sd-web.tar > build/sd-web.img
ls -la build/sd-web.img
