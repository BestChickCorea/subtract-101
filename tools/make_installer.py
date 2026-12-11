#!/usr/bin/env python3
"""Subtract 101's installer as one HTML file, with the firmware inside: open it in Chrome or Edge, Connect, Install.
No terminal, no web site, no internet. Like the emulator and the guide, it opens from disk with a double-click.

    tools/make_installer.py [PACKAGE] [OUT_DIR]       (defaults: app/build/subtract-101.fwsc, site/)

  OUT_DIR/Subtract 101 Installer.html   fm1-base's web installer (base/web/installer.html, the one the site's install/
                                        page is), filled in as tools/make_site.py fills it, with the package and
                                        m-bootloader inside it (base64), its scripts and fonts inlined
  OUT_DIR/Subtract 101 Backup.html      fm1-base's backup page (back up and restore the U patches and settings), the
                                        same way; the installer's "Back up first" links to it

The installer page asks for its packages with fetch(); a page opened from disk may not fetch files, so a small script
at the top answers those requests from inside the page. Everything else is fm1-base's page as it is: it checks the
package (identity, loader, checksums) before anything is written, resumes a cut-off install, can put M-VAVE's stock
firmware back, and offers m-bootloader after the install.

PACKAGE: a release build (identity FM-1_101XXYYZZ: version X.Y.Z) or a development build (FM-1_10100: the version is
app.h's APP_VERSION). ./build.sh runs this after every package build.
"""
import base64
import hashlib
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
APP = ROOT / "app"
BASE = ROOT / "base"
sys.path.insert(0, str(BASE / "tools"))
import make_site as ms  # noqa: E402  (fm1-base's site generator: the same page, filled the same way)

INSTALLER, BACKUP = "Subtract 101 Installer.html", "Subtract 101 Backup.html"
GUIDE = "Subtract 101 Guide.html"


def version_of(product, prefix):
    """the package's version: X.Y(.Z) from a release identity, app.h's APP_VERSION for a development build"""
    m = re.fullmatch(re.escape(prefix) + r"(\d\d)(\d\d)(\d\d)", product)
    if m:
        x, y, z = (int(g) for g in m.groups())
        return f"{x}.{y}.{z}" if z else f"{x}.{y}"
    if product == prefix + "00":
        app_v = re.search(r'#define APP_VERSION "([^"]+)"', (APP / "app.h").read_text()).group(1)
        return f"{app_v} (development build)"
    raise SystemExit(f"the package says {product!r}, not Subtract 101 ({prefix}...): build it with ./build.sh")


def fonts_inline():
    """fm1-base's page fonts (Barlow, SIL OFL 1.1) as one <style>, the files inside it"""
    css = (BASE / "web" / "fonts" / "fonts.css").read_text(encoding="utf-8")
    def data(m):
        b = (BASE / "web" / "fonts" / m.group(1)).read_bytes()
        return f"url(data:font/woff2;base64,{base64.b64encode(b).decode()})"
    return "<style>\n" + re.sub(r"url\(([^)]+\.woff2)\)", data, css) + "\n</style>"


def embed_fetch(files):
    """a script that answers fetch() for the given names from inside the page"""
    table = json.dumps({k: base64.b64encode(v).decode() for k, v in files.items()})
    return ("<script>\n/* the packages, inside the page (tools/make_installer.py): fetch() of these names is answered "
            "from here, so the page works opened from disk */\n(() => {\n  const FILES = " + table + ";\n"
            "  const real = window.fetch ? window.fetch.bind(window) : null;\n"
            "  window.fetch = (u, o) => {\n"
            "    const k = typeof u === 'string' ? u : (u && u.url) || '';\n"
            "    if (Object.prototype.hasOwnProperty.call(FILES, k)) {\n"
            "      const bin = atob(FILES[k]), b = new Uint8Array(bin.length);\n"
            "      for (let i = 0; i < bin.length; i++) b[i] = bin.charCodeAt(i);\n"
            "      return Promise.resolve(new Response(b, { status: 200, headers: { 'Content-Type': 'application/octet-stream' } }));\n"
            "    }\n"
            "    return real ? real(u, o) : Promise.reject(new Error('no fetch'));\n"
            "  };\n})();\n</script>\n")


