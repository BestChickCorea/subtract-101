#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""web/control/layout.json from the firmware's own source, so the Controls page is 1-to-1 with the FM-1: its pages
(app.c PAGE_NAME, PAGE_BTN, PAGE_OF, PAGE_NN, PAGE_ABOUT), which control sits under each KNOB 1-4 (PAGE_K), and
each control's explanation, word for word as the FM-1 shows it (explain()). Controls are named by their keys in
app/remote.h; the generator's by gen.h's order.
    tools/make_layout.py            (writes web/control/layout.json)
    tools/make_layout.py --check    (fails if the file is not what the source says)"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
APP = (ROOT / "app" / "app.c").read_text()
REMOTE = (ROOT / "app" / "remote.h").read_text()
GEN = (ROOT / "app" / "gen.h").read_text()
OUT = ROOT / "web" / "control" / "layout.json"


def block(src, start):
    """the text between the { after `start` and its matching }"""
    i = src.index(start)
    i = src.index("{", i + len(start) - 1 if start.endswith("{") else i)
    depth, j = 0, i
    while True:
        if src[j] == "{":
            depth += 1
        elif src[j] == "}":
            depth -= 1
            if depth == 0:
                return src[i + 1:j]
        j += 1


def strings(text):
    """C string literals, adjacent ones joined"""
    out, cur, i = [], None, 0
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"|(,)', text):
        if m.group(2):
            if cur is not None:
                out.append(cur)
            cur = None
        else:
            cur = (cur or "") + bytes(m.group(1), "utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8")
    if cur is not None:
        out.append(cur)
    return out


def main():
    keys = dict(re.findall(r'\[(P_[A-Z0-9_]+)\] = "([a-z_.0-9]+)"', block(REMOTE, "S1_KEY[P_N] = {")))
    gkeys = strings(block(REMOTE, "S1_GKEY[GEN_NP] = {"))
    gnames = re.findall(r"\b(G[A-Z]*_[A-Z]+)\b", block(GEN, "enum {"))
    gkey = {n: gkeys[i] for i, n in enumerate(gnames[:len(gkeys)])}
    sp = (ROOT / "app" / "dsp" / "sub_patch.h").read_text()
    pid = re.findall(r"\b(P_[A-Z0-9_]+)\b", block(sp, sp[sp.rindex("enum", 0, sp.index("P_OSC1_WAVE")):sp.index("P_OSC1_WAVE")]))
    pid = [p for p in pid if p != "P_N"]
    names = strings(block(APP, "PAGE_NAME[F_N] = {"))
    btns = strings(block(APP, "PAGE_BTN[F_N] = {"))
    of = [int(x) for x in re.findall(r"\d+", block(APP, "PAGE_OF[F_N] = {"))]
    nn = [int(x) for x in re.findall(r"\d+", block(APP, "PAGE_NN[F_N] = {"))]
    about = strings(block(APP, "PAGE_ABOUT[F_N] = {"))
    rows = re.findall(r"\{([^{}]*)\}", block(APP, "PAGE_K[F_N][4] = {"))

    def key(tok):
        tok = tok.strip()
        if tok == "NONE":
            return None
        if tok == "RETRIG":
            return "voice.retrigger"
        m = re.match(r"GEN_ID0 \+ (\w+)$", tok)
        if m:
            return gkey[m.group(1)]
        return keys[tok]

    pages = [{"name": names[i], "button": btns[i], "of": of[i], "nn": nn[i], "about": about[i],
              "knobs": [key(t) for t in rows[i].split(",")]} for i in range(len(names))]
    ex = block(APP, "static const char *explain(int32_t id)")
    e = strings(block(ex, "E[P_N] = {"))
    g = strings(block(ex, "G[GEN_NP] = {"))
    retrig = re.search(r'if \(id == RETRIG\)\s*return "((?:[^"\\]|\\.)*)"', ex).group(1)
    explain = {keys[p]: e[i] for i, p in enumerate(pid[:len(e)]) if p in keys}
    explain.update({gkeys[i]: g[i] for i in range(1, len(g))})
    explain["voice.retrigger"] = retrig
    assert len(pages) == 13 and all(len(p["knobs"]) == 4 for p in pages), "PAGE_K is not 13 pages of 4"
    assert len(e) == len(keys), f"explain() has {len(e)} texts for {len(keys)} controls"
    lay = {"pages": pages, "always": ["osc.wave1", "osc.wave2"],
           "always_knobs": {"osc.wave1": "PRESETS", "osc.wave2": "ALGORITHM"}, "explain": explain,
           "not_on_usb": {"voice.retrigger": "RETRIGGER"}}
    js = json.dumps(lay, indent=1, ensure_ascii=False) + "\n"
    if sys.argv[1:] == ["--check"]:
        if not OUT.exists() or OUT.read_text() != js:
            raise SystemExit("web/control/layout.json is not what the firmware's source says: run tools/make_layout.py")
        print(f"layout: web/control/layout.json matches the firmware ({len(pages)} pages, {len(explain)} explanations)")
    else:
        OUT.write_text(js)
        print(f"layout: {OUT} ({len(pages)} pages, {len(explain)} explanations)")


if __name__ == "__main__":
    main()
