"""LEGO Racers SDB (skeleton) + ADB (animation) -> Redbeard Racers .brs.

SDB: 27 [n] { 27 "bone" { 28 pos3, 29 quat(x,y,z,w), 2A "parent" } }   node order = bone index
ADB: 27 { 28 [n] vec3 pool, 29 [n] quat pool, 2A [n] u16 key-frame pool }
     2B [n] tracks: 6 ints (rot_frame_idx, rot_key_idx, rot_count, pos_frame_idx, pos_key_idx, pos_count)
     2C clips: 2C "name" { 2D frames, 2E loop_frames, 2F fps, 30 velocity3, 31 bounds4, 2B first_track }
     bone i of a clip uses track first_track + i.

BRS v1 (target endianness):
  'BRS1' u16 nbones u16 nclips u16 ntracks u16 nframes u16 nquats u16 nvecs
  bones  nbones * { char name[16]; s16 parent; u16 pad; f32 pos[3]; f32 quat[4] }      (48 B)
  clips  nclips * { char name[16]; u16 first_track, frames, loop_frames, pad; f32 fps } (28 B)
  tracks ntracks * u16[6]
  frames nframes * u16      (padded to 4 bytes)
  quats  nquats * f32[4]
  vecs   nvecs * f32[3]
Engine space: positions (x, z, -y) * scale, quaternions (x, z, -y, w).
"""
import struct

import lrbin


def q_engine(q):
    return (q[0], q[2], -q[1], q[3])


def v_engine(v, s):
    return (v[0] * s, v[2] * s, -v[1] * s)


def read_sdb(data):
    vals = list(lrbin.flatten(lrbin.parse(data)))
    bones, cur = [], None
    i = 0
    # the list header itself is "27 [n] {", bones are "27 name {"
    while i < len(vals):
        v = vals[i]
        if v == ("key", 0x27) and i + 1 < len(vals) and isinstance(vals[i + 1], str):
            cur = {"name": vals[i + 1], "parent": None, "pos": (0, 0, 0), "quat": (0, 0, 0, 1)}
            bones.append(cur)
            i += 2
        elif cur and v == ("key", 0x28):
            cur["pos"] = tuple(vals[i + 1:i + 4])
            i += 4
        elif cur and v == ("key", 0x29):
            cur["quat"] = tuple(vals[i + 1:i + 5])
            i += 5
        elif cur and v == ("key", 0x2A) and isinstance(vals[i + 1], str):
            cur["parent"] = vals[i + 1]
            i += 2
        else:
            i += 1
    names = [b["name"].lower() for b in bones]
    for b in bones:
        b["parent_idx"] = names.index(b["parent"].lower()) if b["parent"] and b["parent"].lower() in names else -1
    return bones


def read_adb(data):
    bl = {k: (c, inl, body) for k, c, inl, body in lrbin.blocks(lrbin.parse(data))}
    pools = {}
    if 0x27 in bl:
        body = bl[0x27][2]
        # body: key 28 count { ... } key 29 count { ... } key 2A count { ... }
        cur, depth, buf = None, 0, []
        for k, v in body:
            if k == "key" and depth == 0:
                cur, buf = v, []
                pools[cur] = buf
            elif k == "open":
                depth += 1
            elif k == "close":
                depth -= 1
            elif cur is not None and depth > 0:
                buf.extend(lrbin.flatten([(k, v)]))
    vecs = pools.get(0x28, [])
    quats = pools.get(0x29, [])
    frames = [int(f) for f in pools.get(0x2A, [])]
    tr = [int(x) for x in lrbin.flatten(bl[0x2B][2])] if 0x2B in bl else []
    tracks = [tuple(tr[i:i + 6]) for i in range(0, len(tr) - 5, 6)]
    clips = []
    if 0x2C in bl:
        vals = list(lrbin.flatten(bl[0x2C][2]))
        cur = None
        for i, v in enumerate(vals):
            if v == ("key", 0x2C) and i + 1 < len(vals) and isinstance(vals[i + 1], str):
                cur = {"name": vals[i + 1], "first": 0, "frames": 1, "loop": 1, "fps": 30.0}
                clips.append(cur)
            elif cur and isinstance(v, tuple) and i + 1 < len(vals) and not isinstance(vals[i + 1], tuple):
                key = {0x2B: "first", 0x2D: "frames", 0x2E: "loop", 0x2F: "fps"}.get(v[1])
                if key:
                    cur[key] = vals[i + 1]
    return {"vecs": [tuple(vecs[i:i + 3]) for i in range(0, len(vecs) - 2, 3)],
            "quats": [tuple(quats[i:i + 4]) for i in range(0, len(quats) - 3, 4)],
            "frames": frames, "tracks": tracks, "clips": clips}


def write_brs(bones, anim, scale=1.0, endian="<"):
    E = endian
    anim = anim or {"vecs": [], "quats": [], "frames": [], "tracks": [], "clips": []}
    out = [b"BRS1", struct.pack(E + "6H", len(bones), len(anim["clips"]), len(anim["tracks"]),
                                 len(anim["frames"]), len(anim["quats"]), len(anim["vecs"]))]
    for b in bones:
        out.append(struct.pack(E + "16shH7f", b["name"].encode()[:15], b["parent_idx"], 0,
                               *v_engine(b["pos"], scale), *q_engine(b["quat"])))
    for c in anim["clips"]:
        out.append(struct.pack(E + "16s4Hf", c["name"].encode()[:15], int(c["first"]), int(c["frames"]),
                               int(c["loop"]), 0, float(c["fps"])))
    for t in anim["tracks"]:
        out.append(struct.pack(E + "6H", *[x & 0xFFFF for x in t]))
    fr = anim["frames"] + ([0] if len(anim["frames"]) & 1 else [])
    out.append(struct.pack(E + "%dH" % len(fr), *fr))
    for q in anim["quats"]:
        out.append(struct.pack(E + "4f", *q_engine(q)))
    for v in anim["vecs"]:
        out.append(struct.pack(E + "3f", *v_engine(v, scale)))
    return b"".join(out)
