"""LEGO Racers LEGO.JAM archive reader, stdlib only.

Layout (little endian):
  "LJAM"
  dir := u32 file_count, file_count * { char name[12], u32 offset, u32 size },
         u32 subdir_count, subdir_count * { char name[12], u32 dir_offset }
The root dir starts at offset 4. Offsets are absolute in the file.
"""
import os
import struct
import sys


def _name(b):
    return b.split(b"\0", 1)[0].decode("latin-1")


def walk(data, off=4, prefix=""):
    n = struct.unpack_from("<I", data, off)[0]
    off += 4
    for _ in range(n):
        name, foff, size = _name(data[off:off + 12]), *struct.unpack_from("<II", data, off + 12)
        yield prefix + name, foff, size
        off += 20
    n = struct.unpack_from("<I", data, off)[0]
    off += 4
    for _ in range(n):
        name, doff = _name(data[off:off + 12]), struct.unpack_from("<I", data, off + 12)[0]
        yield from walk(data, doff, prefix + name + "/")
        off += 16


def extract(jam_path, outdir):
    data = open(jam_path, "rb").read()
    if data[:4] != b"LJAM":
        raise ValueError("not a JAM archive")
    count = 0
    for path, off, size in walk(data):
        dst = os.path.join(outdir, path)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(dst, "wb") as f:
            f.write(data[off:off + size])
        count += 1
    return count


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "list":
        for p, o, s in walk(open(sys.argv[2], "rb").read()):
            print("%9d  %s" % (s, p))
    elif len(sys.argv) == 4 and sys.argv[1] == "x":
        print(extract(sys.argv[2], sys.argv[3]), "files")
    else:
        print("usage: jam.py list JAM | x JAM OUTDIR")
