#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Every test that runs without an FM-1: the engine's, then the app in fm1-base's host simulator.
# Exit code 0 = all passed.
set -e
cd "$(dirname "$0")/.."
tests/engine/run.sh build/engine
python3 base/tools/build.py app --host >/dev/null
python3 tests/coverage.py
python3 tests/libc_check.py
mkdir -p app/build
cc -std=gnu99 -Wall -Werror -Ibase/include -Iapp/dsp tests/lessons_check.c app/dsp/sub_patch.c -lm -o app/build/lessons_check
app/build/lessons_check
for t in basic backup osc2 glo lessons lesson_save trainer gen zoom access chapter_end quiet_save themes old_saves timers; do
    mkdir -p "app/build/host/$t"
    out=$(app/build/host/subtract-101_host "app/tests/$t.txt" "app/build/host/$t" 2>&1)
    echo "$out" | grep -E "^FAIL|^host:" || true
    echo "$out" | grep -q "EXPECTATIONS FAILED" && exit 1
    echo "host simulator, $t: $(echo "$out" | grep -c '^  ok') checks passed"
done
# every lesson target, reached with the real buttons and knobs (generated from app/lessons.h and the page table)
python3 tests/lesson_walk.py app/build/host/lesson_walk.txt
mkdir -p app/build/host/lesson_walk
out=$(app/build/host/subtract-101_host app/build/host/lesson_walk.txt app/build/host/lesson_walk 2>&1)
echo "$out" | grep -E "^FAIL" || true
echo "$out" | grep -q "EXPECTATIONS FAILED" && exit 1
echo "host simulator, lesson walk: $(echo "$out" | grep -c '^  ok') checks passed"
# the browser emulator's app.wasm, headless (needs node and a wasm build: tools/build_web.sh makes it)
if command -v node >/dev/null 2>&1 && [ -f app/build/emu/app.wasm ]; then
    node tests/web/emu_smoke.mjs app/build/emu/app.wasm | tail -1
    # the controls over USB (app/remote.h): web/control/controls.json is what the firmware says, and the installer's
    # Controls tab works against the firmware itself (with puppeteer-core in tests/web/node_modules and Chrome)
    node tools/make_controls.mjs app/build/emu/app.wasm --check
    python3 tools/make_layout.py --check
    tools/make_lessons_json.sh --check
    # the QA MCP server: every tool, against the firmware itself
    out=$(node tools/subtract-mcp/test_mcp.mjs app/build/emu/app.wasm) || { echo "$out"; exit 1; }
    echo "$out" | tail -1
    for inst in "build/site/Subtract 101 Installer.html" "site/Subtract 101 Installer.html"; do
        [ -f "$inst" ] || continue
        if [ -d tests/web/node_modules/puppeteer-core ]; then
            out=$(node tests/web/controls_page.mjs "$inst" app/build/emu/app.wasm) || { echo "$out"; exit 1; }
            echo "$out" | tail -1
            # the emulator page's Controls: the same panel working the firmware in the page, beside its own knobs
            emu=$(mktemp -d)
            python3 tools/make_emulator.py app/build/emu/app.wasm "$emu/emu.html" >/dev/null
            out=$(node tests/web/emu_controls.mjs "$emu/emu.html") || { echo "$out"; rm -rf "$emu"; exit 1; }
            rm -rf "$emu"
            echo "$out" | tail -1
            # the plugin (plugin/), when its parts are here (plugin/fetch_deps.sh; GitHub: .github/workflows/plugin.yml)
            if [ -x plugin/deps/wabt/build/wasm2c ] && [ -f plugin/deps/cplug/src/cplug.h ]; then
                tools/make_plugin_gen.sh >/dev/null
                out=$(plugin/tests/run.sh 2>/dev/null) || { echo "$out"; exit 1; }
                echo "$out" | tail -1
            fi
        fi
        break
    done
fi