def one(html, what, old, new):
    if html.count(old) != 1:
        raise SystemExit(f"{what}: expected {old!r} once (fm1-base's page changed?)")
    return html.replace(old, new)


def main():
    pkg = Path(sys.argv[1]) if len(sys.argv) > 1 else APP / "build" / "subtract-101.fwsc"
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "site"
    if not pkg.exists():
        raise SystemExit(f"no {pkg}: build the firmware first (./build.sh)")
    conf = ms.read_conf(APP / "fm1.toml")
    raw = pkg.read_bytes()
    product = ms.product_of(raw)
    version = version_of(product, conf["id_prefix"])
    if b"FELUCCA-LOADER-1" not in raw:
        raise SystemExit(f"{pkg}: no update loader in it")
    name = "Subtract 101"
    pkg_name = "embedded/subtract-101-" + re.sub(r"[^A-Za-z0-9.-]", "-", version.split(" ")[0]) + ".fwsc"
    boot = BASE / "web" / "m-bootloader" / f"fm1-uboot-{ms.MBOOT_VERSION}.fwsc"
    boot_name = f"embedded/m-bootloader-{ms.MBOOT_VERSION}.fwsc"

    # the installer: as tools/make_site.py makes install/index.html
    html = (BASE / "web" / "installer.html").read_text(encoding="utf-8")
    lib = "\n".join(ms.strip_module((BASE / "web" / f).read_text(encoding="utf-8"))
                    for f in ("fm1ports.js", "fm1pkg.js", "fm1ota.js"))
    meta = json.dumps({"version": version, "product": product, "pkg": pkg_name, "backup": bool(conf.get("backup")),
                       "res": None,
                       "boot": {"pkg": boot_name, "version": ms.MBOOT_VERSION,
                                "sha256": hashlib.sha256(boot.read_bytes()).hexdigest()}})
    repo = conf.get("repo", "")
    credits = conf.get("credits", "")
    for key, val in (("RES", f"{name}'s data"), ("RES_JA", f"{name} のデータ"), ("NAME", name), ("REPO", repo),
                     ("REPO_SHORT", re.sub(r"^https?://", "", repo)), ("LICENSE", conf.get("licence", "MPL-2.0")),
                     ("CREDITS", " " + credits if credits else "")):
        html = html.replace("{{" + key + "}}", val)
    for mark, val in (("/*LIB*/", lib), ("/*META*/", meta), ("/*APP*/", "null")):
        html = one(html, "web/installer.html", mark, val)
    if html.count('href="../backup/"') < 1:
        raise SystemExit("web/installer.html: no link to ../backup/ (fm1-base's page changed?)")
    html = html.replace('href="../backup/"', f'href="{BACKUP}"')
    html = one(html, "web/installer.html", 'href="../"', f'href="{GUIDE}"')
    html = one(html, "web/installer.html", "<head>", "<head>\n" + embed_fetch({pkg_name: raw, boot_name: boot.read_bytes()}))
    if "../fonts/fonts.css" in html:
        html = re.sub(r'<link[^>]*\.\./fonts/fonts\.css[^>]*>', lambda m: fonts_inline(), html)
    left = re.findall(r"\{\{[A-Z_]+\}\}", html)
    if left:
        raise SystemExit(f"installer: not filled in: {sorted(set(left))}")

    # the backup page: as tools/make_site.py makes backup/index.html
    pages = ms.tool_pages(APP, conf, {"NAME": name})
    bak = pages["backup/index.html"]
    bak = re.sub(r'<link[^>]*\.\./fonts/fonts\.css[^>]*>', lambda m: fonts_inline(), bak)

    out.mkdir(parents=True, exist_ok=True)
    (out / INSTALLER).write_text(html, encoding="utf-8")
    (out / BACKUP).write_text(bak, encoding="utf-8")
    print(f"installer {out / INSTALLER} ({len(html) // 1024} KB): {name} {version}, {product}, "
          f"sha256 {hashlib.sha256(raw).hexdigest()[:12]}")
    print(f"backup    {out / BACKUP} ({len(bak) // 1024} KB)")


if __name__ == "__main__":
    main()
