"""22-12: the weather's sounds - our own, made here: rain (a seamless loop of soft filtered noise with drops pattering in it)
and a thunder clap (a crack, then a long low rumble). Writes sfx/rain.bra and sfx/thunder.bra into the PC and Wii data
(make_pack.py packs them after).
    python -I tools/sfx_weather.py"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "ripper"))
import sound  # noqa: E402

RATE = 11025


def rain():
    rnd = random.Random(0x5241)
    n = int(RATE * 3.0)
    raw = []
    lp = lp2 = 0.0
    drop = 0.0
    for i in range(n + RATE // 4):
        w = rnd.uniform(-1, 1)
        lp += (w - lp) * 0.35            # a soft hiss
        lp2 += (lp - lp2) * 0.5
        if rnd.random() < 0.012:          # a drop
            drop = rnd.uniform(0.3, 0.9)
        d = drop * rnd.uniform(-1, 1)
        drop *= 0.82
        raw.append(lp2 * 0.55 + d * 0.35)
    fade = RATE // 4                      # the end crossfaded into the start: no click where it loops
    out = []
    for i in range(n):
        v = raw[i]
        if i < fade:
            k = i / fade
            v = raw[i] * k + raw[n + i] * (1 - k)
        out.append(int(max(-1, min(1, v)) * 16000))
    return out


def thunder():
    rnd = random.Random(0x5448)
    n = int(RATE * 4.5)
    out = []
    lp = lp2 = lp3 = 0.0
    for i in range(n):
        t = i / RATE
        w = rnd.uniform(-1, 1)
        lp += (w - lp) * 0.08             # the rumble: deep noise
        lp2 += (lp - lp2) * 0.08
        lp3 += (w - lp3) * 0.6            # the crack: bright noise at the start
        crack = lp3 * math.exp(-t * 9.0) * 0.9
        roll = 1.0 + 0.5 * math.sin(t * 5.1) * math.sin(t * 1.7 + 1.0)   # it rolls
        env = min(1.0, t / 0.02) * math.exp(-t * 0.75) * roll
        v = crack + lp2 * 7.0 * env
        if t > n / RATE - 0.3:
            v *= (n / RATE - t) / 0.3
        out.append(int(max(-1, min(1, v)) * 22000))
    return out


def main():
    root = os.path.join(os.path.dirname(__file__), "..", "gamedata", "out")
    sounds = {"rain.bra": rain(), "thunder.bra": thunder()}
    for tgt, end in (("pc", "<"), ("wii", ">")):
        d = os.path.join(root, tgt, "sfx")
        if not os.path.isdir(os.path.dirname(d)):
            continue
        os.makedirs(d, exist_ok=True)
        for name, s in sounds.items():
            with open(os.path.join(d, name), "wb") as f:
                f.write(sound.write_bra(RATE, [s], end))
            print("wrote", os.path.join(d, name))


if __name__ == "__main__":
    main()
