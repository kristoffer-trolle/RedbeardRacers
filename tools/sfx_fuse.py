"""21-12: the lit fuse (the mine's TNT) - our own, made here: a hiss of filtered noise with sparks crackling in it, ~2.2 s
(the TNT's fuse time). Writes sfx/fuse.bra into the PC and Wii data (make_pack.py packs it after).
    python -I tools/sfx_fuse.py"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "ripper"))
import sound  # noqa: E402

RATE = 22050
LEN = 2.2


def make():
    rnd = random.Random(0x4655)
    n = int(RATE * LEN)
    out = []
    lp = hp = 0.0
    crack = 0.0
    for i in range(n):
        t = i / RATE
        w = rnd.uniform(-1, 1)
        lp += (w - lp) * 0.55           # (a bright hiss: noise, the lowest rumble taken out)
        hp = lp - (hp * 0.0 + lp) * 0.08
        hiss = lp * (0.32 + 0.08 * math.sin(t * 37.0) + 0.06 * math.sin(t * 11.3))
        if rnd.random() < 0.0016:       # a spark pops
            crack = rnd.uniform(0.6, 1.0)
        spark = crack * rnd.uniform(-1, 1)
        crack *= 0.93
        env = min(1.0, t / 0.04) * min(1.0, (LEN - t) / 0.05)
        out.append(int(max(-1, min(1, (hiss + spark * 0.7) * env)) * 20000))
    return out


def main():
    root = os.path.join(os.path.dirname(__file__), "..", "gamedata", "out")
    s = make()
    for tgt, end in (("pc", "<"), ("wii", ">")):
        d = os.path.join(root, tgt, "sfx")
        if not os.path.isdir(os.path.dirname(d)):
            continue
        os.makedirs(d, exist_ok=True)
        with open(os.path.join(d, "fuse.bra"), "wb") as f:
            f.write(sound.write_bra(RATE, [s], end))
        print("wrote", os.path.join(d, "fuse.bra"))


if __name__ == "__main__":
    main()
