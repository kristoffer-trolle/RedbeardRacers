"""Redbeard Racers ripper: the player's own LEGO Racers disc -> engine data.

usage: python rip.py <LEGO Racers .iso | folder with data1.cab + data1.hdr | install dir | LEGO.JAM> [--out data] [--target pc|wii]

No game data is shipped with the project; everything is extracted locally from
your own copy. Intermediate files go to <out>/_work and can be deleted.
"""
import argparse
import os
import shutil
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cars
import gcb  # noqa: E402
import iscab  # noqa: E402
import jam  # noqa: E402
import model  # noqa: E402
import skeleton  # noqa: E402
import pieces  # noqa: E402
import sound  # noqa: E402
import texture  # noqa: E402


# the tunes taken from the install cab
MUSIC = ["hook", "parrot", "skull", "cannon", "docks", "gold", "builder", "theme", "knight", "royal", "armor", "moat",
         # the car radio plays all the rest of the music too (src/game/radio.c)
         "alien", "amazon", "forest", "ice", "island", "luck", "magma", "meteor", "pyrmid", "rocket", "sphinx", "stars",
         "tomb", "ufo", "whip", "witch", "rracer"]


def iso_extract(iso, names, dst):
    """Copies files from the root folder of an ISO 9660 image (2048-byte sectors) to dst, with lower case names."""
    want = {n.upper() for n in names}
    with open(iso, "rb") as f:
        f.seek(16 * 2048)
        pvd = f.read(2048)
        if len(pvd) < 2048 or pvd[1:6] != b"CD001":
            raise SystemExit("not an ISO 9660 disc image: " + iso)
        lba, size = struct.unpack_from("<I", pvd, 156 + 2)[0], struct.unpack_from("<I", pvd, 156 + 10)[0]
        f.seek(lba * 2048)
        d, p = f.read(size), 0
        while p < len(d):
            n = d[p]
            if n == 0:  # (records never cross a sector: on to the next one)
                p = (p // 2048 + 1) * 2048
                continue
            name = d[p + 33:p + 33 + d[p + 32]].decode("latin-1").split(";")[0].upper()
            if name in want and not d[p + 25] & 2:
                flba, left = struct.unpack_from("<I", d, p + 2)[0], struct.unpack_from("<I", d, p + 10)[0]
                f.seek(flba * 2048)
                with open(os.path.join(dst, name.lower()), "wb") as o:
                    while left:
                        b = f.read(min(left, 1 << 20))
                        if not b:
                            raise SystemExit("the disc image is cut short: " + iso)
                        o.write(b)
                        left -= len(b)
                want.discard(name)
            p += n
    if want:
        raise SystemExit("not found on the disc image: " + ", ".join(sorted(want)))


def get_cab(src, work):
    """data1.cab + data1.hdr from an .iso or a folder -> work/iso. False: src has none."""
    iso_dir = os.path.join(work, "iso")
    names = ("data1.hdr", "data1.cab")
    if all(os.path.exists(os.path.join(iso_dir, n)) for n in names):
        return True
    if src.lower().endswith(".iso"):
        os.makedirs(iso_dir, exist_ok=True)
        iso_extract(src, names, iso_dir)
        return True
    if os.path.isdir(src):
        have = {f.lower(): os.path.join(src, f) for f in os.listdir(src)}
        if all(n in have for n in names):
            os.makedirs(iso_dir, exist_ok=True)
            for n in names:
                shutil.copyfile(have[n], os.path.join(iso_dir, n))
            return True
    return False


def find_jam(src, work):
    if get_cab(src, work):
        iso_dir, inst = os.path.join(work, "iso"), os.path.join(work, "install")
        iscab.extract(os.path.join(iso_dir, "data1.hdr"), os.path.join(iso_dir, "data1.cab"), inst, ["LEGO.JAM"])
        return os.path.join(inst, "LEGO.JAM")
    if os.path.isdir(src):
        for root, _, files in os.walk(src):
            for f in files:
                if f.upper() == "LEGO.JAM":
                    return os.path.join(root, f)
        raise SystemExit("LEGO.JAM not found in " + src)
    if src.upper().endswith(".JAM"):
        return src
    raise SystemExit("unsupported source: " + src)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("source")
    ap.add_argument("--out", default="data")
    ap.add_argument("--target", default="pc", choices=["pc", "wii"])
    ap.add_argument("--sounds-only", action="store_true", help="only (re)convert the sound effects")
    ap.add_argument("--gcb-only", action="store_true", help="only (re)convert the driver builder's hats/hair (GCB)")
    a = ap.parse_args()
    endian = ">" if a.target == "wii" else "<"
    work = os.path.join(a.out, "_work")
    jam_dir = os.path.join(work, "jam")
    if not os.path.isdir(jam_dir):
        print("extracting", jam.extract(find_jam(a.source, work), jam_dir), "files")
    out = os.path.join(a.out, a.target)

    # index every file by (dir, NAME) for texture lookup
    files = {}
    for root, _, fs in os.walk(jam_dir):
        rel = os.path.relpath(root, jam_dir).replace("\\", "/")
        for f in fs:
            files[(rel, f.upper())] = os.path.join(root, f)

    # sound effects: ALP ADPCM -> 16-bit .bra
    nsnd = 0
    for (rel, n), pth in sorted(files.items()):
        if not n.endswith(".PCM") or a.gcb_only:
            continue
        try:
            rate, chans = sound.decode_alp(open(pth, "rb").read())
        except Exception as e:
            print("pcm", rel, n, e)
            continue
        dst = os.path.join(out, rel.lower(), n.lower()[:-4] + ".bra")
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        loop = n in ("ENGINE.PCM", "IDLE.PCM", "EENGINE.PCM", "SURF.PCM", "SURF1.PCM", "RIVER.PCM", "WATFALL.PCM")
        open(dst, "wb").write(sound.write_bra(rate, chans, endian, remove_dc=loop))
        nsnd += 1
    print("sounds", nsnd)
    # music: a few tunes from the install cab (stereo ALP ADPCM) -> mono 16-bit .bra
    iso_dir = os.path.join(work, "iso")
    hdr, cab = os.path.join(iso_dir, "data1.hdr"), os.path.join(iso_dir, "data1.cab")
    if not a.gcb_only:
        get_cab(a.source, work)
    if not a.gcb_only and os.path.exists(hdr) and os.path.exists(cab):
        mus_dir = os.path.join(work, "music")
        want = [m + ".tun" for m in MUSIC]
        if not all(os.path.exists(os.path.join(mus_dir, w)) for w in want):
            iscab.extract(hdr, cab, mus_dir, want)
        os.makedirs(os.path.join(out, "music"), exist_ok=True)
        for m in MUSIC:
            src = None
            for root, _, fs in os.walk(mus_dir):
                for f in fs:
                    if f.lower() == m + ".tun":
                        src = os.path.join(root, f)
            if not src:
                print("music missing", m)
                continue
            rate, chans = sound.decode_alp(open(src, "rb").read())
            mono = [(sum(c[i] for c in chans) // len(chans)) for i in range(len(chans[0]))]
            open(os.path.join(out, "music", m + ".bra"), "wb").write(sound.write_bra(rate, [mono], endian))
        print("music", len(MUSIC))
    if a.sounds_only:
        return

    tex_done, tex_fail, stats = {}, {}, {"models": 0, "model_fail": 0, "dropped": 0, "skeletons": 0}

    # texture flags from every TDB, per folder: name -> {"key": colour key, "flip": bool}
    texinfo = {}
    for (rel, n), pth in files.items():
        if n.endswith(".TDB"):
            try:
                for tn, info in model.read_textures(open(pth, "rb").read()).items():
                    texinfo.setdefault(rel, {})[tn] = info
            except Exception as e:
                print("tdb", rel, n, e)

    def resolve_tex(rel_dir, info_dir=None):
        def r(name):
            key = name.upper() + ".BMP"
            for d in (rel_dir, "GAMEDATA/COMMON", "MENUDATA"):
                src = files.get((d, key))
                if src:
                    dst_rel = (d + "/" + name).lower() + ".brt"
                    if dst_rel not in tex_done and dst_rel not in tex_fail:
                        try:
                            w, h, rgba = texture.decode_bmp(open(src, "rb").read())
                            info = (texinfo.get(info_dir or rel_dir, {}).get(name.lower()) or
                                    texinfo.get(rel_dir, {}).get(name.lower()) or
                                    texinfo.get(d, {}).get(name.lower()) or {"key": None, "flip": True})
                            if info["key"]:
                                rgba = texture.apply_colorkey(rgba, info["key"])
                            if info["flip"]:  # the game flips almost every texture on load
                                rgba = texture.flip_rows(w, h, rgba)
                            dst = os.path.join(out, dst_rel)
                            os.makedirs(os.path.dirname(dst), exist_ok=True)
                            open(dst, "wb").write(texture.write_brt(w, h, rgba, endian, a.target))
                            tex_done[dst_rel] = 1
                        except texture.TextureError as e:
                            tex_fail[dst_rel] = str(e)
                    return dst_rel if dst_rel in tex_done else None
            return None
        return r

    # create-a-racer parts (chest/leg/helmet decals: Octan team, mechanic, racing...): not used by any
    # model, so convert them all (menudata/partdb/<name>.brt)
    part_tex = resolve_tex("MENUDATA/PARTDB")
    for (rel, name), _ in sorted(files.items()):
        if rel == "MENUDATA/PARTDB" and name.endswith(".BMP"):
            part_tex(name[:-4].lower())

    # the driver builder's hats, hair and helmets (24-12): GAMEPART/ICB_CHAR.GCB = one model each, minus the bare head
    # under it -> menudata/partdb/hats/<name>.brm (head space of an LR driver head: r 0.62, y 0..1.0, looking along +x)
    gcb_src = files.get(("MENUDATA/PARTDB/GAMEPART", "ICB_CHAR.GCB"))
    if gcb_src and files.get(("MENUDATA/PARTDB", "BODYPART.MDB")):
        gv, gm, gorder = gcb.read(open(gcb_src, "rb").read())
        gmats = model.read_materials(open(files[("MENUDATA/PARTDB", "BODYPART.MDB")], "rb").read())
        os.makedirs(os.path.join(out, "menudata/partdb/hats"), exist_ok=True)
        nh = 0
        common_tex = resolve_tex("GAMEDATA/COMMON", "MENUDATA/PARTDB")
        # (the race's il_hair texture is the islander's bone, keyed grey by BODYPART.TDB; PARTDB's is black hair for the menu)
        gtex = lambda n: common_tex(n) if n.lower() == "il_hair" else part_tex(n)  # noqa: E731
        neck = gcb.head_tris(gv, gm["head"], 0.21) if "head" in gm else None
        for name in gorder:
            hd = os.path.join(out, "menudata/partdb/hats", name)
            m = gcb.convert(gv, gm[name], gmats, gtex, skip=() if name == "head" else ("face",))
            if m["idx"]:
                open(hd + ".brm", "wb").write(model.write_brm(m, endian))
                nh += 1
            if name != "head":  # the head that goes under this hat (a helmet without one: only the neck)
                h = gcb.convert(gv, gm[name], gmats, gtex, skip=(), only=("face",))
                if not h["idx"] and neck:
                    h = gcb.convert(gv, neck, gmats, gtex, skip=(), only=("face",))
                if h["idx"]:
                    open(hd + "_head.brm", "wb").write(model.write_brm(h, endian))
        print("driver builder hats/hair", nh)
    if a.gcb_only:
        return

    # the car builder's brick library (round 70): LPIECEHI.LEB -> menudata/piecedb/bricks.bpl (+ its textures)
    pdb = {n: p for (rel, n), p in files.items() if rel == "MENUDATA/PIECEDB"}
    if "LPIECEHI.LEB" in pdb:
        print("bricks (pieces, verts, tris, textures)", pieces.convert(pdb, out, endian, a.target))
    index = []
    for (rel, name), path in sorted(files.items()):
        if not name.endswith(".GDB"):
            continue
        base = name[:-4]
        # track pieces have no own MDB and use the folder's shared COMBINED.MDB
        mdb = files.get((rel, base + ".MDB")) or files.get((rel, "COMBINED.MDB"))
        try:
            m = model.convert(open(path, "rb").read(), open(mdb, "rb").read() if mdb else b"",
                              resolve_tex(rel))
            dst = os.path.join(out, (rel + "/" + base).lower() + ".brm")
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            open(dst, "wb").write(model.write_brm(m, endian))
            stats["models"] += 1
            index.append((rel + "/" + base).lower() + ".brm")
            stats["dropped"] += m["dropped"]
            if m["skinned"]:  # skeleton (+ animations) next to the model, in its scale
                sdb = files.get((rel, base + ".SDB"))
                if not sdb and base.endswith("PELVIS"):
                    sdb = files.get(("GAMEDATA/COMMON", "PELVIS.SDB"))
                if sdb:
                    sdb_dir = rel if files.get((rel, base + ".SDB")) else "GAMEDATA/COMMON"
                    sbase = os.path.basename(sdb)[:-4].upper()
                    adb = files.get((sdb_dir, sbase + ".ADB"))
                    bones = skeleton.read_sdb(open(sdb, "rb").read())
                    anim = skeleton.read_adb(open(adb, "rb").read()) if adb else None
                    open(dst[:-4] + ".brs", "wb").write(skeleton.write_brs(bones, anim, m["scale"], endian))
                    stats["skeletons"] += 1
        except Exception as e:  # keep going; report at the end
            stats["model_fail"] += 1
            print("model fail", rel, name, e)
    with open(os.path.join(out, "models.txt"), "w") as f:
        f.write("\n".join(index) + "\n")
    # car table: chassis (driver mount, wheel radius) + default driver per car
    cmb, ddb = files.get(("GAMEDATA/COMMON", "CHASSIS.CMB")), files.get(("GAMEDATA/COMMON", "DRIVERS.DDB"))
    if cmb and ddb:
        prefixes = sorted({p.split("/")[-1][:-6] for p in index
                           if p.startswith("gamedata/common/") and p.endswith("cm.brm")})
        with open(os.path.join(out, "cars.txt"), "w") as f:
            f.write(cars.write_cars(prefixes, cars.read_chassis(open(cmb, "rb").read()),
                                    cars.read_drivers(open(ddb, "rb").read())))
    print("models ok %(models)d failed %(model_fail)d (bad tris dropped %(dropped)d), skeletons %(skeletons)d" % stats,
          "| textures ok %d failed %d" % (len(tex_done), len(tex_fail)))
    if tex_fail:
        reasons = {}
        for r in tex_fail.values():
            reasons[r] = reasons.get(r, 0) + 1
        print("texture failures:", reasons)


if __name__ == "__main__":
    main()
