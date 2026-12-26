"""LEGO Racers GCB (model collection) reader.

A GCB holds many small models that share one vertex pool (the driver builder's hats, hair and helmets):
  28 [n] { n * (i16 x, i16 y, i16 z, i16 u, i16 v, u8 nx, u8 ny, u8 nz) }   vertex pool (normals signed s8)
  2C [m] { 2C "name" { 2D f32 scale, 2B [g] { 2B { 27 "material", 2A [t] { t * 3 vertex indices } } } } }
Positions are multiplied by the model's scale, UVs are i16/4096. Z is up (as in GDB).
"""
import lrbin


def _s8(v):
    return v - 256 if v > 127 else v


def read(data):
    """-> (verts [(x, y, z, u, v, nx, ny, nz)], {name: {"scale": f, "groups": [(material, [indices])]}}, order)."""
    ev = lrbin.parse(data)
    verts, models, order = [], {}, []
    i, n = 0, len(ev)
    # vertex pool
    while i < n and ev[i] != ("key", 0x28):
        i += 1
    i += 1
    depth = 0
    while i < n:
        k, v = ev[i]
        if k == "open":
            depth += 1
        elif k == "close":
            depth -= 1
            if depth == 0:
                i += 1
                break
        elif k == "recs":
            for r in v[1]:
                verts.append(tuple(r[:5]) + tuple(_s8(int(c)) / 127.0 for c in r[5:8]))
        elif k == "rec":
            r = v[1]
            verts.append(tuple(r[:5]) + tuple(_s8(int(c)) / 127.0 for c in r[5:8]))
        i += 1
    # models
    cur, mat, grp = None, None, None
    while i < n:
        k, v = ev[i]
        if k == "key" and v == 0x2C and i + 1 < n and ev[i + 1][0] == "str":
            cur = {"scale": 1.0, "groups": []}
            models[ev[i + 1][1].lower()] = cur
            order.append(ev[i + 1][1].lower())
            i += 2
            continue
        if cur is not None and k == "key" and v == 0x2D and i + 1 < n and ev[i + 1][0] == "f32":
            cur["scale"] = ev[i + 1][1]
            i += 2
            continue
        if cur is not None and k == "key" and v == 0x27 and i + 1 < n and ev[i + 1][0] == "str":
            mat = ev[i + 1][1].lower()
            i += 2
            continue
        if cur is not None and k == "key" and v == 0x2A and mat is not None:
            # [count] { indices }
            j, tri, d = i + 1, [], 0
            while j < n:
                kk, vv = ev[j]
                if kk == "open":
                    d += 1
                elif kk == "close":
                    d -= 1
                    if d == 0:
                        break
                elif d > 0:
                    if kk == "recs":
                        for r in vv[1]:
                            tri += [int(x) for x in r]
                    elif kk == "rec":
                        tri += [int(x) for x in vv[1]]
                    elif kk == "arr":
                        tri += [int(x) for x in vv]
                    elif kk == "int":
                        tri.append(int(vv))
                j += 1
            cur["groups"].append((mat, tri))
            mat = None
            i = j + 1
            continue
        i += 1
    return verts, models, order


FACE_TEX = "menudata/winrrcar/lh_dflt.brt"  # (the game swaps in the face it wants: Actor.head_tex)


def convert(verts, mdl, mats_def, resolve_tex, skip=("face",), only=None, scale=1.0):
    """One GCB model -> BRM dict (model.write_brm). Groups whose material is in `skip` go, with `only` just those groups.
    The 'face' groups are the head under a hat (LR's driver builder puts the hat model, its head included, in place of the
    body's head: DriverModelBuilder::CopyGroupsUntilFace); they get a face texture on their own UVs, white, so the game's
    face swap works. Engine space as model.convert: (x, z, -y) * scale, lighting baked."""
    import model
    L = model._norm(model.LIGHT)
    s = mdl["scale"]
    out_v, idx, parts, mats, remap = [], [], [], [], {}
    for mname, tri in mdl["groups"]:
        if mname in skip or (only is not None and mname not in only) or len(tri) < 3:
            continue
        m = mats_def.get(mname) or {"diffuse": (255,) * 4, "tex": None, "alpha": 255, "blend": False}
        tex = resolve_tex(m["tex"]) if m["tex"] else None
        r, g, b, a = m["diffuse"]
        if mname == "face":
            tex, (r, g, b, a) = FACE_TEX, (255, 255, 255, 255)
        a = a * m["alpha"] // 255
        flags = (model.MAT_TEXTURED if tex else 0) | (model.MAT_ALPHA if (m["blend"] or a < 255) else 0)
        mi = len(mats)
        mats.append({"tex": tex or "", "rgba": (r, g, b, a), "flags": flags, "flip": False})
        first = len(idx)
        for t in tri[:len(tri) // 3 * 3]:
            key = (t, mi)
            if key not in remap:
                x, y, z, u, v, nx, ny, nz = verts[t]
                n = model._norm((nx, nz, -ny))
                k = min(1.0, model.AMBIENT + max(0.0, n[0] * L[0] + n[1] * L[1] + n[2] * L[2]))
                col = (int(r * k), int(g * k), int(b * k), a)
                uv = (u / 4096.0, v / 4096.0) if tex else (0.0, 0.0)
                remap[key] = len(out_v)
                out_v.append(((x * s * scale, z * s * scale, -y * s * scale), uv, col, 0))
            idx.append(remap[key])
        parts.append({"mat": mi, "bone": 0, "first": first, "count": len(idx) - first})
    return {"verts": out_v, "idx": idx, "parts": parts, "mats": mats, "scale": s, "skinned": False, "dropped": 0}


def head_tris(verts, mdl, zmax):
    """The 'head' model's face group cut to the triangles wholly below zmax (LR units): the bare neck under a helmet."""
    s = mdl["scale"]
    out = []
    for mname, tri in mdl["groups"]:
        keep = [t for q in range(0, len(tri) - 2, 3) for t in tri[q:q + 3]
                if all(verts[i][2] * s <= zmax for i in tri[q:q + 3])]
        out.append((mname, keep))
    return {"scale": s, "groups": out}
