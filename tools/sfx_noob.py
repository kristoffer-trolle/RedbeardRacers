"""The noob's noises (noob.c) - our own, made here: a rough growl that breaks into a wet, flapping splutter of the lips.
Writes sfx/noob_rage.bra into the PC and Wii data (make_pack.py packs it after).
    python -I tools/sfx_noob.py"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "ripper"))
import sound  # noqa: E402

RATE = 22050
LEN = 1.5


class Band:
    """a two-pole resonance"""
    def __init__(self): self.a = self.b = 0.0

    def step(self, x, f, r):
        y = x * (1 - r) + 2 * r * math.cos(2 * math.pi * f / RATE) * self.a - r * r * self.b
        self.a, self.b = y, self.a
        return y


def make():
    rnd = random.Random(0x4E4F)
    n = int(RATE * LEN)
    b1, b2, b3, w1 = Band(), Band(), Band(), Band()
    ph = flap = 0.0
    out = []
    for i in range(n):
        t = i / RATE
        u = t / LEN
        f0 = 95 + 90 * math.sin(min(1, u * 1.7) * math.pi) + 16 * math.sin(t * 43) + rnd.uniform(-9, 9)
        ph = (ph + f0 / RATE) % 1.0
        buzz = (1 - 2 * ph) * (0.7 + 0.3 * math.sin(math.pi * ph)) + rnd.uniform(-0.35, 0.35)
        rough = 0.6 + 0.4 * math.sin(2 * math.pi * 31 * t + 2 * math.sin(t * 19))  # (the gravel in it)
        vow = 0.5 + 0.5 * math.sin(t * 14)  # (wah-wah: the mouth opens and shuts)
        x = b1.step(buzz, 420 + 420 * vow, 0.982) * 4 + b2.step(buzz, 1000 + 500 * vow, 0.975) * 2.5 + b3.step(buzz, 2500, 0.95)
        x *= rough
        k = min(1.0, max(0.0, (u - 0.45) / 0.12))  # the lips flap, faster and slower
        flap = (flap + (21 + 7 * math.sin(t * 7)) / RATE) % 1.0
        lips = max(0.0, math.sin(2 * math.pi * flap)) ** 2
        wet = w1.step(rnd.uniform(-1, 1), 950 + 500 * vow, 0.95) * 2.4
        x = x * (1 - k + k * lips) + wet * k * lips
        out.append(x * min(1, t / 0.03) * min(1, (LEN - t) / 0.12))
    m = max(abs(v) for v in out)
    return [int(math.tanh(2.4 * v / m) / math.tanh(2.4) * 24000) for v in out]


def main():
    root = os.path.join(os.path.dirname(__file__), "..", "gamedata", "out")
    s = make()
    for tgt, end in (("pc", "<"), ("wii", ">")):
        d = os.path.join(root, tgt, "sfx")
        if os.path.isdir(d):
            with open(os.path.join(d, "noob_rage.bra"), "wb") as f:
                f.write(sound.write_bra(RATE, [s], end))
            print("wrote", os.path.join(d, "noob_rage.bra"))


if __name__ == "__main__":
    main()
