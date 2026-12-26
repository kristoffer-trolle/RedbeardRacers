"""Generic reader for LEGO Racers' tokenized binary files (GDB, MDB, TDB, ...).

Token stream, little endian. Reverse engineered from the files themselves:
  0x02 string (NUL terminated)   0x03 f32        0x04 i32
  0x05 '{'  0x06 '}'             0x07 '[' <int token> ']' 0x08
  0x0B u8   0x0C u8   0x0D i16   0x0E u16
  0x0F i16/4096  0x10 i16/32  0x11 i16 as float  0x12 u8/127   (quantised floats)
  0x13 <u16>   extended keyword (id > 0xFF)
  0x14 <u16 n> <token T>  -> T repeated n times, each with its own inline payload
  0x15 <i32>   shorthand for '[' i32 ']'
  0x16 <slot 0x17..0x26> <u8 n> <n tokens>  -> defines macro <slot>; using the slot
       byte later expands those tokens (keywords inside cost 0 bytes)
  bytes >= 0x27 are keywords (meaning depends on file type).
(Verified against the decompiled engine's GolBinParser.)
Output: flat event list [(kind, value)], kinds: key str f32 i32 int open close
  count rec(id, values) recs(id, [values...]).
"""
import struct
import sys

VAL = {0x03: ("<f", 4), 0x04: ("<i", 4), 0x0B: ("<B", 1), 0x0C: ("<B", 1),
       0x0D: ("<h", 2), 0x0E: ("<H", 2)}
QFLOAT = {0x0F: 1.0 / 4096, 0x10: 1.0 / 32, 0x11: 1.0}  # i16 * scale


class LRBinError(Exception):
    pass


def parse(data):
    ev, structs, p, n = [], {}, 0, len(data)

    def rec(sid):
        nonlocal p
        out = []
        for t in structs[sid]:
            if t in QFLOAT:
                out.append(struct.unpack_from("<h", data, p)[0] * QFLOAT[t])
                p += 2
            elif t == 0x12:
                out.append(data[p] / 127.0)
                p += 1
            elif t in VAL:
                fmt, sz = VAL[t]
                out.append(struct.unpack_from(fmt, data, p)[0])
                p += sz
            elif t == 0x02:
                e = data.index(b"\0", p)
                out.append(data[p:e].decode("latin-1"))
                p = e + 1
            else:
                out.append(("key", t))
        return out

    while p < n:
        t = data[p]
        p += 1
        if t == 0x02:
            e = data.index(b"\0", p)
            ev.append(("str", data[p:e].decode("latin-1")))
            p = e + 1
        elif t in VAL:
            fmt, sz = VAL[t]
            ev.append(("f32" if t == 3 else "int", struct.unpack_from(fmt, data, p)[0]))
            p += sz
        elif t in QFLOAT:
            ev.append(("f32", struct.unpack_from("<h", data, p)[0] * QFLOAT[t]))
            p += 2
        elif t == 0x12:
            ev.append(("f32", data[p] / 127.0))
            p += 1
        elif t == 0x13:
            ev.append(("key", 0x100 + struct.unpack_from("<H", data, p)[0]))
            p += 2
        elif t == 0x15:
            ev.append(("count", struct.unpack_from("<i", data, p)[0]))
            p += 4
        elif t == 0x05:
            ev.append(("open", None))
        elif t == 0x06:
            ev.append(("close", None))
        elif t == 0x07:
            ct = data[p]
            if ct not in VAL or ct == 0x03:
                raise LRBinError("bad [count] at %#x" % (p - 1))
            fmt, sz = VAL[ct]
            if data[p + 1 + sz] != 0x08:
                raise LRBinError("bad [count] at %#x" % (p - 1))
            ev.append(("count", struct.unpack_from(fmt, data, p + 1)[0]))
            p += 2 + sz
        elif t == 0x14:
            cnt = struct.unpack_from("<H", data, p)[0]
            sid = data[p + 2]
            p += 3
            if sid in (0x05, 0x06):  # repeated braces
                ev.extend([("open" if sid == 0x05 else "close", None)] * cnt)
            elif sid == 0x02:  # array of strings
                arr = []
                for _ in range(cnt):
                    e = data.index(b"\0", p)
                    arr.append(data[p:e].decode("latin-1"))
                    p = e + 1
                ev.append(("arr", arr))
            elif sid in QFLOAT or sid == 0x12:
                vs = 1 if sid == 0x12 else 2
                vals = (list(data[p:p + cnt]) if sid == 0x12 else
                        list(struct.unpack_from("<%dh" % cnt, data, p)))
                sc = 1 / 127.0 if sid == 0x12 else QFLOAT[sid]
                ev.append(("arr", [v * sc for v in vals]))
                p += cnt * vs
            elif sid in VAL:  # plain array of one value type
                vf, vs = VAL[sid]
                ev.append(("arr", list(struct.unpack_from("<%d%s" % (cnt, vf[1]), data, p))))
                p += cnt * vs
            elif sid in structs:
                ev.append(("recs", (sid, [rec(sid) for _ in range(cnt)])))
            else:
                raise LRBinError("repeat of undefined struct %#x at %#x" % (sid, p))
        elif t == 0x16:
            sid, nf = data[p], data[p + 1]
            structs[sid] = list(data[p + 2:p + 2 + nf])
            p += 2 + nf
        elif t >= 0x17:
            if t in structs:
                ev.append(("rec", (t, rec(t))))
            else:
                ev.append(("key", t))
        else:
            raise LRBinError("unknown token %#x at %#x" % (t, p - 1))
    return ev


