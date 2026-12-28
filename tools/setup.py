"""First start of a release: the player's own LEGO Racers disc -> the game's data. Run by "Redbeard Racers.exe" (win/launcher.c)
with the small Python in the release (stdlib only); see tools/make_release.py for the folders.

    python setup.py <release folder>

disc/ (LEGO Racers .iso, or data1.cab + data1.hdr) -> game/data (PC) and sdcard/wii + sdcard/3ds (ready for the SD card).
Exit code: 0 done, 2 no disc files, 1 failed (setup/log.txt).
"""
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import time

TOOLS = os.path.dirname(os.path.abspath(__file__))
SETUP = os.path.dirname(TOOLS)
sys.path.insert(0, os.path.join(TOOLS, "ripper"))
import iscab  # noqa: E402
import jam  # noqa: E402
import rip  # noqa: E402

PACKS = ("own.bin", "music.bin", "pack.bin")


def find_disc(disc):
    if not os.path.isdir(disc):
        return None
    names = {f.lower(): os.path.join(disc, f) for f in os.listdir(disc)}
    if "data1.cab" in names and "data1.hdr" in names:
        return disc
    isos = sorted(p for n, p in names.items() if n.endswith(".iso"))
    return isos[0] if isos else None


def run_all(cmds, log):
    """runs scripts at the same time, a dot now and then"""
    ps = [subprocess.Popen([sys.executable, "-I"] + c, cwd=SETUP, stdout=log, stderr=log) for c in cmds]
    while any(p.poll() is None for p in ps):
        print(".", end="", flush=True)
        time.sleep(2)
    print()
    if any(p.returncode for p in ps):
        raise RuntimeError("failed: " + " / ".join(" ".join(c) for c, p in zip(cmds, ps) if p.returncode))


def patient(do, *a):
    """a file just written can be held for a moment by a virus scanner or a sync program: try again for some seconds"""
    for k in range(20):
        try:
            return do(*a)
        except OSError:
            if k == 19:
                raise
            time.sleep(0.5)


def remove_dir(d):
    if os.path.isdir(d):
        shutil.rmtree(d)


def replace_dir(src, dst):
    patient(remove_dir, dst)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    patient(os.rename, src, dst)


def music_3ds(d):
    """the Wii's music.bin -> the 3DS's: every sound's header (rate, samples, channels) little endian, and the pack's id made again"""
    b = bytearray(d[:-40])
    for i in range(struct.unpack_from("<I", b, 4)[0]):
        at = struct.unpack_from("<I", b, 8 + i * 56)[0]
        struct.pack_into("<III", b, at + 4, *struct.unpack_from(">III", b, at + 4))
    return bytes(b) + d[-40:-32] + hashlib.sha256(b).digest()


def sd_card(base, name, app, data):
    """setup/sd/<name> (the program) + its data -> sdcard/<name>/<app>: all of sdcard/<name> goes on the SD card as it is"""
    patient(remove_dir, os.path.join(base, "sdcard", name))
    dst = os.path.join(base, "sdcard", name, *app)
    shutil.copytree(os.path.join(SETUP, "sd", name), dst)
    if os.path.isdir(os.path.join(SETUP, "sd", name + "new")):  # (the New 3DS's program: beside the brw folder)
        shutil.copytree(os.path.join(SETUP, "sd", name + "new"), os.path.dirname(dst), dirs_exist_ok=True)
    os.makedirs(os.path.join(dst, "data"))
    for f in PACKS:
        shutil.copy2(os.path.join(data, f), os.path.join(dst, "data"))


def make(base, src, log):
    out = os.path.join(SETUP, "gamedata", "out")
    work = os.path.join(out, "_work")
    patient(remove_dir, out)  # (a run that was stopped half way)
    print("1/3  Reading the disc")
    jam.extract(rip.find_jam(src, work), os.path.join(work, "jam"))
    iscab.extract(os.path.join(work, "iso", "data1.hdr"), os.path.join(work, "iso", "data1.cab"), os.path.join(work, "music"),
                  [m + ".tun" for m in rip.MUSIC])
    print("2/3  Building the island (a couple of minutes) ", end="", flush=True)
    t = os.path.join(TOOLS, "")
    run_all([[t + "ripper/rip.py", src, "--out", "gamedata/out", "--target", x] for x in ("pc", "wii")], log)
    print("3/3  Packing ", end="", flush=True)
    run_all([[t + "head/make_head.py", "gamedata/out"]], log)
    run_all([[t + "make_pack.py", "--used", "used_files.txt", "--disc", "gamedata/out/" + x] for x in ("pc", "wii")], log)
    run_all([[t + "make_3ds.py", "--used", "used_files.txt", "--disc"]], log)
    for x in ("pc", "wii", "3ds"):  # our own songs, radio, voices, sounds, texts and loading pictures: ready made packs (tools/make_release.py)
        shutil.copytree(os.path.join(SETUP, "own", x), os.path.join(out, x), dirs_exist_ok=True)
    with open(os.path.join(out, "wii", "music.bin"), "rb") as f, open(os.path.join(out, "3ds", "music.bin"), "wb") as o:
        o.write(music_3ds(f.read()))
    sd_card(base, "wii", ("apps", "brw"), os.path.join(out, "wii"))
    sd_card(base, "3ds", ("3ds", "brw"), os.path.join(out, "3ds"))
    pc = os.path.join(out, "pcdata")
    os.makedirs(pc)
    for f in PACKS:
        patient(os.rename, os.path.join(out, "pc", f), os.path.join(pc, f))
    replace_dir(pc, os.path.join(base, "game", "data"))  # last: the launcher looks for this one
    try:
        patient(remove_dir, os.path.join(SETUP, "gamedata"))
    except OSError as e:  # everything is made and in place: what is left of the working files does no harm
        log.write("\nleft behind: %r\n" % (e,))


def main():
    base = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(SETUP))
    src = find_disc(os.path.join(base, "disc"))
    if not src:
        return 2
    print("\n  REDBEARD RACERS\n\n  Getting the game ready from your LEGO Racers disc. This only happens once.\n")
    t0 = time.time()
    with open(os.path.join(SETUP, "log.txt"), "w", encoding="utf-8") as log:
        try:
            make(base, src, log)
        except (Exception, SystemExit) as e:
            log.write("\nFAILED: %r\n" % (e,))
            print("\n  It did not work: %s" % e)
            return 1
        log.write("\ndone in %.0f s\n" % (time.time() - t0))
    print("\n  Done!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
