#!/bin/sh
# Build Subtract 101 with fm1-base: ./build.sh (the package, app/build/subtract-101.fwsc), ./build.sh --host,
# ./build.sh --web, ./build.sh --release X.Y (base/tools/build.py's options; the release workflow runs it so).
set -e
cd "$(dirname "$0")"
exec python3 base/tools/build.py app "$@"
