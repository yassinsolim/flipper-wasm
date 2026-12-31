#!/bin/sh
# copy a release build, the worker and the sd image into a web folder.
# usage: tools/export_web.sh <dest-dir>
set -eu
OUT=${1:?usage: tools/export_web.sh <dest-dir>}
# a relative folder is relative to the caller, not to the repo
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
cd "$(dirname "$0")/.."

cp build/wasm-release/flipper.mjs build/wasm-release/flipper.wasm "$OUT/"
cp web/flipper-worker.js web/NOTICE.md "$OUT/"
gzip -9 -n -c build/sd-web.tar > "$OUT/sd.img"
cp vendor/ofw/LICENSE "$OUT/LICENSE"
# the standalone demo page, so the folder can be served as is
cp web/demo/* "$OUT/"
ls -la "$OUT"
