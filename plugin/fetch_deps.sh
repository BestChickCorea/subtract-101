#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The plugin's outside parts, at pinned versions, into plugin/deps (not kept in the repository):
#   CPLUG (MIT or public domain): the VST3, AU and CLAP wrappers        github.com/Tremus/CPLUG
#   WABT 1.0.37 (Apache-2.0): wasm2c and its runtime                    github.com/WebAssembly/wabt
# stb_image (public domain), the PNG decoder, is in plugin/third_party.
set -e
cd "$(dirname "$0")"
mkdir -p deps
CPLUG_REV=b8b964b805fae6728203a05782d90bb4d39f6696
WABT_TAG=1.0.37
if [ ! -f deps/cplug/src/cplug.h ]; then
    rm -rf deps/cplug
    git init -q deps/cplug
    git -C deps/cplug fetch -q --depth 1 https://github.com/Tremus/CPLUG.git "$CPLUG_REV"
    git -C deps/cplug checkout -q FETCH_HEAD
fi
if [ ! -f deps/wabt/wasm2c/wasm-rt.h ]; then
    rm -rf deps/wabt
    git clone -q --depth 1 --branch "$WABT_TAG" https://github.com/WebAssembly/wabt.git deps/wabt
    git -C deps/wabt submodule update -q --init --depth 1 third_party/picosha2
fi
if [ ! -x deps/wabt/build/wasm2c ]; then
    cmake -S deps/wabt -B deps/wabt/build -DBUILD_TESTS=OFF -DBUILD_LIBWASM=OFF -DCMAKE_BUILD_TYPE=Release >/dev/null
    cmake --build deps/wabt/build --target wasm2c -j 4 >/dev/null
fi
echo "plugin/deps: CPLUG $(git -C deps/cplug rev-parse --short HEAD), WABT $WABT_TAG (wasm2c built)"
