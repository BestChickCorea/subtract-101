#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The browser emulator and the guide, as files that open from disk:
# Into OUT (default build/site; the Test build workflow gives site/, the folder kept in the repository):
#   OUT/Subtract 101 Emulator.html    the firmware's app in WebAssembly, the panel around it
#   OUT/Subtract 101 Guide.html       the manual, its screenshots inside
#   OUT/Subtract 101 Installer.html   back up and install, the firmware inside (when a package has been built)
#   OUT/READ_ME_FIRST.txt             what to try
#   OUT/Subtract-101-QA.mcpb          the QA MCP server for the Claude desktop app (tools/subtract-mcp)
# With Emscripten installed, fm1-base's own build is used; without it, tools/wasi/emcc (clang + a WASI C library).
set -e
cd "$(dirname "$0")/.."
OUT="${OUT:-build/site}"
mkdir -p "$OUT"
if ! command -v emcc >/dev/null 2>&1; then
    PATH="$PWD/tools/wasi:$PATH"
    export PATH
fi
python3 base/tools/build.py app --web
node tests/web/emu_smoke.mjs app/build/emu/app.wasm
python3 tools/make_emulator.py app/build/emu/app.wasm "$OUT/Subtract 101 Emulator.html"
python3 base/tools/build.py app --host >/dev/null
rm -rf build/shots && mkdir -p build/shots
app/build/host/subtract-101_host app/tests/screens.txt build/shots >/dev/null
cp build/shots/screen-*.png docs/img/
python3 tools/make_guide.py docs/guide.html "$OUT/Subtract 101 Guide.html"
# the installer, when a package has been built (./build.sh makes both)
if [ -f app/build/subtract-101.fwsc ]; then
    python3 tools/make_installer.py app/build/subtract-101.fwsc "$OUT"
fi
# the QA MCP server as a Claude desktop extension (when npm can reach its package)
if command -v npm >/dev/null 2>&1; then
    tools/make_mcpb.sh "$OUT/Subtract-101-QA.mcpb" || echo "mcpb: not built (npm could not fetch @julusian/midi)"
fi
v=$(sed -n 's/#define APP_VERSION "\(.*\)"/\1/p' app/app.h)
b="$(date '+%-d %b %Y') from $(git rev-parse --short HEAD)"
sed -e "s/{{VERSION}}/$v/" -e "s/{{BUILD}}/$b/" web/READ_ME_FIRST.txt > "$OUT/READ_ME_FIRST.txt"
echo "$OUT/: $(ls "$OUT" | tr '\n' ' ')"
