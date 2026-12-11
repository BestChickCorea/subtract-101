#!/bin/sh
# Build and run the engine tests on this computer (no FM-1, no toolchain needed).
#   tests/engine/run.sh [OUTDIR]     WAVs of F01-F16 go to OUTDIR (default build/engine)
# -ffp-contract=off as on the device (no fused multiply-add), so the numbers match the FM-1's build.
set -e
cd "$(dirname "$0")/../.."
OUT="${1:-build/engine}"
mkdir -p "$OUT"
# the engine with the device's rules: no double anywhere (-Wdouble-promotion), warnings are errors
for f in sub_patch sub_engine sub_fx; do
    ${CC:-cc} -std=c99 -O2 -ffp-contract=off -Wall -Wextra -Werror -Wdouble-promotion -Wno-unused-function \
        -Ibase/include -Iapp/dsp -c "app/dsp/$f.c" -o "$OUT/$f.o"
done
${CC:-cc} -std=c99 -O2 -ffp-contract=off -Wall -Wextra -D_DEFAULT_SOURCE -Ibase/include -Iapp/dsp -o "$OUT/test_engine" \
    tests/engine/test_engine.c "$OUT/sub_patch.o" "$OUT/sub_engine.o" "$OUT/sub_fx.o" -lm
"$OUT/test_engine" "$OUT"
