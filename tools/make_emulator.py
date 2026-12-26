#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""One self-contained emulator page: web/emulator.html with app/build/emu/app.wasm inside (base64), so it opens
from disk with a double-click, no server.
    tools/make_emulator.py app/build/emu/app.wasm "site/Subtract 101 Emulator.html" """
import base64
import datetime
import hashlib
import os
import re
import subprocess
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from brand_style import styled  # noqa: E402  (web/s101.css: the same look on every page)
from plugin_links import fill as plugin_links  # noqa: E402  (the plugin's zips, at this release)

root = Path(__file__).resolve().parent.parent
wasm = Path(sys.argv[1] if len(sys.argv) > 1 else root / "app/build/emu/app.wasm").read_bytes()
out = Path(sys.argv[2] if len(sys.argv) > 2 else root / "site/Subtract 101 Emulator.html")
version = os.environ.get("SUB_VERSION") or re.search(r'#define APP_VERSION "([^"]+)"', (root / "app/app.h").read_text()).group(1)
guide = os.environ.get("SUB_GUIDE_URL", "Subtract 101 Guide.html")   # beside it (site/), or ../manual/ on the web site
commit = subprocess.run(["git", "-C", str(root), "rev-parse", "--short", "HEAD"], capture_output=True, text=True).stdout.strip()
dirty = subprocess.run(["git", "-C", str(root), "status", "--porcelain", "app"], capture_output=True, text=True).stdout.strip()
day = datetime.date.today().strftime("%-d %b %Y")
build = f"Firmware {version} ({commit}{'+' if dirty else ''}), built {day}."
page = (root / "web/emulator.html").read_text()
page = page.replace('href="Subtract 101 Guide.html#plugin"', f'href="{guide}#plugin"')
page = page.replace('href="Subtract 101 Guide.html"', f'href="{guide}"')
page = plugin_links(page, os.environ.get("SUB_VERSION", ""))
page = page.replace("{{WASM_B64}}", base64.b64encode(wasm).decode()).replace("{{BUILD}}", build)
page = page.replace('<span id="hash"></span>', f'<span id="hash">app.wasm SHA-256 {hashlib.sha256(wasm).hexdigest()[:16]}…</span>')
# the Controls under the device (web/control, as on the installer's Controls tab), working this page's firmware
from make_installer import controls_parts  # noqa: E402
js, css = controls_parts()
for old, new in (("</style>\n</head>", css + "</style>\n</head>"), ("</body>", '<script type="module">\n' + js + "\n</script>\n</body>")):
    if page.count(old) != 1:
        raise SystemExit(f"web/emulator.html: expected {old!r} once")
    page = page.replace(old, new)
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(styled(page))
print(f"emulator {out} ({len(page)} bytes): {build}")
