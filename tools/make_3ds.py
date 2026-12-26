"""21-12 ("the 3DS speaker is poor - use the Wii's lower sound quality there"): builds gamedata/out/3ds, the 3DS's data -
gamedata/out/pc (little endian; the textures made the 3DS GPU's own 16-bit, 22-12) but every sound at the Wii's lower rate where the Wii has one (voices 12 kHz
instead of 16, ...): the Wii's .bra with its header turned little endian (the packed blocks are little endian on every target).
Only what the 3DS reads goes in: own.bin, music.bin, pack.bin (make_pack.py) and loading*.img (the loose files stay in gamedata/out/pc).
Run after make_pack.py (it uses the same used-files list):

   python -I tools/make_3ds.py [--used gamedata/out/used_files.txt] [--disc]   (--disc: only pack.bin, a player's setup)

The SD card / Azahar: data/ = gamedata/out/3ds (robocopy /MIR)."""
import os
import shutil
import struct
import sys

sys.path.insert(0, os.path.dirname(__file__))
import make_pack  # noqa: E402

PC, WII, OUT = "gamedata/out/pc", "gamedata/out/wii", "gamedata/out/3ds"
stats = {"wii": 0, "pc": 0, "saved": 0, "tex": 0, "tex_saved": 0}


def _pow2(v):
    p = 8
    while p < v and p < 1024:
        p <<= 1
    return p


_MORTON = [(x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3) for y in range(8) for x in range(8)]


def texture(rel):
    """22-12: a PC .brt (RGBA8) -> the 3DS GPU's own 16-bit texture, laid out as render_c3d.c tex_fill makes it (power of two,
    nearest-stretched, 8x8 Morton tiles, top row first): "BRT1", u16 W, u16 H, u8 fmt (2 = RGBA5551, 3 = RGBA4 when it has soft
    alpha), u8 flags, pad to 32, then W*H u16 little endian. Half of RGBA8, and the 3DS copies it as it is."""
    d = open(os.path.join(PC, rel), "rb").read()
    if len(d) < 12 or d[:4] != b"BRT1":
        return None
    w, h, fmt, flags = struct.unpack("<HHBB", d[4:10])
    if fmt != 0 or len(d) < 12 + w * h * 4 or w <= 0 or h <= 0:
        return None
    px = d[12:12 + w * h * 4]
    a = px[3::4]
    alpha = any(v < 250 for v in a)
    soft = any(8 < v < 248 for v in a)
    W, H = _pow2(w), _pow2(h)
    out = [0] * (W * H)
    for y in range(H):
        sy = y * h // H
        ty = H - 1 - y
        tbase = (ty >> 3) * (W >> 3)
        mrow = (ty & 7) * 8
        row = sy * w
        for x in range(W):
            i = (row + x * w // W) * 4
            r, g, b, al = px[i], px[i + 1], px[i + 2], px[i + 3]
            if soft:
                c = (r >> 4) << 12 | (g >> 4) << 8 | (b >> 4) << 4 | (al >> 4)
            else:
                c = (r >> 3) << 11 | (g >> 3) << 6 | (b >> 3) << 1 | (1 if (not alpha or al >= 128) else 0)
            out[(tbase + (x >> 3)) * 64 + _MORTON[mrow + (x & 7)]] = c
    head = b"BRT1" + struct.pack("<HHBBH", W, H, 3 if soft else 2, flags, 0)
    b = head + b"\0" * (32 - len(head)) + struct.pack("<%dH" % (W * H), *out)
    stats["tex"] += 1
    stats["tex_saved"] += len(d) - len(b)
    return b


def data3ds(rel):
    """the 3DS's bytes for a file in the pack (None: the PC's file as it is)"""
    return texture(rel) if rel.endswith(".brt") else sound(rel)


def sound(rel):
    """the 3DS's bytes for a .bra (None: the PC's file as it is)"""
    if not rel.endswith(".bra"):
        return None
    w = os.path.join(WII, rel)
    p = os.path.join(PC, rel)
    ph = open(p, "rb").read(12)
    vorbis = ph[:4] == b"BRA3"  # (22-12: the PC's Ogg Vorbis - the 3DS does not decode it: always the Wii's ADPCM)
    if not os.path.exists(w):
        if vorbis:
            sys.exit("make_3ds: %s is Vorbis on the PC and missing in %s" % (rel, WII))
        stats["pc"] += 1
        return None
    wb = open(w, "rb").read()
    if len(wb) < 32 or wb[:4] != b"BRA2" or (ph[:4] != b"BRA2" and not vorbis):
        if vorbis:
            sys.exit("make_3ds: %s is Vorbis on the PC and not BRA2 in %s" % (rel, WII))
        stats["pc"] += 1
        return None
    wr, wn, wc = struct.unpack(">III", wb[4:16])
    pr = struct.unpack("<I", ph[4:8])[0]
    if wr >= pr and not vorbis:  # (the same quality: the PC's)
        stats["pc"] += 1
        return None
    stats["wii"] += 1
    if not vorbis:
        stats["saved"] += os.path.getsize(p) - len(wb)
    return wb[:4] + struct.pack("<III", wr, wn, wc) + wb[16:]


if __name__ == "__main__":
    args, used = sys.argv[1:], None
    if args[:1] == ["--used"]:
        with open(args[1], encoding="utf-8") as f:
            used = set(l.strip() for l in f if l.strip())
        args = args[2:]
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(PC):
        if f.startswith("loading") and f.endswith(".img"):
            shutil.copy2(os.path.join(PC, f), os.path.join(OUT, f))
    make_pack.packs(PC, used, OUT, "3ds", read=data3ds, parts=("disc",) if args[:1] == ["--disc"] else ("own", "music", "disc"))
    print("3ds: %d sounds at the Wii's rate, %d as on the PC, %.1f MB less; %d textures 16-bit, %.1f MB less"
          % (stats["wii"], stats["pc"], stats["saved"] / 1048576.0, stats["tex"], stats["tex_saved"] / 1048576.0))
