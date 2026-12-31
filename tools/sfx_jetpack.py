"""The jetpack's burner (jetpack.c), a loop: two CC0 recordings from freesound.org, 146770 (qubodup) and 402816 (jacksonacademyashmore),
with a sharp hiss of our own on top (small speakers play nothing of the deep rumble), pressed together so that it is loud all the time.
Writes sfx/jetpack.bra into the PC and Wii data (make_pack.py packs it after). Needs numpy and ffmpeg.
    python tools/sfx_jetpack.py <146770.mp3> <402816.mp3>"""
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "ripper"))
import sound  # noqa: E402

RATE, SECS, FADE = 22050, 2.4, 0.35


def load(path, n):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(RATE), "-f", "s16le", "-"], stdout=subprocess.PIPE, check=True).stdout
    a = np.frombuffer(raw, np.int16).astype(float)
    a = a[int(0.08 * RATE):-int(0.08 * RATE)]
    f = int(0.2 * RATE)  # (repeated with cross-fades until it is long enough)
    out, up = a, np.sin(np.linspace(0, np.pi / 2, f))
    while len(out) < n: out = np.concatenate([out[:-f], out[-f:] * up[::-1] + a[:f] * up, a[f:]])
    return out[:n]


def band(a, lo, hi):
    s, f = np.fft.rfft(a), np.fft.rfftfreq(len(a), 1 / RATE)
    g = 1 / (1 + (lo / np.maximum(f, 1)) ** 4) / (1 + (f / hi) ** 4)
    a = np.fft.irfft(s * g, len(a))
    return a / np.sqrt(np.mean(a * a))


n, f = int((SECS + FADE) * RATE), int(FADE * RATE)
low, mid = load(sys.argv[1], n), load(sys.argv[2], n)
noise = np.random.default_rng(7).standard_normal(n)
flutter = np.interp(np.arange(n), np.arange(0, n + 500, 500), np.random.default_rng(3).uniform(0.7, 1.3, n // 500 + 2))  # (it is never quite even)
x = 0.75 * band(low, 60, 400) + 0.9 * band(mid, 150, 1500) + 0.75 * band(noise, 900, 5000) * flutter
x = np.tanh(x * 0.75)
up = np.sin(np.linspace(0, np.pi / 2, f))  # the end runs into the beginning
x = np.concatenate([x[-f:] * up[::-1] + x[:f] * up, x[f:-f]])
x *= 30000 / np.abs(x).max()
s = [int(v) for v in x]
print("jetpack: %.2f s, rms %.1f dB" % (len(s) / RATE, 20 * np.log10(np.sqrt(np.mean(x * x)) / 32768)))
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "gamedata", "out")
for name, endian in (("pc", "<"), ("wii", ">")):
    with open(os.path.join(root, name, "sfx", "jetpack.bra"), "wb") as o: o.write(sound.write_bra(RATE, [s], endian))
