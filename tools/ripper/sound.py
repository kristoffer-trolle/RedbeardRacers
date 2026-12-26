"""LEGO Racers sound effects (.PCM, music .TUN): "ALP " ADPCM -> our .bra (16-bit PCM).

ALP header (little endian): "ALP ", u32 hsize (data starts at hsize + 8), "ADPCM\0", u8 ?, u8 channels,
u32 sample rate (when hsize >= 12; else 22050). Data: High Voltage's IMA ADPCM variant
(documented by vgmstream): high nibble first, delta = ((nibble & 7) * step) >> 2 (no half-step bias),
standard IMA step/index tables, predictor and index start at 0, continuous over the whole file,
channels interleaved per byte.

.bra (ours; round 75: packed to "BRA2" afterwards by tools/bra_adpcm.c, see read_bra): "BRA1", u32 rate, u32 nsamples, u32 channels, pad to 32, s16 samples in target endian,
padded with silence to a multiple of 32 bytes (Wii DMA).
"""
import struct

STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
        97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
        724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
        4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
        18500, 20350, 22385, 24623, 27086, 29794, 32767]
INDEX = [-1, -1, -1, -1, 2, 4, 6, 8] * 2


def decode_alp(data):
    if data[:4] != b"ALP ":
        raise ValueError("not ALP")
    hsize = struct.unpack_from("<I", data, 4)[0]
    start = hsize + 8
    channels = max(1, data[15])
    rate = struct.unpack_from("<I", data, 16)[0] if start >= 0x14 else 22050
    pred, idx = [0] * channels, [0] * channels
    out = [[] for _ in range(channels)]
    for k, b in enumerate(data[start:]):
        c = k % channels
        p, i = pred[c], idx[c]
        for n in (b >> 4, b & 15):
            d = ((n & 7) * STEP[i]) >> 2
            p = p - d if n & 8 else p + d
            p = -32768 if p < -32768 else 32767 if p > 32767 else p
            i = i + INDEX[n]
            i = 0 if i < 0 else 88 if i > 88 else i
            out[c].append(p)
        pred[c], idx[c] = p, i
    return rate, out


def write_bra(rate, chans, endian, remove_dc=False):
    """mono: chans[0]; stereo is interleaved"""
    n = len(chans[0])
    if remove_dc:
        chans = [[x - sum(c) // max(1, len(c)) for x in c] for c in chans]
    inter = [chans[c][i] for i in range(n) for c in range(len(chans))]
    body = struct.pack(endian + "%dh" % len(inter), *[max(-32768, min(32767, x)) for x in inter])
    body += b"\0" * (-len(body) % 32)
    head = b"BRA1" + struct.pack(endian + "III", rate, n, len(chans))
    head += b"\0" * (32 - len(head))
    return head + body


def ffmpeg():
    """ffmpeg on PATH, or WinGet's (None if there is none)"""
    import os as _os
    import shutil
    f = shutil.which("ffmpeg")
    if f:
        return f
    base = _os.path.join(_os.environ.get("LOCALAPPDATA", ""), "Microsoft", "WinGet", "Packages")
    for root, _dirs, files in _os.walk(base):
        if "ffmpeg.exe" in files:
            return _os.path.join(root, "ffmpeg.exe")
    return None


def read_bra(path):
    """any of the game's .bra files -> (rate, n, channels, little-endian s16 bytes). BRA2 (packed, round 75) is unpacked by
    build-test/bra_adpcm.exe (tools/bra_adpcm.c) through a temporary .wav, BRA3 (the PC's Ogg Vorbis) by ffmpeg. None if it is not a .bra"""
    import os as _os
    import subprocess
    import tempfile
    d = open(path, "rb").read()
    if d[:4] == b"BRA2":
        exe = _os.path.join(_os.path.dirname(__file__), "..", "..", "build-test", "bra_adpcm.exe")
        fd, tmp = tempfile.mkstemp(suffix=".wav")
        _os.close(fd)
        try:
            subprocess.run([exe, "--wav", path, tmp], check=True, capture_output=True)
            w = open(tmp, "rb").read()
        finally:
            _os.remove(tmp)
        rate = struct.unpack_from("<I", w, 24)[0]
        pcm = w[44:]
        return rate, len(pcm) // 2, 1, pcm
    if d[:4] == b"BRA3":  # (22-12, the PC's: Ogg Vorbis after the header - tools/pc_vorbis.py; decoded by ffmpeg)
        rate, n = struct.unpack_from("<II", d, 4)
        pcm = subprocess.run([ffmpeg(), "-v", "error", "-i", "-", "-ac", "1", "-ar", str(rate), "-f", "s16le", "-"],
                             input=d[32:], check=True, capture_output=True).stdout[:n * 2]
        return rate, len(pcm) // 2, 1, pcm
    if d[:4] != b"BRA1":
        return None
    end = "<" if struct.unpack_from("<I", d, 4)[0] < 200000 else ">"
    rate, n, ch = struct.unpack_from(end + "III", d, 4)
    pcm = d[32:32 + n * ch * 2]
    if end == ">":  # (Wii data: swap to little endian)
        a = bytearray(pcm)
        a[0::2], a[1::2] = pcm[1::2], pcm[0::2]
        pcm = bytes(a)
    return rate, n, ch, pcm
