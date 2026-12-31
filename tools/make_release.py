"""Makes a release in dist/<version>/ from finished builds (build/, build-wii/, build-3ds/, build-n3ds/, build-android/) and the packs
(tools/make_pack.py, tools/make_3ds.py). The version: src/core/version.h. No LEGO Racers data goes in.

    python -I tools/make_release.py [--pc] [--android]     (--pc: a release for the PC only - no console / Android files beside the zip, none
                                                            in update.txt; --android: only the APK; both: the PC and Android TV)

  RedbeardRacers-<v>-windows.zip   everything: the PC game, disc/ (for the player's own disc), setup/ (makes the data the first time)
                                   and the Wii + 3DS programs (setup puts them in sdcard/ with their data)
  RedbeardRacers.apk               the Android TV app (it makes its data itself from the disc files on a USB stick)
  pc-* wii-* 3ds-* n3ds-*          the single files the game's own update fetches (src/net/update.c)
  update.txt                       the signed list of them (tools/update_list.py): goes in the repository's root, AFTER the files are up

tools/publish_release.py puts it all on GitHub.
Needs: build/brw.exe + "Redbeard Racers.exe" (a build WITHOUT BRW_DEV), build-test/bra_adpcm.exe, gamedata/out/used_files.txt and
gamedata/out/pc/lang (BUILDING.md), and Python's own "embeddable package" (downloaded once into third_party/).
"""
import os
import re
import shutil
import struct
import sys
import time
import urllib.request
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_pack  # noqa: E402
import setup as setup_tool  # noqa: E402
import update_list  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PY = "python-3.12.10-embed-amd64.zip"
PY_URL = "https://www.python.org/ftp/python/3.12.10/" + PY
TOOLS = ["setup.py", "make_pack.py", "pc_vorbis.py", "make_3ds.py", "head/make_head.py"]
NAME = "RedbeardRacers"
BUILD_MARK = b"brw-version:%s;"  # (src/net/update.c)


def p(*a):
    return os.path.join(ROOT, *a)


def zip_dir(src, dst):
    with zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for d, dirs, files in os.walk(src):
            dirs.sort()
            if not dirs and not files:
                z.write(d, os.path.relpath(d, src))
            for f in sorted(files):
                z.write(os.path.join(d, f), os.path.relpath(os.path.join(d, f), src))
    print("%s: %.1f MB" % (os.path.relpath(dst, ROOT), os.path.getsize(dst) / 1048576.0))


# our own data (not from the disc): own.bin + music.bin of each platform (tools/make_pack.py) go in ready made. The 3DS's music.bin is
# the Wii's with every sound's header turned round (tools/setup.py makes it: 22 MB less to download) - checked here to be the same file.
def names_in(pack):
    d = open(pack, "rb").read()
    n = struct.unpack_from("<I", d, 4)[0]
    return [d[16 + i * 56:64 + i * 56].split(b"\0")[0].decode() for i in range(n)]


def check_own(pack, disc_mus):
    """nothing made from the disc may be in a pack that goes out"""
    ok = ("voices_tts/", "sfx/", "lang/", "load/", "music/", "radio/")
    bad = [n for n in names_in(pack) if not n.startswith(ok) or n in disc_mus]
    if bad:
        sys.exit("%s holds data from the disc: %s" % (pack, bad[:5]))


