"""LEGO Racers custom .BMP -> .brt texture.

LR .BMP layout (little endian):
  u8 bits (4/8 = paletted, 0x98 = RGB variant), u8 ncolors-1, u16 w, u16 h,
  ncolors * (B,G,R), then blocks until EOF: u16 raw_len, u16 len, len bytes.
  len == raw_len -> stored; otherwise compressed (see decompress_block).
BRT v1: 'BRT1' u16 w u16 h u8 fmt u8 flags u16 pad, pixel data.
  fmt 0 = RGBA8888 (PC). flags bit0 = has transparent pixels.
"""
import struct

FMT_RGBA8 = 0


class TextureError(Exception):
    pass


def decompress_block(src, raw_len):
    """LZSS variant: first byte literal; then control bytes read MSB first,
    bit 0 = literal byte, bit 1 = backref: t, lo -> offset=((t>>4)<<8)|lo
    (offset 0 = end), n=t&15, length = 18-n, or next byte + 18 when n == 0."""
    out = bytearray(src[:1])
    i, n = 1, len(src)
    while i < n:
        c = src[i]
        i += 1
        for bit in range(7, -1, -1):
            if not (c >> bit) & 1:
                out.append(src[i])
                i += 1
                continue
            t, lo = src[i], src[i + 1]
            i += 2
            off = ((t >> 4) << 8) | lo
            if off == 0:
                if len(out) != raw_len:
                    raise TextureError("block size %d != %d" % (len(out), raw_len))
                return bytes(out)
            k = t & 15
            if k:
                ln = 18 - k
            else:
                ln = src[i] + 18
                i += 1
            for _ in range(ln):
                out.append(out[-off])
    raise TextureError("block without terminator")


def decode_bmp(b):
    """-> (w, h, rgba bytes). Raises TextureError for unsupported variants."""
    if len(b) >= 2 and b[:2] == b"BM":
        raise TextureError("standard BMP not handled")
    bits, ncol, w, h = b[0] & 0x3C, b[1] + 1, *struct.unpack_from("<HH", b, 2)
    if bits not in (4, 8, 24, 32):
        raise TextureError("unsupported bmp variant %#x" % b[0])
    p = 6
    pal = []
    if bits <= 8 and not b[0] & 0x80:
        pal = [(b[p + i * 3 + 2], b[p + i * 3 + 1], b[p + i * 3]) for i in range(ncol)]
        p += ncol * 3
    raw = bytearray()
    while p + 4 <= len(b):
        rl, ln = struct.unpack_from("<HH", b, p)
        p += 4
        chunk = b[p:p + ln]
        p += ln
        raw += chunk if ln >= rl else decompress_block(chunk, rl)
    row = (w * bits + 7) // 8  # rows are not padded
    if len(raw) < row * h:
        raise TextureError("short pixel data %d < %d" % (len(raw), row * h))
    out = bytearray(w * h * 4)
    if bits >= 24:
        bpp = bits // 8
        for i in range(w * h):
            q = (i // w) * row + (i % w) * bpp
            a = raw[q + 3] if bpp == 4 else 255
            out[i * 4:i * 4 + 4] = bytes((raw[q + 2], raw[q + 1], raw[q], a))
        return w, h, bytes(out)
    for i in range(w * h):
        if bits == 8:
            ci = raw[i]
        else:
            x, y = i % w, i // w
            byte = raw[y * row + (x >> 1)]
            ci = (byte >> 4) if (x & 1) == 0 else (byte & 15)
        r, g, bb = pal[ci] if ci < ncol else (255, 0, 255)
        out[i * 4:i * 4 + 4] = bytes((r, g, bb, 255))
    return w, h, bytes(out)


def apply_colorkey(rgba, key):
    """Pixels exactly matching the TDB colour key become fully transparent."""
    out = bytearray(rgba)
    kr, kg, kb = key
    for i in range(0, len(out), 4):
        if out[i] == kr and out[i + 1] == kg and out[i + 2] == kb:
            out[i + 3] = 0
    return bytes(out)


def flip_rows(w, h, rgba):
    row = w * 4
    return b"".join(rgba[(h - 1 - y) * row:(h - y) * row] for y in range(h))


FMT_RGB5A3_TILED = 1  # Wii GX_TF_RGB5A3: 4x4 tiles, big endian u16 per pixel


def _rgb5a3(w, h, rgba):
    """Swizzle into GX 4x4 tiles. Opaque: 1RRRRRGGGGGBBBBB, else 0AAARRRRGGGGBBBB."""
    out = bytearray()
    for ty in range(0, h, 4):
        for tx in range(0, w, 4):
            for y in range(ty, ty + 4):
                for x in range(tx, tx + 4):
                    if x < w and y < h:
                        r, g, b, a = rgba[(y * w + x) * 4:(y * w + x) * 4 + 4]
                    else:
                        r = g = b = a = 0
                    if a >= 0xE0:
                        v = 0x8000 | (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3)
                    else:
                        v = (a >> 5) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4)
                    out += struct.pack(">H", v)
    return bytes(out)


def write_brt(w, h, rgba, endian="<", target="pc"):
    flags = 1 if any(rgba[i] < 255 for i in range(3, len(rgba), 4)) else 0
    if target == "wii":
        tw, th = (w + 3) & ~3, (h + 3) & ~3
        return (b"BRT1" + struct.pack(">HHBBH", tw, th, FMT_RGB5A3_TILED, flags, 0)
                + b"\0" * 20 + _rgb5a3(w, h, rgba))  # pixel data 32-byte aligned
    return b"BRT1" + struct.pack(endian + "HHBBH", w, h, FMT_RGBA8, flags, 0) + rgba
