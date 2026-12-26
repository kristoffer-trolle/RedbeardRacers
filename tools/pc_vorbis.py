"""22-12: the PC's songs, radio, voices and loading / title songs as Ogg Vorbis - about 3x smaller than BRA2 (ADPCM). Only the
PC (src/audio/vorbis.c, stb_vorbis): the Wii / 3DS keep BRA2, which costs them no CPU to decode (tools/make_3ds.py takes the
Wii's file for every BRA3 on the PC).

"BRA3": "BRA3", u32 rate, u32 nsamples, u32 channels (1), pad to 32 (little endian, as BRA1/BRA2 on the PC), then an Ogg
Vorbis stream (mono, at the same rate). The header lets the game size its buffers and the tools read the length without decoding.

   python -I tools/pc_vorbis.py [gamedata/out/pc]

Every BRA1 / BRA2 .bra under music/, radio/, voices_tts/ and load/ becomes BRA3 (in place; BRA3 skipped). make_pack.py runs it
for a data folder named "pc" before it packs. Needs ffmpeg with libvorbis (not there: nothing is changed - the game reads both)."""
import os
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "ripper"))
import sound  # noqa: E402

DIRS = ("music", "radio", "voices_tts", "load")
QUALITY = "5"  # (libvorbis -q 5: ~61 kbit/s for a 22 kHz mono song - about a 96-112 kbit/s MP3)
JOBS = 2       # (two encoders at a time: the machine runs other things)


def encode(ff, path):
    d = open(path, "rb").read(4)
    if d not in (b"BRA1", b"BRA2"):
        return 0, 0
    r = sound.read_bra(path)
    if not r:
        return 0, 0
    rate, n, ch, pcm = r
    if ch != 1 or n == 0:
        return 0, 0
    ogg = subprocess.run([ff, "-v", "error", "-f", "s16le", "-ar", str(rate), "-ac", "1", "-i", "-",
                          "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact",
                          "-c:a", "libvorbis", "-q:a", QUALITY, "-f", "ogg", "-"],
                         input=pcm, check=True, capture_output=True).stdout
    head = b"BRA3" + struct.pack("<III", rate, n, 1)
    out = head + b"\0" * (32 - len(head)) + ogg
    before = os.path.getsize(path)
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(out)
    os.replace(tmp, path)
    return before, len(out)


def convert(root):
    ff = sound.ffmpeg()
    if not ff or b"libvorbis" not in subprocess.run([ff, "-hide_banner", "-encoders"], capture_output=True).stdout:
        print("pc_vorbis: no ffmpeg with libvorbis - the PC's sounds stay BRA2")
        return
    files = []
    for d in DIRS:
        for dp, _dn, fn in os.walk(os.path.join(root, d)):
            files += [os.path.join(dp, f) for f in fn if f.endswith(".bra")]
    with ThreadPoolExecutor(JOBS) as ex:
        res = [r for r in ex.map(lambda p: encode(ff, p), sorted(files)) if r[0]]
    if res:
        a, b = sum(r[0] for r in res), sum(r[1] for r in res)
        print("pc_vorbis: %d files %.1f MB -> %.1f MB" % (len(res), a / 1048576.0, b / 1048576.0))


if __name__ == "__main__":
    convert(sys.argv[1] if len(sys.argv) > 1 else "gamedata/out/pc")
