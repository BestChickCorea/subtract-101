#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The plugin's parameters (OUT/params.h) from web/control/controls.json, the list the firmware itself reports
(tools/make_controls.mjs): every control under its FM-1 name and range, each value in the FM-1's own words. A
parameter's id is a hash of its key (app/remote.h), so automation in a project still finds it if a later firmware adds
controls.
    tools/make_plugin_params.py OUT/params.h"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def fnv(s):
    h = 0x811C9DC5
    for ch in s.encode():
        h = ((h ^ ch) * 0x01000193) & 0xFFFFFFFF
    return h & 0x3FFFFFFF                      # (below 2^30: positive, and clear of the ids CPLUG keeps for MIDI CCs)


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    out = Path(sys.argv[1])
    snap = json.loads((ROOT / "web" / "control" / "controls.json").read_text())
    texts, offs, rows = [], {}, []
    for c in snap["controls"]:
        words = c["choices"] or snap["texts"].get(c["key"]) or [str(v) for v in range(c["lo"], c["hi"] + 1)]
        if len(words) != c["hi"] - c["lo"] + 1:
            raise SystemExit(f"{c['key']}: {len(words)} words for {c['hi'] - c['lo'] + 1} values")
        offs[c["key"]] = len(texts)
        texts += words
        rows.append(c)
    ids = [fnv(c["key"]) for c in rows]
    if len(set(ids)) != len(ids):
        raise SystemExit("two controls' keys hash to the same parameter id")
    lines = ["/* made by tools/make_plugin_params.py from web/control/controls.json: do not edit */",
             "#define S101_NPARAMS %d" % len(rows),
             "#define S101_VERSION %s" % cstr(snap["version"]),
             "static const char *const S101_WORDS[] = {"]
    lines += ["    " + ", ".join(cstr(t) for t in texts[i:i + 8]) + "," for i in range(0, len(texts), 8)]
    lines += ["};", "static const S101Param S101_PARAMS[S101_NPARAMS] = {"]
    for c, pid in zip(rows, ids):
        lines.append("    {0x%08xu, %d, %s, %s, %d, %d, %d, %d, %d}," % (
            pid, c["i"], cstr(c["key"]), cstr(c["label"]), c["lo"], c["hi"], snap["values"][c["i"]],
            offs[c["key"]], 1 if c["choices"] else 0))
    lines += ["};", ""]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines))
    print(f"plugin: {out} ({len(rows)} parameters)")


if __name__ == "__main__":
    main()
