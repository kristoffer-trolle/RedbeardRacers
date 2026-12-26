"""CHASSIS.CMB + DRIVERS.DDB -> cars.txt (one line per car, engine space).

CMB: 27 [n] { 27 "<prefix>chas0" { 28 { wheel model names }, 39 brick texture,
     2B driver mount xyz, 30 { front_radius, rear_radius, 4 x wheel xyz }, ... } }
DDB: 27 [n] { 27 "ID" { 29 pelvis GDB, 2B car prefix, ... } }
cars.txt columns: prefix  mount_x mount_y mount_z  wheel_radius  driver_model  12 floats:
  front-left, front-right, rear-left, rear-right wheel centres (engine space, car local)
"""
import lrbin


def read_chassis(data):
    v = list(lrbin.flatten(lrbin.parse(data)))
    out, cur = {}, None
    for i, x in enumerate(v):
        if x == ("key", 0x27) and i + 1 < len(v) and isinstance(v[i + 1], str):
            cur = {"name": v[i + 1].lower(), "mount": (0, 0, 0), "radius": 1.0}
            out[cur["name"]] = cur
        elif cur and x == ("key", 0x2B) and i + 3 < len(v) and not isinstance(v[i + 1], tuple):
            cur["mount"] = tuple(v[i + 1:i + 4])
        elif cur and x == ("key", 0x30) and i + 1 < len(v) and not isinstance(v[i + 1], tuple):
            cur["radius"] = v[i + 1]
            w = [x for x in v[i + 3:i + 15] if not isinstance(x, tuple)]
            if len(w) == 12:
                cur["wheels"] = [(w[k], w[k + 2], -w[k + 1]) for k in range(0, 12, 3)]
    return out


def read_drivers(data):
    v = list(lrbin.flatten(lrbin.parse(data)))
    out, cur = {}, None
    for i, x in enumerate(v):
        if x == ("key", 0x27) and i + 1 < len(v) and isinstance(v[i + 1], str):
            cur = {"pelvis": None, "car": None}
        elif cur is not None and x == ("key", 0x29) and isinstance(v[i + 1], str):
            cur["pelvis"] = v[i + 1].lower()
        elif cur is not None and x == ("key", 0x2B) and isinstance(v[i + 1], str):
            cur["car"] = v[i + 1].lower()
            out.setdefault(cur["car"], cur["pelvis"])  # first driver of that car
    return out


def chassis_for(prefix, chassis):
    for name in (prefix + "chas0", prefix + "cha0", prefix + "_chas0"):
        if name in chassis:
            return chassis[name]
    return None


def write_cars(prefixes, chassis, drivers):
    lines = []
    for p in prefixes:
        c = chassis_for(p, chassis)
        if not c:
            continue
        mx, my, mz = c["mount"]
        drv = drivers.get(p)
        wh = c.get("wheels") or [(0, 0, 0)] * 4
        lines.append("%s %.3f %.3f %.3f %.3f %s %s" % (p, mx, mz, -my, c["radius"],
                                                      ("gamedata/common/%s.brm" % drv) if drv else "-",
                                                      " ".join("%.3f %.3f %.3f" % w for w in wh)))
    return "\n".join(lines) + "\n"
