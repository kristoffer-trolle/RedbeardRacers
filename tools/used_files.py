"""Finds the data files the game really opens (round 69), so pack.bin only holds those.

Runs the PC exe through a few scenes with BRW_LOGFILES=1 (+ sound forced on: test runs are silent otherwise) and writes
the union of the logged paths to <data>/../used_files.txt (one path per line, relative to the data folder).
make_pack.py --used <that file> then packs only these (+ menudata/partdb/ whole: the designer/tailor load parts by name
at run time, + every .txt). Almost everything is loaded when the game starts, so a few scenes are enough.
Re-run after ripping again or adding data the game loads (new models/sounds in the code).

   python -I tools/used_files.py build-test/brw.exe gamedata/out/pc     (adds to the list; --fresh: a new one)"""
import os
import subprocess
import sys
import tempfile

SCENES = [
    {"BRW_AUTODRIVE": "2", "BRW_SHOT_FRAME": "900"},
    {"BRW_SPAWN": "-1430,-80", "BRW_SPAWN_Y": "462", "BRW_RAID": "3", "BRW_SHOT_FRAME": "600"},  # Ice Planet
    {"BRW_SPAWN": "-1676,-300", "BRW_SPAWN_Y": "-33", "BRW_SHOT_FRAME": "600"},                  # the space base
    {"BRW_BUILD_ALL": "1", "BRW_SHIP": "1", "BRW_SHOT_FRAME": "600"},
    {"BRW_TEST_SHOP": "7", "BRW_DESIGN_SWEEP": "1", "BRW_SHOT_FRAME": "3000"},                    # the barracks' designer
    {"BRW_TEST_SHOP": "8", "BRW_DESIGN_SWEEP": "1", "BRW_SHOT_FRAME": "3000"},                    # the tailor
    {"BRW_SPAWN": "-1640,0,taxi", "BRW_SHOT_FRAME": "600"},                                        # a taxi and its song
    {"BRW_TITLE": "1", "BRW_SHOT_FRAME": "200"},                                                   # the title screen (its voice)
]


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    exe, data = os.path.abspath(sys.argv[1]), sys.argv[2].replace("\\", "/").rstrip("/")
    used = set()
    tmp = tempfile.mkdtemp()
    for i, sc in enumerate(SCENES):
        env = dict(os.environ, BRW_DATA=data, BRW_LOGFILES="1", BRW_AUDIO_FORCE="1",
                   BRW_AUDIO_WAV=os.path.join(tmp, "a.raw"), BRW_SHOT=os.path.join(tmp, "s.tga"), **sc)
        out = subprocess.run([exe], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                             encoding="utf-8", errors="replace", timeout=600).stdout
        n = 0
        for line in out.splitlines():
            k = line.find("file: ")
            if k < 0:
                continue
            p = line[k + 6:].strip().replace("\\", "/")
            j = p.find(data + "/")
            if j >= 0:
                used.add(p[j + len(data) + 1:])
                n += 1
        print("scene %d: %d files opened" % (i + 1, n))
    for f in ("a.raw", "s.tga"):
        try:
            os.remove(os.path.join(tmp, f))
        except OSError:
            pass
    dst = os.path.join(os.path.dirname(data), "used_files.txt")
    if "--fresh" not in sys.argv and os.path.exists(dst):  # (files no scene here opens stay on the list: a song only a taxi plays ...)
        used.update(open(dst, encoding="utf-8").read().split("\n"))
    used = sorted(u for u in used if u and os.path.exists(os.path.join(data, u)))
    with open(dst, "w", encoding="utf-8") as o:
        o.write("\n".join(used) + "\n")
    print("%s: %d files" % (dst, len(used)))


if __name__ == "__main__":
    main()
