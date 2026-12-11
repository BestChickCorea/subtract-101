#!/usr/bin/env python3
"""The guide as one file: docs/guide.html with its images (docs/img) inside as data URIs, and the version filled in.
    tools/make_guide.py docs/guide.html "site/Subtract 101 Guide.html" """
import base64
import datetime
import re
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
src = Path(sys.argv[1] if len(sys.argv) > 1 else root / "docs/guide.html")
out = Path(sys.argv[2] if len(sys.argv) > 2 else root / "site/Subtract 101 Guide.html")
version = re.search(r'#define APP_VERSION "([^"]+)"', (root / "app/app.h").read_text()).group(1)
commit = subprocess.run(["git", "-C", str(root), "rev-parse", "--short", "HEAD"], capture_output=True, text=True).stdout.strip()
build = f"built {datetime.date.today().strftime('%-d %b %Y')} from {commit}"
page = src.read_text().replace("{{VERSION}}", version).replace("{{BUILD}}", build)


def png_bytes(f):
    """the screenshot, recompressed losslessly when Pillow is here (the simulator writes them uncompressed)"""
    try:
        import io
        from PIL import Image
        im = Image.open(f)
        if len(im.convert("RGB").getcolors(256) or []) == 0:
            return f.read_bytes()
        b = io.BytesIO()
        im.convert("RGB").quantize(colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE).save(b, "PNG", optimize=True)
        return b.getvalue()
    except Exception:
        return f.read_bytes()


def inline(m):
    f = src.parent / m.group(1)
    return f'src="data:image/png;base64,{base64.b64encode(png_bytes(f)).decode()}"'


page, n = re.subn(r'src="(img/[^"]+\.png)"', inline, page)
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(page)
print(f"guide    {out} ({len(page)} bytes, {n} images inside)")
