#!/bin/sh
# Every test that runs without an FM-1: the engine's, then the app in fm1-base's host simulator.
# Exit code 0 = all passed.
set -e
cd "$(dirname "$0")/.."
tests/engine/run.sh build/engine
python3 base/tools/build.py app --host >/dev/null
out=$(app/build/host/subtract-101_host app/tests/basic.txt app/build/host 2>&1)
echo "$out" | grep -E "^FAIL|^host:" || true
echo "$out" | grep -q "EXPECTATIONS FAILED" && exit 1
echo "host simulator: $(echo "$out" | grep -c '^  ok') checks passed"
# the browser emulator's app.wasm, headless (needs node and a wasm build: tools/build_web.sh makes it)
if command -v node >/dev/null 2>&1 && [ -f app/build/emu/app.wasm ]; then
    node tests/web/emu_smoke.mjs app/build/emu/app.wasm | tail -1
fi
