# SPDX-License-Identifier: MPL-2.0
"""Where the plugin's zips are (.github/workflows/plugin.yml adds them to each release), for the pages that link to
them: a release's own files when the pages are built for a release (tools/make_site.sh: SUB_VERSION), the releases
list otherwise (a development build has none of its own)."""
import os
import re

REPO = "https://github.com/BestChickCorea/subtract-101"
FILES = {"mac": "Subtract-101-Plugin-macOS.zip", "win": "Subtract-101-Plugin-Windows.zip",
         "linux": "Subtract-101-Plugin-Linux.zip"}


def links(version=None):
    """{'mac': url, 'win': url, 'linux': url, 'release': url}"""
    v = version if version is not None else os.environ.get("SUB_VERSION", "")
    if re.fullmatch(r"[0-9]{1,2}\.[0-9]{1,2}\.[0-9]{1,2}(-[A-Za-z0-9]+)?", v or ""):
        base = f"{REPO}/releases/download/v{v}/"
        out = {k: base + f for k, f in FILES.items()}
        out["release"] = f"{REPO}/releases/tag/v{v}"
        return out
    out = {k: f"{REPO}/releases" for k in FILES}
    out["release"] = f"{REPO}/releases"
    return out


def fill(text, version=None):
    """{{PLUGIN_MAC}}, {{PLUGIN_WIN}}, {{PLUGIN_LINUX}}, {{PLUGIN_RELEASE}} in text, filled in"""
    l = links(version)
    for k, key in (("mac", "MAC"), ("win", "WIN"), ("linux", "LINUX"), ("release", "RELEASE")):
        text = text.replace("{{PLUGIN_%s}}" % key, l[k])
    return text


if __name__ == "__main__":                     # (tools/make_site.sh: fills a file in place)
    import sys
    for path in sys.argv[1:]:
        with open(path, encoding="utf-8") as f:
            t = f.read()
        with open(path, "w", encoding="utf-8") as f:
            f.write(fill(t))
