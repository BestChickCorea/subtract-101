#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Subtract-101-QA.mcpb: the QA MCP server (tools/subtract-mcp) as a Claude desktop extension, its USB MIDI package
# (@julusian/midi, with its builds for macOS and Windows) inside. Needs node and npm.
#   tools/make_mcpb.sh OUT_FILE
set -e
cd "$(dirname "$0")/.."
OUTF="${1:?usage: tools/make_mcpb.sh OUT_FILE}"
rm -rf build/mcpb
node tools/subtract-mcp/make_mcpb.mjs build/mcpb docs/img/screen-home.png
(cd build/mcpb && npm install --omit=dev --no-audit --no-fund --silent)
rm -f build/Subtract-101-QA.mcpb
find build/mcpb -exec touch -h -d '1980-01-02 00:00:00' {} +   # (the same bytes from the same files: site/ keeps one copy)
(cd build/mcpb && python3 -m zipfile -c ../Subtract-101-QA.mcpb ./*)
mkdir -p "$(dirname "$OUTF")"
mv build/Subtract-101-QA.mcpb "$OUTF"
echo "mcpb     $OUTF ($(wc -c < "$OUTF") bytes)"
