"""Minimal InstallShield 5 cabinet extractor (data1.hdr + data1.cab), stdlib only.

Format knowledge follows the open-source 'unshield' project. Only what the
LEGO Racers disc needs is implemented: single volume, IS5 layout, deflate chunks.
"""
import os
import struct
import sys
import zlib

FILE_SPLIT, FILE_OBFUSCATED, FILE_COMPRESSED, FILE_INVALID = 1, 2, 4, 8


def u16(b, o): return struct.unpack_from("<H", b, o)[0]
def u32(b, o): return struct.unpack_from("<I", b, o)[0]


def cstr(b, o):
    e = b.index(b"\0", o)
    return b[o:e].decode("latin-1")


class Cab:
    def __init__(self, hdr_path, cab_path):
        self.h = open(hdr_path, "rb").read()
        self.cab_path = cab_path
        h = self.h
        if h[:4] != b"ISc(":
            raise ValueError("not an InstallShield header")
        ver = u32(h, 4)
        self.major = (ver >> 12) & 0xF if (ver >> 24) == 1 else (ver >> 12) & 0xF
        cd = u32(h, 0x0C)
        self.ft_base = cd + u32(h, cd + 0x0C)
        self.dir_count = u32(h, cd + 0x1C)
        self.file_count = u32(h, cd + 0x28)
        n = self.dir_count + self.file_count
        self.table = struct.unpack_from("<%dI" % n, h, self.ft_base)

    def dirname(self, i):
        return cstr(self.h, self.ft_base + self.table[i])

    def files(self):
        h, b = self.h, self.ft_base
        for i in range(self.file_count):
            o = b + self.table[self.dir_count + i]
            name_off, dir_idx = u32(h, o), u32(h, o + 4)
            flags = u16(h, o + 8)
            size, csize = u32(h, o + 10), u32(h, o + 14)
            data_off = u32(h, o + 18 + 0x14)
            yield dict(name=cstr(h, b + name_off), dir=self.dirname(dir_idx),
                       flags=flags, size=size, csize=csize, offset=data_off)

    def read(self, f, fp):
        if f["flags"] & (FILE_SPLIT | FILE_OBFUSCATED):
            raise NotImplementedError("split/obfuscated files not supported: " + f["name"])
        fp.seek(f["offset"])
        if not f["flags"] & FILE_COMPRESSED:
            return fp.read(f["size"])
        out, left = [], f["csize"]
        while left > 0:
            n = struct.unpack("<H", fp.read(2))[0]
            out.append(zlib.decompressobj(-15).decompress(fp.read(n)))
            left -= n + 2
        data = b"".join(out)
        if len(data) != f["size"]:
            raise ValueError("size mismatch for %s: %d != %d" % (f["name"], len(data), f["size"]))
        return data


def extract(hdr, cab, outdir, only=None):
    c = Cab(hdr, cab)
    with open(cab, "rb") as fp:
        for f in c.files():
            if f["flags"] & FILE_INVALID or not f["name"]:
                continue
            rel = os.path.join(f["dir"], f["name"]) if f["dir"] else f["name"]
            if only and not any(s.lower() in rel.lower() for s in only):
                continue
            dst = os.path.join(outdir, rel.replace("\\", os.sep))
            os.makedirs(os.path.dirname(dst) or ".", exist_ok=True)
            with open(dst, "wb") as o:
                o.write(c.read(f, fp))
            print("%10d  %s" % (f["size"], rel))


if __name__ == "__main__":
    if len(sys.argv) >= 2 and sys.argv[1] == "list":
        for f in Cab(sys.argv[2], sys.argv[3]).files():
            print("%10d %10d %2x  %s\\%s" % (f["size"], f["csize"], f["flags"], f["dir"], f["name"]))
    elif len(sys.argv) >= 5 and sys.argv[1] == "x":
        extract(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5:] or None)
    else:
        print("usage: iscab.py list HDR CAB | x HDR CAB OUTDIR [filter...]")
