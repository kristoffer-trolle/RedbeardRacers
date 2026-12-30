"""The Brickosaurus' two roars (kaiju.c), from CC0 recordings on freesound.org: 810951 (Logicogonist) and 826788 (Ovkovko).
Writes sfx/kaiju_roar0.bra and kaiju_roar1.bra into the PC and Wii data (make_pack.py packs them after).
    python -I tools/sfx_kaiju.py <long howl.mp3> <snarl.mp3>"""
import os
import subprocess
import sys
from array import array

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "ripper"))
import sound  # noqa: E402

RATE = 16000


def load(path, pitch, secs):
    f = "aresample=48000,asetrate=%d,aresample=%d,highpass=f=45,silenceremove=start_periods=1:start_threshold=-35dB,atrim=0:%.2f,afade=t=out:st=%.2f:d=0.5" % (
        int(48000 * pitch), RATE, secs, secs - 0.5)
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-af", f, "-ac", "1", "-f", "s16le", "-"], stdout=subprocess.PIPE, check=True).stdout
    a = array("h", raw)
    top = max(1, max(abs(v) for v in a))
    return [int(v * 30000 / top) for v in a]


root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "gamedata", "out")
for k, (path, pitch, secs) in enumerate(((sys.argv[1], 0.8, 4.2), (sys.argv[2], 0.7, 3.2))):
    s = load(path, pitch, secs)
    for name, endian in (("pc", "<"), ("wii", ">")):
        with open(os.path.join(root, name, "sfx", "kaiju_roar%d.bra" % k), "wb") as f:
            f.write(sound.write_bra(RATE, [s], endian))
    print("kaiju_roar%d: %.1f s" % (k, len(s) / RATE))
