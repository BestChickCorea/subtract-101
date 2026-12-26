#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The plugin's checks, without a host (plugin/tests/test_plugin.c), on this machine: CPLUG's calls made as a host makes
# them. Needs plugin/build/gen (tools/make_plugin_gen.sh). The window's picture goes to OUT (default
# plugin/build/test/panel.png).
set -e
case "${1:-}" in "") OUT="";; /*) OUT="$1";; *) OUT="$PWD/$1";; esac
cd "$(dirname "$0")/.."
G=build/gen D=deps W=deps/wabt/wasm2c
OUT="${OUT:-$PWD/build/test/panel.png}"
mkdir -p build/test "$(dirname "$OUT")"
cc -std=gnu99 -O2 -fvisibility=hidden -include src/config.h \
   -DWASM_RT_MEMCHECK_BOUNDS_CHECK=1 -DWASM_RT_USE_MMAP=0 \
   -Isrc -I$G -Ithird_party -I$D/cplug/src -I$W \
   tests/test_plugin.c src/plugin.c src/core.c src/panel.c $G/s101.c $G/art.c \
   $W/wasm-rt-impl.c $W/wasm-rt-exceptions-impl.c $W/wasm-rt-mem-impl.c -lm -o build/test/test_plugin
build/test/test_plugin "$OUT"
