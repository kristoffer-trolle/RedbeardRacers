"""Packs a data folder (gamedata/out/wii, .../pc, .../3ds) into a few files the game opens instead of ~2000 (opening a file on the
Wii's SD card is slow: every open walks the FAT directories):

  own.bin    our own things: voices, sound effects, texts, the loading pictures   -- the game's own update
  music.bin  our own songs and the radio                                          -- (src/net/update.c)
             fetches these when they have changed
  pack.bin   what is made from the player's own disc - never in a release or an update

The loose files stay (the PC's dev build and the tools use them). Re-run after ANY change in the data folder (rip, voices, songs ...):
the game trusts the packs. It first packs every 16-bit sound (BRA1) to BRA2 with build-test/bra_adpcm.exe (round 75).

Format (little endian): "BRP1", u32 count, then count entries {u32 offset, u32 size, char name[48]} sorted by name
(path relative to the data folder, '/' separators, NUL-padded), then the files, each at a 32-byte aligned offset, then
"BRID", u32 disc version (src/core/version.h; pack.bin only, else 0) and the SHA-256 of everything before "BRID" - the pack's id.

   python -I tools/make_pack.py [--used gamedata/out/used_files.txt] gamedata/out/wii [gamedata/out/pc ...]

The folder "pc" (loose files for the dev build): pack.bin = all but music/, radio/ and load/, as the Android TV build takes it; the
three files of a PC release go to gamedata/out/pcrel.
--disc: only pack.bin (a player's setup: own.bin and music.bin come with the release).
--used (round 69): of the disc's files only those in that list (tools/used_files.py: what the game really opens) + menudata/partdb/ +
all .txt - about half the data is never loaded. Without it everything is packed.
The SD card needs own.bin, music.bin, pack.bin and loading*.img."""
import hashlib
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SKIP_DIRS = ("music", "radio", "load")  # (not in the dev build's pack.bin)
LOAD = {"pc": "pc_", "wii": "wii_", "3ds": "3ds_"}  # (load/: each platform's loading pictures - tools/dev/loadscreens.py)
OWN_DIRS = ("voices_tts", "sfx", "lang")
NAME = 48


LANG_RE = re.compile(r"_(da|en|zh)(\.[A-Za-z0-9]+)$")


def no_lang(rel):
    """21-12: a spoken file in every language counts as used when one of them was (the test ran in one language)"""
    return LANG_RE.sub(r"\2", rel)


def disc_version():
    for p in (os.path.join(HERE, "version.h"), os.path.join(HERE, "..", "src", "core", "version.h")):  # (the release: next to this script)
        if os.path.exists(p):
            return int(re.search(r"#define BRW_DISC (\d+)", open(p, encoding="utf-8").read()).group(1))
    sys.exit("make_pack: version.h is missing")


def disc_music():
    sys.path.insert(0, os.path.join(HERE, "ripper"))
    import rip
    return {"music/%s.bra" % m for m in rip.MUSIC}


def part_of(rel, plat, disc_mus):
    """which pack a file belongs in: "own", "music", "disc" or None (no pack)"""
    d = rel.split("/")[0]
    if d == "load":
        return "own" if rel.endswith(".bra") or rel[5:].startswith(LOAD[plat]) else None
    if d in ("music", "radio"):
        return "disc" if rel in disc_mus else "music"
    return "own" if d in OWN_DIRS else "disc"


