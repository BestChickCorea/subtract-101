#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Subtract 101's web site, as GitHub Pages serves it, from a release package:
#   tools/make_site.sh VERSION PACKAGE [OUT]      (OUT: build/site)
#
#   index.html          the front page (app/site/landing.md)
#   install/            the web installer: fm1-base's (base/web/installer.html, Web MIDI in Chrome or Edge), which
#                       checks the package's identity and writes it, resumes a cut-off install, and offers
#                       m-bootloader after it
#   backup/             backup and restore of the U patches and settings (fm1.toml backup = true)
#   firmware/           the package (subtract-101-VERSION.fwsc), the download and what install/ writes
#   emu/                the emulator (web/emulator.html, tools/make_emulator.py): one file
#   manual/             the guide (docs/guide.html, tools/make_guide.py): one file
#   words/              the screen reader's words files
#   claude/             the QA MCP server for the Claude desktop app (tools/subtract-mcp: Subtract-101.mcpb)
#
# The front page, install/, backup/ and firmware/ are tools/make_site.py's, from fm1-base, as every fm1-base
# firmware's site; emu/ and manual/ are Subtract 101's own pages in place of its generic ones.
# PACKAGE: a release build (identity FM-1_101XXYYZZ), from the release on GitHub (.github/workflows/release.yml)
# or base/tools/build.py app --release VERSION with the JieLi toolchain.
set -e
cd "$(dirname "$0")/.."
V="${1:?usage: tools/make_site.sh VERSION PACKAGE [OUT]}"
PKG="${2:?usage: tools/make_site.sh VERSION PACKAGE [OUT]}"
OUT="${3:-build/site}"
[ -f "$PKG" ] || { echo "make_site.sh: no package $PKG"; exit 1; }
# the emulator at this version (fm1-base's --web build, or tools/wasi/emcc without Emscripten), checked
if ! command -v emcc >/dev/null 2>&1; then
    PATH="$PWD/tools/wasi:$PATH"
    export PATH
fi
python3 base/tools/build.py app --web --release "$V"
node tests/web/emu_smoke.mjs app/build/emu/app.wasm
# fm1-base's site: the front page, the installer, the backup page, the package
python3 base/tools/make_site.py app "$PKG" "$V" "$OUT"
# Subtract 101's own emulator and guide, each one file, linked to each other and to the installer
export SUB_VERSION="$V" SUB_GUIDE_URL="../manual/" SUB_EMU_URL="../emu/" SUB_INSTALL_URL="../install/"
python3 tools/plugin_links.py "$OUT/index.html"          # (the plugin's zips, at this release)
rm -rf "$OUT/emu" "$OUT/manual"
mkdir -p "$OUT/emu" "$OUT/manual" "$OUT/img"
python3 tools/make_emulator.py app/build/emu/app.wasm "$OUT/emu/index.html"
python3 tools/make_guide.py docs/guide.html "$OUT/manual/index.html"
cp docs/img/screen-home.png "$OUT/img/"
# the name people see on fm1-base's pages: fm1.toml's name is the build's file-safe one (SUBTRACT-101); the pages
# only show it (the installer matches the package's identity, the backup page the magic)
for f in "$OUT/index.html" "$OUT/install/index.html" "$OUT/backup/index.html"; do
    sed -i.bak 's/SUBTRACT-101/Subtract 101/g' "$f" && rm -f "$f.bak"
done
# the QA MCP server, for the Claude desktop app
tools/make_mcpb.sh "$OUT/claude/Subtract-101.mcpb"
# the install page's Controls tab (web/control), as in the installer file
python3 tools/make_installer.py --controls "$OUT/install/index.html"
# one look on every page (web/s101.css): fm1-base's front, installer and backup pages too
for f in "$OUT/index.html" "$OUT/install/index.html" "$OUT/backup/index.html"; do
    [ -f "$f" ] && python3 tools/brand_style.py "$f"
done
echo "site: $OUT ($(cd "$OUT" && ls | tr '\n' ' '))"
