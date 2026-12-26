"""LEGO Racers' brick library (MENUDATA/PIECEDB/LPIECEHI.LEB) -> menudata/piecedb/bricks.bpl for the car builder.

LEB (token file, read with lrbin; layout documented by the LEGO Racers decompilation, isledecomp/racers - used as
documentation only):
  27 pieces    { "name" type shape_offset command_count index_offset } x n
  28 indices   u16 command stream per piece. A command word: bits 12-13 mode (0 = triangle, 0x1000 = textured triangle,
               0x2000 = quad: one more corner that turns the previous triangle into a quad, the new corner opposite its
               first), bit 14 = a normal index per corner, bit 15 = keep the previous normal, bits 0-10 = material
               (0..2 = the brick's own colour, 3.. = LPIECEHI.MDB material by index). Then per corner: position index,
               [normal index (bit 14, or only the first corner)], [texture coordinate index (textured)].
  29 positions s16 x y z / 256 (x, y in studs, z in plates; a brick = 3 plates)
  2A normals   s8 x y z (127 = 1)
  2B uvs       s16 u v / 1024
  2C shapes    u8 pairs: {width, depth} then width*depth cells {top | 0x80 stud on top, bottom | 0x80 rests on studs
               | 0x40}, then the part type (u16 as two bytes). Cell (x, y) = index x * depth + y.
The car builder grid is 10 x 6 studs; the chassis is a piece too (CRchas0 = Captain Redbeard's), the studs are the
piece "Cylinder" (type 0x800) put on every cell whose top is free.

BPL1 (target endianness):
  'BPL1' u16 npieces u16 ntex u16 ncolors u16 pad u32 nverts u32 ntris u32 ncells
  colours  ncolors * { char name[12]; u8 rgb[3]; u8 pad }            (L_COLORS.LEB order, rgb from the MDB)
  textures ntex    * { char path[48] }                               (data-relative .brt)
  pieces   npieces * { char name[12]; u16 type; u8 w, d; u32 vfirst; u32 vcount; u32 tfirst; u32 tcount; u32 cfirst }
  cells    ncells  * { u8 top, bottom }
  verts    nverts  * { s16 pos[3] (1/256); s16 uv[2] (1/1024); s8 n[3]; u8 tex (0 none, k = textures[k-1]);
                       u8 rgb[3]; u8 flags (1 = the brick's colour,
                       2 = its underside (darker), 3 = its colour on the stud texture); u8 pad[2] }  (20 B)
  tris     ntris   * u16[3] (vertex index within the piece)
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lrbin  # noqa: E402
import model  # noqa: E402
import texture  # noqa: E402


def _flat(ev, key):
    out, on = [], False
    for e in ev:
        if e[0] == "key":
            on = e[1] == key
            continue
        if not on:
            continue
        if e[0] == "arr":
            out += list(e[1])
        elif e[0] in ("int", "float", "str"):
            out.append(e[1])
    return out


def _mdb_list(mdb):
    """the MDB's materials in file order (a command's material index points into this)"""
    mats = model.read_materials(mdb)
    return list(mats.items())


def convert(piecedb_files, out_dir, endian, target):
    """piecedb_files: NAME.EXT (upper case) -> path. Writes <out_dir>/menudata/piecedb/bricks.bpl (+ textures)."""
    E = endian
    ev = lrbin.parse(open(piecedb_files["LPIECEHI.LEB"], "rb").read())
    P, I, V, N, T, S = (_flat(ev, k) for k in (0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C))
    pieces, k = [], 0
    while k + 4 < len(P):
        if isinstance(P[k], str) and not isinstance(P[k + 1], str):
            pieces.append((P[k], int(P[k + 1]), int(P[k + 2]), int(P[k + 3]), int(P[k + 4])))
            k += 5
        else:
            k += 1
    pos = [(V[i], V[i + 1], V[i + 2]) for i in range(0, len(V) - 2, 3)]
    nrm = [tuple(int(x) if int(x) < 128 else int(x) - 256 for x in N[i:i + 3]) for i in range(0, len(N) - 2, 3)]
    uvs = [(T[i], T[i + 1]) for i in range(0, len(T) - 1, 2)]
    cells = [(int(S[i]) & 255, int(S[i + 1]) & 255) for i in range(0, len(S) - 1, 2)]

    mats = _mdb_list(open(piecedb_files["LPIECEHI.MDB"], "rb").read())
    tinfo = model.read_textures(open(piecedb_files["LPIECEHI.TDB"], "rb").read())
    colnames = [v for e in lrbin.parse(open(piecedb_files["L_COLORS.LEB"], "rb").read()) if e[0] == "arr"
                for v in e[1] if isinstance(v, str)]
    matd = dict(mats)
    colours = []
    for c in colnames:
        m = matd.get(c) or matd.get({"biege": "beige"}.get(c, c))
        rgb = m["diffuse"][:3] if m else (200, 200, 200)
        colours.append((c, rgb))

    texs = []  # data-relative .brt paths

    def tex_slot(name):
        if not name:
            return 0
        src = piecedb_files.get(name.upper() + ".BMP")
        if not src:
            return 0
        rel = "menudata/piecedb/" + name.lower() + ".brt"
        if rel not in texs:
            w, h, rgba = texture.decode_bmp(open(src, "rb").read())
            info = tinfo.get(name.lower(), {"key": None, "flip": True})
            if info["key"]:
                rgba = texture.apply_colorkey(rgba, info["key"])
            if info["flip"]:
                rgba = texture.flip_rows(w, h, rgba)
            dst = os.path.join(out_dir, rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            open(dst, "wb").write(texture.write_brt(w, h, rgba, endian, target))
            texs.append(rel)
        return texs.index(rel) + 1

    vout, tout, cout, pout = [], [], [], []
    for name, ptype, so, cnt, off in pieces:
        w, d = cells[so]
        pc = cells[so + 1:so + 1 + w * d]
        vmap, tris = {}, []
        c, prev, has_t, has_n, nidx = off, None, False, False, 0

        def corner(pi, ni, ti, mat):
            key = (pi, ni, ti, mat)
            if key not in vmap:
                x, y, z = pos[pi]
                u, v = uvs[ti] if ti is not None and ti < len(uvs) else (0, 0)
                n = nrm[ni] if 0 <= ni < len(nrm) else (0, 0, 127)
                if mat < 3:  # the brick's colour: 0 itself, 1 its underside, 2 with the stud texture
                    tex = tex_slot("adnubint") if mat == 2 and ti is not None else 0
                    rgb, fl = (255, 255, 255), mat + 1
                else:
                    md = mats[mat][1] if mat < len(mats) else {"diffuse": (255,) * 4, "tex": None}
                    tex, rgb, fl = (tex_slot(md["tex"]) if ti is not None else 0), md["diffuse"][:3], 0
                vmap[key] = len(vmap)
                vout.append(struct.pack(E + "5h3b5B2x", int(x), int(y), int(z), int(u), int(v), *n, tex, *rgb, fl))
            return vmap[key]
        for _ in range(cnt):
            cmd = I[c]
            c += 1
            if cmd & 0x3000 == 0x2000:  # quad: the corner opposite the previous triangle's first
                pi = I[c]
                c += 1
                if has_n:
                    nidx = I[c]
                    c += 1
                ti = None
                if has_t:
                    ti = I[c]
                    c += 1
                a, b, cc, mat = prev
                tris.append((b, corner(pi, nidx, ti, mat), cc))
            else:
                has_t = cmd & 0x3000 == 0x1000
                has_n = (cmd >> 14) & 1
                shared = (cmd >> 15) & 1
                mat = cmd & 0x7FF
                vs = []
                for i in range(3):
                    pi = I[c]
                    c += 1
                    if not shared and (has_n or i == 0):
                        nidx = I[c]
                        c += 1
                    ti = None
                    if has_t:
                        ti = I[c]
                        c += 1
                    vs.append(corner(pi, nidx, ti, mat))
                prev = (vs[0], vs[1], vs[2], mat)
                tris.append(tuple(vs))
        vfirst = len(vout) - len(vmap)
        pout.append(struct.pack(E + "12sHBBIIIII", name.encode()[:12], ptype, w, d, vfirst, len(vmap), len(tout),
                                len(tris), len(cout)))
        tout += tris
        cout += pc
    head = b"BPL1" + struct.pack(E + "HHHHIII", len(pieces), len(texs), len(colours), 0, len(vout), len(tout), len(cout))
    body = [head]
    for n, rgb in colours:
        body.append(struct.pack(E + "12s3Bx", n.encode()[:12], *rgb))
    for t in texs:
        body.append(struct.pack(E + "48s", t.encode()[:47]))
    body += pout
    body.append(b"".join(struct.pack("BB", a, b) for a, b in cout))
    n = sum(len(x) for x in body)
    body.append(b"\0" * (-n % 4))
    body += vout
    body.append(b"".join(struct.pack(E + "3H", *t) for t in tout))
    dst = os.path.join(out_dir, "menudata", "piecedb", "bricks.bpl")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(b"".join(body))
    return len(pieces), len(vout), len(tout), len(texs)


if __name__ == "__main__":  # python -I tools/ripper/pieces.py <jam dir> <out dir> [pc|wii]
    jam_dir, out, tgt = sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "pc"
    d = os.path.join(jam_dir, "MENUDATA", "PIECEDB")
    files = {f.upper(): os.path.join(d, f) for f in os.listdir(d)}
    print("bricks", convert(files, out, ">" if tgt == "wii" else "<", tgt))
