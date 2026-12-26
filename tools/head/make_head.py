"""The game's minifig head (custom/head.brm). Normally LEGO Racers' own head from the player's rip: the driver builder's bare
head ('head' in MENUDATA/PARTDB/GAMEPART/ICB_CHAR.GCB, the head its hats are made for), scaled by 1/1.5 into the game's head
space (the scale the rr1 figure's helmet bone draws a head at). Without the rip: our own low-poly lathe (neck, chin, body,
rounded top edge, stud):

    python -I tools/head/make_head.py gamedata/out [--seg 16] [--face menudata/winrrcar/lh_dflt.brt]

The face texture (from the player's own rip) is wrapped round the front half (the back gets the texture's yellow
edge), lighting is baked into the vertex colours like the ripped models. Written as custom/head.brm for pc (little
endian) and wii (big endian).
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ripper"))
import model  # noqa: E402  (write_brm, LIGHT, AMBIENT)


FACE_ARC = 1.9  # radians round the front the face texture is spread over (pi = half the head: too wide)

# the outline, bottom to top: (height, radius) - height 1.0 including the stud
PROFILE = [
    (0.00, 0.27), (0.07, 0.27),               # the neck
    (0.10, 0.36), (0.14, 0.41),               # the chin, rounding out
    (0.66, 0.41),                             # the body (the face goes here)
    (0.71, 0.39), (0.74, 0.34),               # the rounded top edge
    (0.74, 0.25), (0.92, 0.25), (0.93, 0.0),  # the stud (its top a flat cap)
]


def build(prof, seg, height, face):
    z0, z1 = prof[0][0], prof[-1][0]
    s = height / (z1 - z0)
    rings = [((z - z0) * s, r * s) for z, r in prof]
    # the face covers the head's body: from the chin (the first ring after the neck that is near full radius) to the top edge
    rmax = max(r for _, r in rings)
    body = [h for h, r in rings if r > rmax * 0.9]
    f0, f1 = min(body), max(body)
    L = model._norm(model.LIGHT)
    verts, idx = [], []
    for k, (h, r) in enumerate(rings):
        # normal of the outline here (from its neighbours), for the baked light
        hp, rp = rings[max(0, k - 1)]
        hn, rn = rings[min(len(rings) - 1, k + 1)]
        dh, dr = hn - hp, rn - rp
        nl = math.hypot(dh, dr) or 1.0
        nr, nh = dh / nl, -dr / nl  # outward (radial), up
        v = min(1.0, max(0.0, (h - f0) / max(f1 - f0, 1e-6)))  # (the rip flipped the rows: v grows upwards)
        for j in range(seg + 1):  # seg + 1: a doubled seam at the back, so the face doesn't smear round
            a = -math.pi + 2 * math.pi * j / seg  # 0 = the front (+x: the way the figures look)
            x, z = math.cos(a) * r, math.sin(a) * r
            n = (math.cos(a) * nr, nh, math.sin(a) * nr)
            k_l = min(1.0, model.AMBIENT + max(0.0, n[0] * L[0] + n[1] * L[1] + n[2] * L[2]))
            c = int(255 * k_l)
            u = min(1.0, max(0.0, 0.5 - a / FACE_ARC))  # the face over the front FACE_ARC, the rest the texture's yellow edge
            verts.append(((x, h, z), (u, v), (c, c, c, 255), 0))
    w = seg + 1
    for k in range(len(rings) - 1):
        for j in range(seg):
            a, b, c, d = k * w + j, k * w + j + 1, (k + 1) * w + j + 1, (k + 1) * w + j
            idx += [a, c, b, a, d, c]
    for cap, k in ((0, 0), (1, len(rings) - 1)):  # flat bottom and stud top
        h, r = rings[k]
        if r < 1e-4:
            continue
        ci = len(verts)
        verts.append(((0.0, h, 0.0), (0.5, 0.0 if cap else 1.0), (200, 200, 200, 255) if not cap else (255, 255, 255, 255), 0))
        for j in range(seg):
            a, b = k * w + j, k * w + j + 1
            idx += [ci, a, b] if cap else [ci, b, a]
    mats = [{"tex": face, "rgba": (255, 255, 255, 255), "flags": model.MAT_TEXTURED}]
    return {"verts": verts, "idx": idx, "parts": [{"mat": 0, "bone": 0, "first": 0, "count": len(idx)}], "mats": mats,
            "skinned": False}


LR_HEAD_SCALE = 1.0 / 1.5  # LR units -> the game's head space (as actor_part_hat scales the hats)


def lr_head(out, face):
    jam = os.path.join(out, "_work", "jam", "MENUDATA", "PARTDB")
    g, mdb = os.path.join(jam, "GAMEPART", "ICB_CHAR.GCB"), os.path.join(jam, "BODYPART.MDB")
    if not (os.path.exists(g) and os.path.exists(mdb)):
        return None
    import gcb  # noqa: E402  (tools/ripper)
    gv, gm, _ = gcb.read(open(g, "rb").read())
    if "head" not in gm:
        return None
    gcb.FACE_TEX = face
    m = gcb.convert(gv, gm["head"], model.read_materials(open(mdb, "rb").read()), lambda n: None, skip=(), only=("face",),
                    scale=LR_HEAD_SCALE)
    return m if m["idx"] else None


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    opt = {sys.argv[i]: sys.argv[i + 1] for i in range(1, len(sys.argv) - 1) if sys.argv[i].startswith("--")}
    if len(args) < 1:
        raise SystemExit(__doc__)
    seg = int(opt.get("--seg", 16))
    face = opt.get("--face", "menudata/winrrcar/lh_dflt.brt")
    m = lr_head(args[0], face) if "--lathe" not in sys.argv else None
    if m:
        print("LEGO Racers' head: %d vertices, %d triangles" % (len(m["verts"]), len(m["idx"]) // 3))
    else:
        m = build(PROFILE, seg, 1.0, face)
        print("%d rings, %d sides: %d vertices, %d triangles" % (len(PROFILE), seg, len(m["verts"]), len(m["idx"]) // 3))
    for t, e in (("pc", "<"), ("wii", ">")):
        d = os.path.join(args[0], t, "custom")
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, "head.brm"), "wb").write(model.write_brm(m, e))


if __name__ == "__main__":
    main()
