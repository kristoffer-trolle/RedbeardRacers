"""The parrot's squawk (parrot.c), from a CC0 recording on freesound.org: 879960 (a blue-and-gold macaw), twice with a short gap.
Writes sfx/parrot.bra into the PC and Wii data (make_pack.py packs it after).
    python -I tools/sfx_parrot.py <squawk.mp3>"""
import os
import subprocess
import sys
from array import array

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "ripper"))
import sound  # noqa: E402

RATE = 16000


def load(path, pitch):
    f = "aresample=48000,asetrate=%d,aresample=%d,highpass=f=200" % (int(48000 * pitch), RATE)
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-af", f, "-ac", "1", "-f", "s16le", "-"], stdout=subprocess.PIPE, check=True).stdout
    a = array("h", raw)
    top = max(1, max(abs(v) for v in a))
    return [int(v * 30000 / top) for v in a]


s = load(sys.argv[1], 1.0) + [0] * int(RATE * 0.05) + load(sys.argv[1], 1.08)
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "gamedata", "out")
for name, endian in (("pc", "<"), ("wii", ">")):
    with open(os.path.join(root, name, "sfx", "parrot.bra"), "wb") as f:
        f.write(sound.write_bra(RATE, [s], endian))
print("parrot: %.1f s" % (len(s) / RATE))
