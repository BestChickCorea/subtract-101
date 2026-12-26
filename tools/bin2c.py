#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Files as C arrays, for the plugin's pictures:  tools/bin2c.py OUT.c NAME=FILE ..."""
import sys
from pathlib import Path


def main():
    out = Path(sys.argv[1])
    parts = ["/* made by tools/bin2c.py: do not edit */", "#include <stddef.h>"]
    for arg in sys.argv[2:]:
        name, path = arg.split("=", 1)
        data = Path(path).read_bytes()
        parts.append(f"const unsigned char {name}[{len(data)}] = {{")
        for i in range(0, len(data), 24):
            parts.append("    " + ",".join(str(b) for b in data[i:i + 24]) + ",")
        parts += ["};", f"const size_t {name}_len = {len(data)};"]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(parts) + "\n")


if __name__ == "__main__":
    main()
