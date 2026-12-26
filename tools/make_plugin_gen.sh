#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# What the plugin is built from that is made, not written, into plugin/build/gen (or OUT):
#   s101.c, s101.h   the firmware: the emulator's app.wasm, turned into C by wasm2c (plugin/deps, plugin/fetch_deps.sh)
#   params.h         its controls, from web/control/controls.json (tools/make_plugin_params.py)
#   art.c            the window's pictures, plugin/art/*.png (tools/make_plugin_art.mjs makes those)
#   tools/make_plugin_gen.sh [app.wasm] [OUT]
set -e
cd "$(dirname "$0")/.."
WASM="${1:-app/build/emu/app.wasm}"
OUT="${2:-plugin/build/gen}"
[ -f "$WASM" ] || { echo "make_plugin_gen: no $WASM (tools/build_web.sh, or python3 base/tools/build.py app --web, makes it)" >&2; exit 1; }
plugin/fetch_deps.sh >/dev/null
mkdir -p "$OUT"
plugin/deps/wabt/build/wasm2c "$WASM" -n s101 -o "$OUT/s101.c"
python3 tools/make_plugin_params.py "$OUT/params.h" >/dev/null
set --
for s in base down lit dim downlit downdim; do set -- "$@" "art_$s=plugin/art/$s.png"; done
python3 tools/bin2c.py "$OUT/art.c" "$@"
echo "make_plugin_gen: $OUT ($(wc -c < "$OUT/s101.c") B of firmware in C)"