def dlls(exe):
    """the DLLs a 64-bit Windows program is linked to (its import table)"""
    d = open(exe, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    n, opt = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
    secs = [struct.unpack_from("<4I", d, pe + 24 + opt + 40 * i + 8) for i in range(n)]

    def at(rva):
        return next(rva - va + raw for vs, va, rs, raw in secs if va <= rva < va + max(vs, rs))
    out, o = [], at(struct.unpack_from("<I", d, pe + 24 + 120)[0])
    while struct.unpack_from("<I", d, o + 12)[0]:
        a = at(struct.unpack_from("<I", d, o + 12)[0])
        out.append(d[a:d.index(b"\0", a)].decode().lower())
        o += 20
    return out


def check_dlls(exe):
    """only DLLs every Windows has (and our SDL2.dll): one from the compiler's folder is there on this PC and nowhere else"""
    bad = [n for n in dlls(exe) if n.startswith("lib") or n.startswith("zlib")]
    if bad:
        sys.exit("%s needs %s - link it in" % (exe, ", ".join(bad)))


def check_apk(apk, ver):
    """the ARM build of this very version (an older one installs itself again and again as the update) and no disc data in it"""
    with zipfile.ZipFile(apk) as z:
        libs = [n for n in z.namelist() if n.startswith("lib/") and n.endswith(".so")]
        game = [n for n in libs if BUILD_MARK % ver.encode() in z.read(n)]
        if not any("arm64-v8a" in n for n in game) or not any("armeabi-v7a" in n for n in game) or any("x86" in n for n in libs):
            sys.exit("%s is not the ARM build of version %s" % (apk, ver))
        disc_files = [n for n in z.namelist() if n.lower().endswith((".jam", ".cab", ".iso")) or n.endswith("pack.bin")]
        if disc_files:
            sys.exit("disc data in the APK: %s" % disc_files)


def apk_only():
    """dist/<version>/ with the Android TV app alone"""
    ver, disc = update_list.version()
    out, name = p("dist", ver), "RedbeardRacers.apk"
    apk = p("build-android", name)
    check_apk(apk, ver)
    setup_tool.patient(setup_tool.remove_dir, out)
    os.makedirs(out)
    shutil.copyfile(apk, os.path.join(out, name))
    with open(os.path.join(out, "update.txt"), "wb") as f:
        f.write(update_list.make([("android", "@", apk, name)], update_list.URL % ver, ver, disc))
    print("dist/%s: the Android TV app, %.1f MB" % (ver, os.path.getsize(apk) / 1048576.0))


def main():
    if "--android" in sys.argv and "--pc" not in sys.argv:
        return apk_only()
    for f in ("build/brw.exe", "Redbeard Racers.exe", "build-test/bra_adpcm.exe"):
        check_dlls(p(f))
    ver, disc = update_list.version()
    out = p("dist", ver)
    setup_tool.patient(setup_tool.remove_dir, out)
    os.makedirs(out)
    disc_mus = make_pack.disc_music()
    st = p("dist", "stage")
    setup_tool.patient(setup_tool.remove_dir, st)

    def put(src, *dst):
        d = os.path.join(st, *dst)
        os.makedirs(os.path.dirname(d), exist_ok=True)
        shutil.copyfile(src, d)

    meta = open(p("wii", "meta.xml"), encoding="utf-8").read()
    meta = re.sub(r"<version>.*?</version>", "<version>%s</version>" % ver, meta)
    meta = re.sub(r"<release_date>.*?</release_date>", "<release_date>%s</release_date>" % time.strftime("%Y%m%d"), meta)
    if "--pc" not in sys.argv:  # (else the consoles' programs in the zip are still the last version's)
        with open(p("wii", "meta.xml"), "w", encoding="utf-8", newline="\n") as f:
            f.write(meta)
    consoles = {"wii": [("build-wii/brw.dol", "boot.dol"), ("wii/meta.xml", "meta.xml"), ("wii/icon.png", "icon.png")],
                "3ds": [("build-3ds/brw.3dsx", "brw.3dsx"), ("build-n3ds/brw_new3ds.3dsx", "../brw_new3ds.3dsx")]}
    G = {"pc": p("gamedata", "out", "pcrel"), "wii": p("gamedata", "out", "wii"), "3ds": p("gamedata", "out", "3ds")}
    for d in G.values():
        for f in ("own.bin", "music.bin"):
            check_own(os.path.join(d, f), disc_mus)
    if setup_tool.music_3ds(open(os.path.join(G["wii"], "music.bin"), "rb").read()) != open(os.path.join(G["3ds"], "music.bin"), "rb").read():
        sys.exit("the 3DS's music.bin is not the Wii's turned round - run make_pack.py and make_3ds.py again")
    w = "windows/" + NAME
    put(p("Redbeard Racers.exe"), w, "Redbeard Racers.exe")
    put(p("README.md"), w, "README.md")
    put(p("build", "brw.exe"), w, "game/brw.exe")
    put(p("build", "SDL2.dll"), w, "game/SDL2.dll")
    os.makedirs(os.path.join(st, w, "disc"))
    with open(os.path.join(st, w, "disc", "PUT YOUR LEGO RACERS DISC HERE.txt"), "w", encoding="utf-8", newline="\r\n") as f:
        f.write("Copy one of these into this folder, then start \"Redbeard Racers.exe\":\n\n"
                "- your own disc image: LEGO Racers.iso\n- or, from the CD: data1.cab and data1.hdr\n")
    for f in TOOLS:
        put(p("tools", f), w, "setup/tools", f)
    for f in os.listdir(p("tools", "ripper")):
        if f.endswith(".py"):
            put(p("tools", "ripper", f), w, "setup/tools/ripper", f)
    put(p("build-test", "bra_adpcm.exe"), w, "setup/tools/bra_adpcm.exe")
    put(p("gamedata", "out", "used_files.txt"), w, "setup/used_files.txt")
    put(p("src", "core", "version.h"), w, "setup/tools/version.h")
    for plat, fs in (("pc", ("own.bin", "music.bin")), ("wii", ("own.bin", "music.bin")), ("3ds", ("own.bin",))):
        for f in fs:
            put(os.path.join(G[plat], f), w, "setup/own", plat, f)
    if not os.path.exists(p("third_party", PY)):
        urllib.request.urlretrieve(PY_URL, p("third_party", PY))
    with zipfile.ZipFile(p("third_party", PY)) as z:
        z.extractall(os.path.join(st, w, "setup", "python"))
    for c, fs in consoles.items():
        for a, b in fs:
            put(p(a), w, "setup/sd", c + ("new" if b.startswith("..") else ""), os.path.basename(b))
    zip_dir(os.path.join(st, "windows"), os.path.join(out, "%s-%s-windows.zip" % (NAME, ver)))
    setup_tool.patient(setup_tool.remove_dir, st)

    apk = p("build-android", "RedbeardRacers.apk")
    files = [("pc", "@", p("build", "brw.exe"), "pc-brw.exe"), ("wii", "@", p("build-wii", "brw.dol"), "wii-boot.dol"), ("wii", "meta.xml", p("wii", "meta.xml"), "wii-meta.xml"),
             ("3ds", "@", p("build-3ds", "brw.3dsx"), "3ds-brw.3dsx"), ("n3ds", "@", p("build-n3ds", "brw_new3ds.3dsx"), "n3ds-brw.3dsx"),
             ("android", "@", apk, "RedbeardRacers.apk")]
    for plat, src in (("pc", "pc"), ("wii", "wii"), ("3ds", "3ds"), ("n3ds", "3ds")):
        files += [(plat, "data/" + f, os.path.join(G[src], f), src + "-" + f) for f in ("own.bin", "music.bin")]
    if "--pc" in sys.argv:
        files = [f for f in files if f[0] == "pc" or (f[0] == "android" and "--android" in sys.argv)]
    for _, _, path, name in files:
        b = open(path, "rb").read()
        if name.endswith(".apk"):
            check_apk(path, ver)
        if name.endswith((".exe", ".dol", ".3dsx")) and BUILD_MARK % ver.encode() not in b:
            sys.exit("%s is not a build of version %s" % (path, ver))
        with open(os.path.join(out, name), "wb") as f:
            f.write(b)
    with open(os.path.join(out, "update.txt"), "wb") as f:
        f.write(update_list.make([(a, b, os.path.join(out, d), d) for a, b, _, d in files], update_list.URL % ver, ver, disc))
    print("dist/%s: %d files, %.1f MB" % (ver, len(os.listdir(out)), sum(os.path.getsize(os.path.join(out, f)) for f in os.listdir(out)) / 1048576.0))


if __name__ == "__main__":
    main()
