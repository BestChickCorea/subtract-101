#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# tools/subtract-mcp/lessons.json from app/lessons.h (the QA MCP server's lesson walk follows the real lessons).
#   tools/make_lessons_json.sh            (writes it)
#   tools/make_lessons_json.sh --check    (fails if it is not what app/lessons.h says)
set -e
cd "$(dirname "$0")/.."
mkdir -p app/build
cc -std=gnu99 -Wall -Werror -Ibase/include -Iapp/dsp tools/subtract-mcp/lessons_json.c app/dsp/sub_patch.c -lm -o app/build/lessons_json
if [ "${1:-}" = --check ]; then
    app/build/lessons_json | cmp -s - tools/subtract-mcp/lessons.json || {
        echo "tools/subtract-mcp/lessons.json is not what app/lessons.h says: run tools/make_lessons_json.sh"; exit 1; }
    echo "lessons: tools/subtract-mcp/lessons.json matches app/lessons.h"
else
    app/build/lessons_json > tools/subtract-mcp/lessons.json
    echo "lessons: tools/subtract-mcp/lessons.json ($(wc -c < tools/subtract-mcp/lessons.json) bytes)"
fi
