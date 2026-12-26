"""LEGO Racers GDB/MDB/TDB -> Redbeard Racers .brm model converter.

BRM v1 (all fields in target endianness):
  header  'BRM1' u32 nverts u32 nidx u16 nparts u16 nmats
          s8 pos_frac s8 uv_frac u16 flags  f32 bmin[3] f32 bmax[3] f32 radius
  mats    nmats  * { char tex[32]; u8 rgba[4]; u32 flags }
  parts   nparts * { u16 mat; u8 bone; u8 pad; u32 first; u32 count }
  verts   nverts * { s16 pos[3]; s16 uv[2]; u8 rgba[4]; u16 bone }  (16 B)
  idx     nidx   * u16  (triangle list, absolute vertex indices)
Positions/UVs are fixed point: value = s16 / 2^frac (maps 1:1 to GX_S16 + frac,
and to glScale/texture matrix on PC). Lighting is baked into vertex colors so
the renderer has a single unlit path.
"""
import math
import struct

import lrbin

K_MATS, K_SCALE, K_VLIT, K_VUNLIT, K_TRIS, K_PARTS = 0x27, 0x33, 0x29, 0x2A, 0x2D, 0x2E
P_MAT, P_VRANGE, P_IRANGE, P_BONE = 0x27, 0x31, 0x2D, 0x32
MAT_TEXTURED, MAT_ALPHA = 1, 2
BRM_SKINNED = 1  # header flag: vertex pad field holds a bone index

LIGHT = (0.4, 0.8, 0.45)  # baked sun direction (engine space, y up)
AMBIENT = 0.45


def _norm(v):
    l = math.sqrt(sum(c * c for c in v)) or 1.0
    return tuple(c / l for c in v)


def read_materials(mdb_bytes):
    """MDB -> {name: {'ambient', 'diffuse' (r,g,b,a), 'tex', 'alpha' (0-255), 'blend', 'flip'}}.
    Keys: 28 ambient, 29 diffuse, 2C texture, 2F alpha test (+compare kw [+ref]),
    38 blend (+src kw +dst kw), 46 constant alpha, 47 flip winding."""
    mats = {}
    if not mdb_bytes:
        return mats
    vals = list(lrbin.flatten(lrbin.parse(mdb_bytes)))
    i, cur = 0, None
    while i < len(vals):
        v = vals[i]
        nxt = vals[i + 1] if i + 1 < len(vals) else None
        if v == ("key", 0x27) and isinstance(nxt, str):
            cur = mats.setdefault(nxt, {"ambient": (255,) * 4, "diffuse": (255,) * 4, "tex": None,
                                        "alpha": 255, "blend": False, "flip": False})
            i += 2
        elif cur is None or not isinstance(v, tuple):
            i += 1
        elif v[1] in (0x28, 0x29) and i + 4 < len(vals):
            cur["ambient" if v[1] == 0x28 else "diffuse"] = tuple(int(x) & 255 for x in vals[i + 1:i + 5])
            i += 5
        elif v[1] == 0x2C and isinstance(nxt, str):
            cur["tex"] = nxt
            i += 2
        elif v[1] == 0x38:
            cur["blend"] = True
            i += 1
        elif v[1] in (0x46, 0x4D, 0x4E, 0x4F, 0x50) and isinstance(nxt, (int, float)):
            cur["alpha"] = int(nxt) & 255
            i += 2
        elif v[1] == 0x47:
            cur["flip"] = True
            i += 1
        else:
            i += 1
    return mats


def read_textures(tdb_bytes):
    """TDB -> {name: {"key": (r,g,b) colour key or None, "flip": bool}}.
    Keys: 28 flip vertically (set on ~93% of LR textures), 2C r g b colour key."""
    out = {}
    if not tdb_bytes:
        return out
    vals = list(lrbin.flatten(lrbin.parse(tdb_bytes)))
    cur = None
    for i, v in enumerate(vals):
        if v == ("key", 0x27) and i + 1 < len(vals) and isinstance(vals[i + 1], str):
            cur = vals[i + 1].lower()
            out[cur] = {"key": None, "flip": False}
        elif cur and v == ("key", 0x28):
            out[cur]["flip"] = True
        elif cur and v == ("key", 0x2C) and i + 3 < len(vals):
            out[cur]["key"] = tuple(int(x) & 255 for x in vals[i + 1:i + 4])
    return out