def pack(root, used=None, out=None, read=None, part=None, plat=None, name="pack.bin"):
    """out: where the pack goes (default root); read(rel) -> bytes or None: a file's contents instead of root's (21-12: make_3ds.py);
    part: "own", "music", "disc" (part_of) or None = all but SKIP_DIRS"""
    names = []
    disc_mus = disc_music() if part else ()
    if used is not None:
        used = set(used) | {no_lang(u) for u in used}
    for d, dirs, files in os.walk(root):
        rel_d = os.path.relpath(d, root).replace("\\", "/")
        if rel_d == ".":
            dirs[:] = [x for x in dirs if part or x not in SKIP_DIRS]
            rel_d = ""
        for f in files:
            rel = (rel_d + "/" + f) if rel_d else f
            if not rel_d and (rel.endswith((".bin", ".tmp")) or (rel.startswith("loading") and rel.endswith(".img"))):  # (loading*.img: loose)
                continue
            if part and part_of(rel, plat, disc_mus) != part:
                continue
            if part in (None, "disc") and rel.split("/")[0] != "music" and used is not None and rel not in used and no_lang(rel) not in used \
                    and not rel.startswith(("menudata/partdb/", "voices_tts/", "lang/")) and not rel.endswith(".txt"):
                continue
            if len(rel.encode("utf-8")) >= NAME:
                sys.exit("path too long for the pack: " + rel)
            names.append(rel)
    names.sort(key=lambda s: s.encode("utf-8"))
    off = 8 + len(names) * (8 + NAME)
    off = (off + 31) & ~31
    index, layout = [], []
    out = out or root
    data = {}
    for n in names:
        b = read(n) if read else None
        if b is not None:
            data[n] = b
        size = len(b) if b is not None else os.path.getsize(os.path.join(root, n))
        index.append(struct.pack("<II", off, size) + n.encode("utf-8").ljust(NAME, b"\0"))
        layout.append((off, n))
        off = (off + size + 31) & ~31
    os.makedirs(out, exist_ok=True)
    tmp = os.path.join(out, name + ".tmp")
    h = hashlib.sha256()
    with open(tmp, "wb") as o:
        def put(b):
            h.update(b)
            o.write(b)
        put(b"BRP1" + struct.pack("<I", len(names)) + b"".join(index))
        for at, n in layout:
            put(b"\0" * (at - o.tell()))
            if n in data:
                put(data[n])
                continue
            with open(os.path.join(root, n), "rb") as f:
                put(f.read())
        o.write(b"BRID" + struct.pack("<I", disc_version() if name == "pack.bin" else 0) + h.digest())
    os.replace(tmp, os.path.join(out, name))
    print("%s/%s: %d files, %.1f MB" % (out, name, len(names), off / 1048576.0))


def packs(root, used, out, plat, read=None, parts=("own", "music", "disc")):
    for part in parts:
        pack(root, used, out, read, part, plat, "pack.bin" if part == "disc" else part + ".bin")


if __name__ == "__main__":
    args, used = sys.argv[1:], None
    if args[:1] == ["--used"]:
        with open(args[1], encoding="utf-8") as f:
            used = set(l.strip() for l in f if l.strip())
        args = args[2:]
    disc = args[:1] == ["--disc"]
    if disc:
        args = args[1:]
    import subprocess
    exe = os.path.join(os.path.dirname(__file__), "bra_adpcm.exe")  # (the release: next to this script)
    if not os.path.exists(exe):
        exe = os.path.join(os.path.dirname(__file__), "..", "build-test", "bra_adpcm.exe")
    for r in args or ["gamedata/out/wii"]:
        # round 75: every new 16-bit sound (BRA1: rip, voices, songs, jingles) is packed to BRA2 first (3.4x smaller;
        # already packed files are skipped). Build the tool: gcc -O2 -o build-test/bra_adpcm.exe tools/bra_adpcm.c
        plat = os.path.basename(os.path.normpath(r))
        if plat == "pc":  # 22-12: the PC's songs / radio / voices as Ogg Vorbis (tools/pc_vorbis.py)
            sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
            import pc_vorbis
            pc_vorbis.convert(r)
        if os.path.exists(exe):
            print(subprocess.run([exe, r], capture_output=True, text=True).stdout.strip())
        else:
            print("WARNING: %s is missing - the sounds are not packed (see tools/bra_adpcm.c)" % exe)
        if disc:
            packs(r, used, r, plat, parts=("disc",))
        elif plat == "pc":
            pack(r, used)
            packs(r, used, os.path.join(os.path.dirname(os.path.normpath(r)), "pcrel"), plat)
        else:
            packs(r, used, r, plat)
