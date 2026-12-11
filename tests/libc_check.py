#!/usr/bin/env python3
"""The device has no full C library: felucca-bsp's bsp/chip/libc.c gives memset, memcpy and memcmp, and the host
simulator links the real one, so a strlen that passes every host test fails only in the device build. This checks the
app's device code (app.c outside PLAT_HOST blocks, the dsp files) for C library calls the device doesn't have."""
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
have = set(re.findall(r"^\w[\w \*]*?\b(\w+)\s*\(", (root / "base/bsp/chip/libc.c").read_text(), flags=re.M))
LIBC = {"strlen", "strcpy", "strncpy", "strcat", "strncat", "strcmp", "strncmp", "strchr", "strrchr", "strstr",
        "sprintf", "snprintf", "printf", "puts", "atoi", "atof", "strtol", "strtoul", "abs", "labs", "malloc", "calloc",
        "realloc", "free", "qsort", "bsearch", "memmove", "memchr", "sinf", "cosf", "powf", "expf", "logf", "sqrtf",
        "floorf", "ceilf", "fabsf", "tanhf", "exp2f", "log2f"}


def device_text(path):
    out, host = [], False
    for line in path.read_text().splitlines():
        if line.startswith("#ifdef PLAT_HOST"):
            host = True
        elif host and line.startswith("#endif"):
            host = False
        elif not host:
            out.append(re.sub(r"/\*.*?\*/|//.*", "", line))
    return "\n".join(out)


bad = []
for f in [root / "app/app.c", root / "app/lessons.h", *sorted((root / "app/dsp").glob("*.[ch]"))]:
    for name in sorted(set(re.findall(r"\b(\w+)\s*\(", device_text(f))) & (LIBC - have)):
        bad.append(f"{f.relative_to(root)}: {name}() is not in the device's C library (bsp/chip/libc.c)")
if bad:
    print("\n".join(bad))
    sys.exit(1)
print("device C library: nothing the device lacks (bsp/chip/libc.c)")
