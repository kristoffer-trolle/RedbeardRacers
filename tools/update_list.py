"""The list the game's own update reads (src/net/update.c), made and signed here. Used by tools/make_release.py.

files: (platform, where, file on disk, name on the server); the packs' ids are read from their last 32 bytes (tools/make_pack.py).
The signing key is local (local/update/sign_key.pem, never in the repository; its public half: src/net/update_key.h). Without that
key no update can be made that the games out there accept - keep a copy. Needs openssl (Git for Windows has it)."""
import hashlib
import os
import re
import shutil
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = "kristoffer-trolle/RedbeardRacers"  # (src/net/update.c asks its main branch for update.txt)
URL = "https://github.com/" + REPO + "/releases/download/%s/"
KEY = os.path.join(ROOT, "local", "update", "sign_key.pem")


def version():
    """("1.1.1", disc) - "1.1" when the patch is 0"""
    s = open(os.path.join(ROOT, "src", "core", "version.h"), encoding="utf-8").read()
    ma, mi, pa, di = (int(re.search(r"#define %s (\d+)" % k, s).group(1)) for k in ("BRW_VER_MAJOR", "BRW_VER_MINOR", "BRW_VER_PATCH", "BRW_DISC"))
    return "%d.%d" % (ma, mi) + (".%d" % pa if pa else ""), di


def openssl():
    for p in (shutil.which("openssl"), r"C:\Program Files\Git\mingw64\bin\openssl.exe", r"C:\Program Files\Git\usr\bin\openssl.exe"):
        if p and os.path.exists(p):
            return p
    raise SystemExit("openssl not found (Git for Windows has it)")


def make(files, url, ver, disc):
    out = ["BRWU 1", "version %s" % ver, "disc %d" % disc, "from %s" % url]
    for plat, where, path, name in files:
        b = open(path, "rb").read()
        pid = b[-32:].hex() if b[-40:-36] == b"BRID" else "-"
        out.append("file %s %s %d %s %s %s" % (plat, where, len(b), hashlib.sha256(b).hexdigest(), pid, name))
    txt = ("\n".join(out) + "\n").encode("ascii")
    sig = subprocess.run([openssl(), "dgst", "-sha256", "-sign", KEY], input=txt, capture_output=True, check=True).stdout
    return txt + b"sig " + sig.hex().encode() + b"\n"