def flatten(ev):
    """Yield scalars and ('key', k) tuples in stream order.

    The original encoder packs one logical list in many ways (batched records,
    arrays, loose ints, tiny structs), so readers must treat list bodies as a
    flat value stream and chunk it themselves.
    """
    for k, v in ev:
        if k in ("str", "f32", "int"):
            yield v
        elif k == "key":
            yield ("key", v)
        elif k == "arr":
            yield from v
        elif k == "rec":
            yield from v[1]
        elif k == "recs":
            for r in v[1]:
                yield from r


def blocks(ev):
    """Split top level into [(key, count_or_None, inline_values, body_events)]."""
    out, i, n = [], 0, len(ev)
    while i < n:
        k, v = ev[i]
        if k != "key":
            raise LRBinError("expected key at top level, got %s" % k)
        i += 1
        cnt, inline, body = None, [], []
        if i < n and ev[i][0] == "count":
            cnt = ev[i][1]
            i += 1
        while i < n and ev[i][0] not in ("key", "open"):
            inline.append(ev[i])
            i += 1
        if i < n and ev[i][0] == "open":
            depth, i = 1, i + 1
            while depth:
                if ev[i][0] == "open":
                    depth += 1
                elif ev[i][0] == "close":
                    depth -= 1
                if depth:
                    body.append(ev[i])
                i += 1
        out.append((v, cnt, list(flatten(inline)), body))
    return out


def dump(ev, out=sys.stdout):
    ind = 0
    for k, v in ev:
        if k == "close":
            ind -= 1
        if k == "recs":
            out.write("  " * ind + "recs %#x x%d %s\n" % (v[0], len(v[1]), v[1][:2]))
        elif k == "key":
            out.write("  " * ind + "key %#x\n" % v)
        else:
            out.write("  " * ind + "%s %r\n" % (k, v))
        if k == "open":
            ind += 1


if __name__ == "__main__":
    import os
    if sys.argv[1] == "dump":
        dump(parse(open(sys.argv[2], "rb").read()))
    elif sys.argv[1] == "scan":  # parse every file with given extensions under a dir
        exts = tuple("." + e.upper() for e in sys.argv[3:])
        ok = bad = 0
        for root, _, files in os.walk(sys.argv[2]):
            for f in files:
                if f.upper().endswith(exts):
                    try:
                        parse(open(os.path.join(root, f), "rb").read())
                        ok += 1
                    except Exception as e:
                        bad += 1
                        if bad <= 15:
                            print(os.path.join(root, f), e)
        print("ok", ok, "failed", bad)