VERTEX_KEYS = {0x34: 3, 0x28: 5, 0x29: 8, 0x2A: 9}  # pos | +uv | +uv+normal | +uv+rgba


def convert(gdb_bytes, mdb_bytes, resolve_tex):
    """resolve_tex(name) -> output texture path (str) or None. Returns BRM dict."""
    bl = {k: (c, inl, body) for k, c, inl, body in lrbin.blocks(lrbin.parse(gdb_bytes))}
    matnames = [v for v in lrbin.flatten(bl[K_MATS][2]) if isinstance(v, str)] if K_MATS in bl else []
    scale = bl[K_SCALE][1][0] if K_SCALE in bl else 1.0
    vkey = next((k for k in VERTEX_KEYS if k in bl), None)
    if vkey is None:
        raise ValueError("no vertex block")
    stride = VERTEX_KEYS[vkey]
    vcount, _, vbody = bl[vkey]
    vals = list(lrbin.flatten(vbody))
    if len(vals) != vcount * stride:
        raise ValueError("vertex stream %d != %d*%d" % (len(vals), vcount, stride))
    tris = [int(t) for t in lrbin.flatten(bl[K_TRIS][2])]
    mdefs = read_materials(mdb_bytes)

    mats = []
    for n in matnames:
        m = mdefs.get(n) or {"ambient": (255,) * 4, "diffuse": (255,) * 4, "tex": None,
                             "alpha": 255, "blend": False, "flip": False}
        tex = resolve_tex(m["tex"]) if m["tex"] else None
        r, g, b, a = m["diffuse"]
        a = a * m["alpha"] // 255
        flags = (MAT_TEXTURED if tex else 0) | (MAT_ALPHA if (m["blend"] or a < 255) else 0)
        mats.append({"tex": tex or "", "rgba": (r, g, b, a), "flags": flags, "flip": m["flip"]})

    # 2E is a small draw program (verified against the original engine):
    #   27 m: material   32 n: current bone   2F n: push bone   30: pop
    #   31 slot vstart vcount: load vertices into a persistent 64-entry cache
    #   2D first count: draw triangles whose u8 indices are cache slots
    parts, idx = [], []
    pv = list(lrbin.flatten(bl[K_PARTS][2])) if K_PARTS in bl else []
    cache = [None] * 64
    mat, bone, stack, i, dropped = 0, 0, [], 0, 0
    vert_mat = [0] * vcount
    vert_bone = [0] * vcount
    while i < len(pv):
        k = pv[i][1] if isinstance(pv[i], tuple) else None
        if k == P_MAT:
            mat, i = int(pv[i + 1]), i + 2
        elif k == P_BONE:
            bone, i = int(pv[i + 1]), i + 2
        elif k == 0x2F:
            stack.append(bone)
            bone, i = int(pv[i + 1]), i + 2
        elif k == 0x30:
            bone = stack.pop() if stack else 0
            i += 1
        elif k == P_VRANGE:
            slot, vs, vc = (int(x) for x in pv[i + 1:i + 4])
            for j in range(vc):
                if slot + j < 64 and vs + j < vcount:
                    cache[slot + j] = vs + j
                    vert_mat[vs + j] = mat
                    vert_bone[vs + j] = bone
            i += 4
        elif k == P_IRANGE:
            s, c = int(pv[i + 1]), int(pv[i + 2])
            first = len(idx)
            flip = mats[mat]["flip"] if mat < len(mats) else False
            tri = tris[3 * s:3 * (s + c)]
            for q in range(0, len(tri) - 2, 3):
                abc = [cache[t] if t < 64 else None for t in tri[q:q + 3]]
                if None in abc:
                    dropped += 1
                    continue
                idx += [abc[0], abc[2], abc[1]] if flip else abc
            parts.append({"mat": mat, "bone": bone, "first": first, "count": len(idx) - first})
            i += 3
        else:
            raise ValueError("unknown 2E command %r" % (pv[i],))
    if not pv:  # no command list: single part, indices are plain vertex indices
        idx = [t for t in tris if t < vcount]
        parts = [{"mat": 0, "bone": 0, "first": 0, "count": len(idx)}]

    # vertices -> engine space (y up), bake lighting
    verts = []
    L = _norm(LIGHT)
    for j in range(vcount):
        v = vals[j * stride:(j + 1) * stride]
        x, y, z = v[0] * scale, v[2] * scale, -v[1] * scale
        u, t = (v[3], v[4]) if stride >= 5 else (0.0, 0.0)
        m = mats[vert_mat[j]] if vert_mat[j] < len(mats) else {"rgba": (255,) * 4, "flags": 0}
        dr, dg, db, da = m["rgba"]
        if stride == 8:
            n = _norm((v[5], v[7], -v[6]))
            k = min(1.0, AMBIENT + max(0.0, n[0] * L[0] + n[1] * L[1] + n[2] * L[2]))
            col = (int(dr * k), int(dg * k), int(db * k), da)
        elif stride == 9:
            r, g, b, a = (int(c) & 255 for c in v[5:9])
            col = (r * dr // 255, g * dg // 255, b * db // 255, a * da // 255)
        else:
            col = (dr, dg, db, da)
        if not m["flags"] & MAT_TEXTURED:
            u = t = 0.0
        verts.append(((x, y, z), (u, t), col, vert_bone[j]))
    return {"verts": verts, "idx": idx, "parts": parts, "mats": mats, "scale": scale,
            "skinned": K_PARTS in bl and any(vert_bone), "dropped": dropped}


def _frac(maxabs, cap):
    if maxabs <= 0:
        return cap
    return max(0, min(cap, int(math.floor(math.log2(32767.0 / maxabs)))))


def write_brm(m, endian="<"):
    E = endian
    verts = m["verts"]
    if len(verts) > 65535:
        raise ValueError("too many vertices for u16 indices")
    pmax = max((abs(c) for p, *_ in verts for c in p), default=1.0)
    umax = max((abs(c) for _, uv, *_ in verts for c in uv), default=1.0)
    pf, uf = _frac(pmax, 14), _frac(umax, 14)
    ps, us = float(1 << pf), float(1 << uf)
    xs = [p[0] for p, *_ in verts] or [0]
    ys = [p[1] for p, *_ in verts] or [0]
    zs = [p[2] for p, *_ in verts] or [0]
    bmin, bmax = (min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))
    radius = max((math.sqrt(p[0] ** 2 + p[1] ** 2 + p[2] ** 2) for p, *_ in verts), default=0.0)
    out = [b"BRM1", struct.pack(E + "IIHHbbH", len(verts), len(m["idx"]), len(m["parts"]),
                                 len(m["mats"]), pf, uf, BRM_SKINNED if m.get("skinned") else 0),
           struct.pack(E + "7f", *bmin, *bmax, radius)]
    for mt in m["mats"]:
        out.append(struct.pack(E + "32s4BI", mt["tex"].encode()[:31], *mt["rgba"], mt["flags"]))
    for p in m["parts"]:
        out.append(struct.pack(E + "HBBII", p["mat"], p["bone"] & 255, 0, p["first"], p["count"]))

    def q(v, s):
        return max(-32768, min(32767, int(round(v * s))))

    def pad32():  # vertex and index arrays start 32-byte aligned (GX DMA)
        n = sum(len(b) for b in out)
        out.append(b"\0" * (-n % 32))
    pad32()
    for p, uv, c, bone in verts:
        out.append(struct.pack(E + "5h4BH", q(p[0], ps), q(p[1], ps), q(p[2], ps),
                               q(uv[0], us), q(uv[1], us), *c, bone))
    pad32()
    out.append(struct.pack(E + "%dH" % len(m["idx"]), *m["idx"]))
    pad32()
    return b"".join(out)
