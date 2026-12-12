#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build Subtract 101 with fm1-base: ./build.sh makes the firmware package (app/build/subtract-101.fwsc) and, from it,
# the installer page with the firmware inside (build/site/Subtract 101 Installer.html, with back up and restore on the
# same page: tools/make_installer.py; OUT=DIR ./build.sh puts it elsewhere). The repository's site/ folder is the Test
# build workflow's (.github/workflows/test-build.yml): it rebuilds and commits it on every push to main. Open the installer in Chrome or Edge, connect the FM-1 by USB, press Install.
# base/tools/build.py's options pass through: ./build.sh --host, ./build.sh --web, ./build.sh --release X.Y (the
# release workflow runs it so).
set -e
cd "$(dirname "$0")"
python3 base/tools/build.py app "$@"
case " $* " in
    *" --host "*|*" --web "*|*" --rfm1 "*) exit 0 ;;     # (no package from these)
esac
pkg=app/build/subtract-101.fwsc         # (a release's package carries its version: subtract-101-X.Y.fwsc)
prev=
for a in "$@"; do
    [ "$prev" = --release ] && pkg="app/build/subtract-101-$a.fwsc"
    prev=$a
done
python3 tools/make_installer.py "$pkg" "${OUT:-build/site}"
