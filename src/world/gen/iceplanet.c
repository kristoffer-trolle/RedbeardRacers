/* Part of worldgen.c - included there, one translation unit (it shares the generator's state and helpers).
 * Round 51: the portal frames and the Ice Planet - a half sphere hanging in the sky over the island (flat snowy top,
 * round icy underside). The game draws the planet itself (drive.c, no fog: it is always seen in the sky); here are its
 * meshes, its collision and the things standing on it (world instances: drawn only when you are near). */

#define IP_X (-1480.0f) /* the player's place: centre of the flat top */
#define IP_Y 450.0f
#define IP_Z (-202.0f)
#define IP_R 260.0f /* (round 54: bigger - a landscape now) */
#define PORTAL_IN PORTAL_HALF /* half width of the opening (round 57: 3x wider - cars drive through; world.h) */
#define PORTAL_OUT (PORTAL_HALF + 2.2f)
#define PORTAL_POST PORTAL_POSTH /* the posts' height: the arch's centre */
#define PORTAL_D 1.4f /* half depth of the posts and the arch */

static u32 ip_mix(u32 a, u32 b, f32 t) {
    u32 o = 0;
    for (int s = 0; s < 24; s += 8) o |= (u32)((f32)((a >> s) & 255) + ((f32)((b >> s) & 255) - (f32)((a >> s) & 255)) * t) << s;
    return o;
}
/* a quad facing `out` (whatever order the corners come in) */
static void oquad(MeshBuilder *mb, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 out, u32 rgb) {
    Vec3 n = v3_cross(v3_sub(b, a), v3_sub(c, a));
    f32 sh = 0.78f + 0.22f * out.y + 0.08f * out.x;
    if (v3_dot(n, out) < 0) mb_quad(mb, a, d, c, b, rgb, sh);
    else mb_quad(mb, a, b, c, d, rgb, sh);
}
static void oquad4(MeshBuilder *mb, Vec3 p[4], f32 uv[8], u32 c[4], Vec3 out) {
    Vec3 n = v3_cross(v3_sub(p[1], p[0]), v3_sub(p[2], p[0]));
    if (v3_dot(n, out) >= 0) { mb_quad4(mb, p, uv, c); return; }
    Vec3 q[4] = {p[0], p[3], p[2], p[1]};
    f32 u[8] = {uv[0], uv[1], uv[6], uv[7], uv[4], uv[5], uv[2], uv[3]};
    u32 cc[4] = {c[0], c[3], c[2], c[1]};
    mb_quad4(mb, q, u, cc);
}

/* a portal: a black stone arch (posts + half ring) on a low plate, opening along x (you walk through it along z);
 * lp = the floor centre in the mesh's space, wo = the mesh's world offset (for the collision) */
/* a portal in its own frame (round 57): the opening runs along x, you go through along z (+z = its exit side); the
 * collision (cbox) goes through g_cxf - portal_build sets it to the portal's place and turn */
static void portal_frame(MeshBuilder *mb) {
    const u32 BLK = 0x1c1a22, EDGE = 0x2e2840, RUNE = 0x3a5a78;
    mb_texture(mb, 0);
    mb_box(mb, v3(-PORTAL_OUT - 2.4f, -0.3f, -4.0f), v3(PORTAL_OUT + 2.4f, 0.12f, 4.0f), 0x34323a); /* plate (low: cars roll over it) */
    for (int s = -1; s <= 1; s += 2) { /* the posts */
        f32 x0 = s * PORTAL_IN, x1 = s * PORTAL_OUT;
        Vec3 n = v3(MIN(x0, x1), 0, -PORTAL_D), x = v3(MAX(x0, x1), PORTAL_POST, PORTAL_D);
        mb_box(mb, n, x, BLK);
        mb_box(mb, v3(n.x - 0.3f, 0, n.z - 0.3f), v3(x.x + 0.3f, 1.2f, x.z + 0.3f), EDGE); /* foot */
        f32 rx = s * (PORTAL_IN + PORTAL_OUT) * 0.5f;
        for (int r = 0; r < 2; r++) /* faint runes on both faces (they glow when it is on: portal.c) */
            for (int f = -1; f <= 1; f += 2)
                mb_box(mb, v3(rx - 0.3f, 1.8f + r * 2.0f, f * PORTAL_D - (f > 0 ? 0 : 0.08f)),
                       v3(rx + 0.3f, 2.6f + r * 2.0f, f * PORTAL_D + (f > 0 ? 0.08f : 0)), RUNE);
        cbox(n, v3(x.x, x.y + 2.0f, x.z));
    }
    const int NA = 20; /* the half ring over the opening */
    for (int k = 0; k < NA; k++) {
        f32 a0 = 3.1415927f * k / NA, a1 = 3.1415927f * (k + 1) / NA;
        Vec3 c = v3(0, PORTAL_POST, 0);
        Vec3 i0 = v3(cosf(a0) * PORTAL_IN, sinf(a0) * PORTAL_IN, 0), i1 = v3(cosf(a1) * PORTAL_IN, sinf(a1) * PORTAL_IN, 0);
        Vec3 o0 = v3(cosf(a0) * PORTAL_OUT, sinf(a0) * PORTAL_OUT, 0), o1 = v3(cosf(a1) * PORTAL_OUT, sinf(a1) * PORTAL_OUT, 0);
        Vec3 F = v3(0, 0, PORTAL_D), B = v3(0, 0, -PORTAL_D), am = v3(cosf((a0 + a1) * 0.5f), sinf((a0 + a1) * 0.5f), 0);
        Vec3 I0f = v3_add(c, v3_add(i0, F)), I1f = v3_add(c, v3_add(i1, F)), O0f = v3_add(c, v3_add(o0, F)), O1f = v3_add(c, v3_add(o1, F));
        Vec3 I0b = v3_add(c, v3_add(i0, B)), I1b = v3_add(c, v3_add(i1, B)), O0b = v3_add(c, v3_add(o0, B)), O1b = v3_add(c, v3_add(o1, B));
        oquad(mb, I0f, O0f, O1f, I1f, v3(0, 0, 1), EDGE);
        oquad(mb, I0b, O0b, O1b, I1b, v3(0, 0, -1), EDGE);
        oquad(mb, O0f, O0b, O1b, O1f, am, BLK);
        oquad(mb, I0f, I0b, I1b, I1f, v3_scale(am, -1.0f), BLK);
    }
    /* a keystone on top */
    mb_box(mb, v3(-1.4f, PORTAL_POST + PORTAL_OUT - 0.6f, -PORTAL_D - 0.3f), v3(1.4f, PORTAL_POST + PORTAL_OUT + 1.6f, PORTAL_D + 0.3f), EDGE);
}
/* portal k at p (its floor), exit side f (horizontal): its own mesh + instance, collision, World.portal_p/f */
static void portal_build(int k, Vec3 p, Vec3 f) {
    f.y = 0;
    f = v3_norm(f);
    Vec3 r = v3(f.z, 0, -f.x); /* (local x: across the opening) */
    Mat4 xf = {{r.x, 0, r.z, 0, 0, 1, 0, 0, f.x, 0, f.z, 0, p.x, p.y, p.z, 1}};
    MeshBuilder mb;
    if (mb_begin(&mb, g_a, PORTAL_POST + PORTAL_OUT + 4.0f)) {
        const Mat4 *old = g_cxf;
        g_cxf = &xf;
        portal_frame(&mb);
        g_cxf = old;
        Model *m = mb_finish(&mb, k ? "portal ice planet" : "portal space base");
        if (m) add_inst(m, xf, v3_add(p, v3(0, 12, 0)), PORTAL_OUT + 14.0f);
    }
    g_w->portal_p[k] = p;
    g_w->portal_f[k] = f;
    if (plat_getenv("BRW_SITES")) LOG("portal %d: %.1f %.1f %.1f forward %.2f %.2f", k, p.x, p.y, p.z, f.x, f.z);
    if (g_w->nportal < k + 1) g_w->nportal = k + 1;
}

/* a ripped model standing on the planet (world coordinates; scaled to the given height) */
static void ip_prop(const char *rel, f32 x, f32 z, f32 y, f32 height, f32 yaw, int collide) {
    Model *m = model_load(g_a, g_root, rel);
    if (!m) return;
    f32 h = m->h->bmax[1] - m->h->bmin[1];
    f32 big = MAX(m->h->bmax[0] - m->h->bmin[0], m->h->bmax[2] - m->h->bmin[2]);
    h = MAX(h, big * 0.3f);
    place_model(m, height / (h > 0.1f ? h : 1.0f), v3(0, 0, 0), x, z, y, yaw, 1.0f, collide);
}

/* Round 54: the landscape (the player's drawing): a mountain with a secret cave (entrance on its north-east side), a low
 * hill with the orange laser dome (LEGO Ice Planet's base: trans orange, with tables and computers inside), a ring road
 * near the edge with Ice Planet cars (game: iceplanet.c), ice crystals. Local coordinates: relative to the top's centre. */
#define MT_X (-20.0f)  /* the mountain */
#define MT_Z (-100.0f)
#define MT_R 82.0f
#define MT_TOP 28.0f  /* round 55h: the flat top's height (the old pointed peak was 72) */
#define MT_SPAN 0.72f /* the slope: from the foot (t 1) to t 0.28 - the top (radius ~23) is flat */
#define MT_SOFT 0.2f
#define HL_X 0.0f      /* the low hill */
#define HL_Z 112.0f
#define HL_A 145.0f
#define HL_B 105.0f
#define HL_H 11.0f
#define RD_X 0.0f      /* the ring road: centre, half width */
#define RD_Z (-15.0f)
#define RD_W 11.0f /* (round 55: 8 -> 11 - two traffic cars meeting need > 2 x CAR_R between the lanes) */
#define RD_LIFT 0.45f  /* (over the snow) */
#define SW_IN (RD_W + 0.9f) /* round 55b: the pavements along the road (from the kerb out), raised a little over the road */
#define SW_OUT (RD_W + 5.6f)
#define IP_WALK_RGB 0x6E7176  /* round 55h: pavements and paths dark grey (x the light grey knob plate) */
#define IP_WALK_SIDE 0x3E4044 /* ... their sides */
#define IP_KERB_RGB 0x5A5D62  /* the kerbs: dark grey and white blocks */
#define SW_LIFT 0.62f
#define NUB_UV 0.25f /* knob plate texture repeats (per unit) */
#define CV_FY 0.6f     /* the cave: floor, tunnel height / half width, the room's radius and height */
#define CV_H 10.0f
#define CV_TW 5.5f
#define CV_RR 15.0f
#define CV_RH 13.5f
#define DM_X (-10.0f)  /* the dome (on the hill's top; the ground is flattened under it: ip_h) */
#define DM_Z 78.0f
#define DM_S 2.5f      /* LEGO Racers' dome (racec1r3/glass01, model units) made whole: scale (round 55: twice the old size) */
#define DM_CUT (-10.85f) /* the model's cut (x): the mirror plane and the whole dome's middle */
#define DM_Y0 (-11.44f)  /* the model's floor */
#define DM_HL (22.0f * DM_S) /* half length (towards the door) / half width */
#define DM_HW (17.9f * DM_S)
#define DM_FACE_X 110.0f /* the door faces this way (the ship's corner of the planet) */
#define DM_FACE_Z (-30.0f)
#define DM_PORTAL 32.0f /* (round 55b: 22 -> 32) */ /* the portal stands beside the dome (its +side), this far out from the wall */
static Vec3 dome_fw(void) { return v3_norm(v3(DM_FACE_X - DM_X, 0, DM_FACE_Z - DM_Z)); }
typedef struct { f32 x, z; } IpV2;
static IpV2 g_cv_dir, g_cv_mouth, g_cv_room;
static f32 g_cv_len;

static f32 rd_r(f32 th) { return 192.0f + 10.0f * sinf(3.0f * th + 1.0f) + 5.0f * sinf(5.0f * th + 2.0f); }
static f32 rd_dist(f32 x, f32 z) {
    f32 dx = x - RD_X, dz = z - RD_Z;
    return fabsf(sqrtf(dx * dx + dz * dz) - rd_r(atan2f(dz, dx)));
}
static f32 mt_h(f32 x, f32 z) { /* round 55h: a flat top you can walk up to - no sharp peak */
    f32 dx = x - MT_X, dz = z - MT_Z, d = sqrtf(dx * dx + dz * dz), a = atan2f(dz, dx);
    f32 rad = MT_R * (1.0f + 0.04f * sinf(3.0f * a + 0.7f) + 0.02f * sinf(7.0f * a + 2.1f));
    f32 t = d / rad;
    if (t >= 1.0f) return 0;
    /* the slope's profile: even (max ~0.65 = walkable), soft at the foot and at the top's edge (MT_SOFT) */
    f32 u = (1.0f - t) / MT_SPAN, k = MT_SOFT, f;
    if (u >= 1.0f) f = 1.0f - k;
    else if (u < k) f = u * u / (2.0f * k);
    else if (u > 1.0f - k) f = (1.0f - k) - (1.0f - u) * (1.0f - u) / (2.0f * k);
    else f = k * 0.5f + (u - k);
    f32 h = MT_TOP * f / (1.0f - k);
    if (u < 1.0f) h += 1.5f * (1.0f - t) * t * (0.5f + 0.5f * sinf(a * 9.0f + d * 0.11f)); /* (crags) */
    else h += 0.4f * sinf(a * 5.0f + d * 0.3f) * CLAMP((u - 1.0f) * 4.0f, 0.0f, 1.0f); /* (a little unevenness on top) */
    return h;
}
static f32 hl_h(f32 x, f32 z) {
    f32 dx = (x - HL_X) / HL_A, dz = (z - HL_Z) / HL_B;
    f32 e = sqrtf(dx * dx + dz * dz) * (1.0f + 0.06f * sinf(4.0f * atan2f(dz, dx) + 1.0f));
    if (e >= 1.0f) return 0;
    f32 k = CLAMP((1.0f - e) / 0.3f, 0.0f, 1.0f); /* (its sides: blue rock with white crags, like the base plate - ip_ground) */
    return HL_H * k * k * (3.0f - 2.0f * k);
}
/* the ground's height (local); *fl: 1 = raised over the cave (its roof), 2 = cut down into the cave's gully */
static f32 ip_h(f32 x, f32 z, int *fl) {
    f32 rd = rd_dist(x, z), k = CLAMP((rd - SW_OUT - 1.0f) / 12.0f, 0.0f, 1.0f);
    f32 h = MAX(hl_h(x, z), mt_h(x, z) * k * k * (3.0f - 2.0f * k)); /* (the mountain keeps off the road) */
    { /* the dome's plateau (its long axis points at the portal, P+(110,-30)) */
        Vec3 f = dome_fw();
        f32 dx = x - DM_X, dz = z - DM_Z, al = fabsf(dx * f.x + dz * f.z), sv = -dx * f.z + dz * f.x, ac = fabsf(sv);
        f32 e = MAX(al - DM_HL - 6.0f, ac - DM_HW - (sv > 0 ? DM_PORTAL + 22.0f : 6.0f)); /* (the portal's side wider: round 57 room for cars to come out) */
        if (e < 36.0f) { /* (round 58: a soft slope down from it - 14 was too steep to walk up in places) */
            f32 t = CLAMP(1.0f - e / 36.0f, 0.0f, 1.0f);
            t = t * t * (3.0f - 2.0f * t);
            h += (HL_H - h) * t * (h < HL_H ? 1.0f : 0.0f);
        }
    }
    f32 qx = x - g_cv_mouth.x, qz = z - g_cv_mouth.z;
    f32 a = qx * g_cv_dir.x + qz * g_cv_dir.z, l = fabsf(-qx * g_cv_dir.z + qz * g_cv_dir.x);
    if (fl) *fl = 0;
    if (a > 0 && a < 70.0f) { /* the gully up to the cave's mouth */
        f32 wl = CLAMP((CV_TW + 12.0f - l) / 8.0f, 0.0f, 1.0f);
        wl = wl * wl * (3.0f - 2.0f * wl);
        if (wl > 0.5f && h > CV_FY + 1.0f && fl) *fl = 2;
        h += (MIN(h, CV_FY) - h) * wl;
    } else if (a <= 0) { /* over the tunnel and the room: at least a roof's thickness */
        f32 rx = x - g_cv_room.x, rz = z - g_cv_room.z;
        int over_room = rx * rx + rz * rz < (CV_RR + 3.0f) * (CV_RR + 3.0f);
        int over_tun = l < CV_TW + 3.0f && a > -(g_cv_len + 4.0f);
        if (over_tun || over_room) {
            f32 top = CV_FY + (over_room ? CV_RH + 4.0f : CV_H + 3.0f);
            if (h < top) h = top;
            if (fl && over_tun) *fl = 1;
        }
    }
    return h;
}
static void ip_cave_setup(void) {
    f32 dl = sqrtf(0.62f * 0.62f + 0.78f * 0.78f);
    g_cv_dir = (IpV2){0.62f / dl, -0.78f / dl}; /* north-east (the green circle in the drawing) */
    f32 d = 10.0f;
    while (d < MT_R && mt_h(MT_X + g_cv_dir.x * d, MT_Z + g_cv_dir.z * d) > 21.0f) d += 0.5f;
    g_cv_mouth = (IpV2){MT_X + g_cv_dir.x * d, MT_Z + g_cv_dir.z * d};
    g_cv_room = (IpV2){MT_X + g_cv_dir.x * 10.0f, MT_Z + g_cv_dir.z * 10.0f};
    g_cv_len = d - 10.0f; /* mouth -> room centre */
}

/* an ice crystal: a pointed hexagonal prism (local mesh space), leaning a little (h < 0: hanging down, an icicle) */
static void ice_crystal(MeshBuilder *mb, Vec3 b, f32 h, f32 r, f32 lean, f32 rot, u32 rgb) {
    Vec3 top = v3(b.x + sinf(rot) * lean, b.y + h, b.z + cosf(rot) * lean), mid = v3(b.x + sinf(rot) * lean * 0.75f, b.y + h * 0.75f, b.z + cosf(rot) * lean * 0.75f);
    f32 sg = h < 0 ? -1.0f : 1.0f;
    for (int k = 0; k < 6; k++) {
        f32 a0 = rot + 1.0471976f * k, a1 = a0 + 1.0471976f, am = a0 + 0.5235988f;
        Vec3 p0 = v3(b.x + cosf(a0) * r, b.y - sg, b.z + sinf(a0) * r), p1 = v3(b.x + cosf(a1) * r, b.y - sg, b.z + sinf(a1) * r);
        Vec3 q0 = v3(mid.x + cosf(a0) * r, mid.y, mid.z + sinf(a0) * r), q1 = v3(mid.x + cosf(a1) * r, mid.y, mid.z + sinf(a1) * r);
        oquad(mb, p0, p1, q1, q0, v3(cosf(am), 0.2f * sg, sinf(am)), k & 1 ? rgb : ip_mix(rgb, 0xffffff, 0.45f));
        oquad(mb, q0, q1, top, top, v3(cosf(am), 0.8f * sg, sinf(am)), ip_mix(rgb, 0xffffff, 0.6f));
    }
}

/* a flat panel in the plane o + u*x + v*y (n = its outside: drawn a hair out along it) */
static void ip_panel(MeshBuilder *mb, Vec3 o, Vec3 u, Vec3 v, Vec3 n, f32 x0, f32 y0, f32 x1, f32 y1, f32 eps, u32 rgb) {
    Vec3 e = v3_scale(n, eps);
    Vec3 a = v3_add(e, v3_add(o, v3_add(v3_scale(u, x0), v3_scale(v, y0)))), b = v3_add(e, v3_add(o, v3_add(v3_scale(u, x1), v3_scale(v, y0))));
    Vec3 c = v3_add(e, v3_add(o, v3_add(v3_scale(u, x1), v3_scale(v, y1)))), d = v3_add(e, v3_add(o, v3_add(v3_scale(u, x0), v3_scale(v, y1))));
    oquad(mb, a, b, c, d, n, rgb);
}
/* an Ice Planet computer (LEGO's printed 1x2 tile: black panel, yellow-framed blue screens) on a desk at b, facing -z */
static void ip_computer(MeshBuilder *mb, Vec3 b, int kind) {
    const u32 GR = 0xA0A5A9, WH = 0xF4F4F4, BK = 0x1b1b1b, BL = 0x0055BF, YE = 0xF2CD37;
    mb_box(mb, v3(b.x - 1.4f, b.y, b.z - 0.6f), v3(b.x + 1.4f, b.y + 0.7f, b.z + 0.9f), WH); /* the body */
    Vec3 o = v3(b.x - 1.3f, b.y + 0.7f, b.z - 0.55f), u = v3(1, 0, 0), v = v3_norm(v3(0, 0.8f, 1.0f)), n = v3_norm(v3(0, 1.0f, -0.8f));
    mb_box(mb, v3(b.x - 1.4f, b.y + 0.7f, b.z + 0.2f), v3(b.x + 1.4f, b.y + 1.55f, b.z + 0.9f), GR); /* the slope's back */
    ip_panel(mb, o, u, v, n, 0, 0, 2.6f, 1.3f, 0.02f, GR);                       /* the sloped top ... */
    ip_panel(mb, o, u, v, n, 0.1f, 0.1f, 2.5f, 1.2f, 0.05f, BK);                 /* ... its black panel */
    for (int k = 0; k < 3; k++) { /* three yellow-framed screens */
        f32 x = 0.25f + k * 0.78f;
        ip_panel(mb, o, u, v, n, x, 0.55f, x + 0.66f, 1.12f, 0.08f, YE);
        ip_panel(mb, o, u, v, n, x + 0.08f, 0.63f, x + 0.58f, 1.04f, 0.1f, BL);
        if ((k + kind) % 3 == 0) ip_panel(mb, o, u, v, n, x + 0.18f, 0.7f, x + 0.48f, 0.86f, 0.12f, WH); /* (a snowy mountain) */
        else if ((k + kind) % 3 == 1)
            for (int d = 0; d < 3; d++) ip_panel(mb, o, u, v, n, x + 0.14f + d * 0.14f, 0.7f + (d & 1) * 0.14f, x + 0.22f + d * 0.14f, 0.78f + (d & 1) * 0.14f, 0.12f, BK);
        else ip_panel(mb, o, u, v, n, x + 0.2f, 0.73f, x + 0.46f, 0.94f, 0.12f, WH); /* (the Ice Planet logo) */
    }
    for (int k = 0; k < 3; k++) { /* blue strips with yellow marks */
        ip_panel(mb, o, u, v, n, 0.25f + k * 0.78f, 0.18f, 0.9f + k * 0.78f, 0.42f, 0.08f, BL);
        ip_panel(mb, o, u, v, n, 0.35f + k * 0.78f, 0.26f, 0.55f + k * 0.78f, 0.34f, 0.1f, YE);
    }
    if (kind & 1) { /* a monitor behind */
        mb_box(mb, v3(b.x - 0.15f, b.y + 1.55f, b.z + 0.4f), v3(b.x + 0.15f, b.y + 2.2f, b.z + 0.7f), GR);
        mb_box(mb, v3(b.x - 1.2f, b.y + 2.2f, b.z + 0.35f), v3(b.x + 1.2f, b.y + 3.8f, b.z + 0.75f), WH);
        mb_box(mb, v3(b.x - 1.0f, b.y + 2.4f, b.z + 0.3f), v3(b.x + 1.0f, b.y + 3.6f, b.z + 0.36f), BL);
        mb_box(mb, v3(b.x - 0.3f, b.y + 2.8f, b.z + 0.26f), v3(b.x + 0.3f, b.y + 3.2f, b.z + 0.31f), WH);
    }
}

/* the ground mesh (both LODs) - a polar grid (rings x segments) of ip_h, textured by slope: blue rock with white ice
 * crags on the steep slopes (ipnwwal0/1, like LEGO's Ice Planet base plates), snow on the flat; the cave's doorway quads
 * are left out (lod 0) */
static void ip_ground(MeshBuilder *mb, Vec3 P, int lod) {
    const int NS = lod ? 28 : 84, NR = lod ? 7 : 32;
    const f32 RE = IP_R - 6.0f;
    u32 t_snow = texcache_get("gamedata/racec1r3/ip_ice.brt"), t_snow2 = texcache_get("gamedata/racec1r3/ip_ice2.brt");
    u32 t_rock = texcache_get("gamedata/racec1r3/ipnwwal0.brt"), t_rock2 = texcache_get("gamedata/racec1r3/ipnwwal1.brt");
    static Vec3 gp[33][85];
    static int gf[33][85];
    for (int i = 0; i <= NR; i++)
        for (int j = 0; j < NS; j++) {
            f32 r = RE * i / NR, a = 6.2831853f * j / NS;
            f32 x = cosf(a) * r, z = sinf(a) * r;
            gp[i][j] = v3(x, ip_h(x, z, &gf[i][j]), z);
        }
    int skipped = 0;
    for (int i = 0; i < NR; i++)
        for (int j = 0; j < NS; j++) {
            int j1 = (j + 1) % NS;
            Vec3 q[4] = {gp[i][j], gp[i + 1][j], gp[i + 1][j1], gp[i][j1]};
            int f = gf[i][j] | gf[i + 1][j] | gf[i + 1][j1] | gf[i][j1];
            if (!lod && f == 3) { skipped++; continue; } /* the cave's doorway */
            Vec3 n = v3_cross(v3_sub(q[2], q[0]), v3_sub(q[1], q[3]));
            if (v3_len(n) < 1e-6f) n = v3_cross(v3_sub(q[1], q[0]), v3_sub(q[2], q[0]));
            n = v3_norm(n);
            if (n.y < 0) n = v3_scale(n, -1.0f);
            f32 hy = (q[0].y + q[1].y + q[2].y + q[3].y) * 0.25f;
            Vec3 cc0 = v3_scale(v3_add(v3_add(q[0], q[1]), v3_add(q[2], q[3])), 0.25f);
            int mount0 = (cc0.x - MT_X) * (cc0.x - MT_X) + (cc0.z - MT_Z) * (cc0.z - MT_Z) < (MT_R * 1.25f) * (MT_R * 1.25f);
            f32 hh = hl_h(cc0.x, cc0.z);
            int steep = mount0 && n.y < 0.8f; /* (the hill: blue snow on its sides instead - per corner, smooth) */
            (void)hh;
            Vec3 cc = v3_scale(v3_add(v3_add(q[0], q[1]), v3_add(q[2], q[3])), 0.25f);
            int mount = (cc.x - MT_X) * (cc.x - MT_X) + (cc.z - MT_Z) * (cc.z - MT_Z) < (MT_R * 1.25f) * (MT_R * 1.25f);
            int cap = mount && hy > MT_TOP - 1.5f; /* (round 55h: the flat top is snow) */
            mb_texture(mb, cap ? t_snow2 : steep ? (mount ? t_rock : t_rock2) : t_snow);
            f32 uv[8];
            u32 c[4];
            for (int k = 0; k < 4; k++) {
                if (steep && !cap) { /* the wall texture: round the feature, white crags at the foot */
                    f32 fx = mount ? MT_X : HL_X, fz = mount ? MT_Z : HL_Z;
                    f32 ang = atan2f(q[k].z - fz, q[k].x - fx), angc = atan2f(cc.z - fz, cc.x - fx);
                    if (ang - angc > 3.1415927f) ang -= 6.2831853f;
                    if (ang - angc < -3.1415927f) ang += 6.2831853f;
                    uv[k * 2] = ang * (mount ? 4.0f : 7.0f), uv[k * 2 + 1] = mount ? q[k].y / 26.0f : hl_h(q[k].x, q[k].z) / HL_H; /* (white crags at the foot) */
                } else uv[k * 2] = q[k].x / 16.0f, uv[k * 2 + 1] = q[k].z / 16.0f;
                f32 sh = 0.74f + 0.26f * CLAMP(n.y * 0.7f + n.x * 0.25f - n.z * 0.15f, 0.0f, 1.0f);
                u32 base = steep && !cap ? 0xE8EEFF : 0xF4F8FF;
                if (!mount) { /* the hill's side: LEGO blue fading to white snow on its top and at its foot */
                    f32 kh = hl_h(q[k].x, q[k].z) / HL_H;
                    base = ip_mix(base, 0x4A78E0, CLAMP(kh * (1.0f - kh) * 4.4f, 0.0f, 1.0f));
                }
                c[k] = ip_mix(0, base, sh);
            }
            oquad4(mb, q, uv, c, v3(0, 1, 0));
            if (!lod) cquad(v3_add(P, q[0]), v3_add(P, q[1]), v3_add(P, q[2]), v3_add(P, q[3]), S_ROAD);
        }
    if (!lod && plat_getenv("BRW_SITES")) LOG("ice planet: cave doorway %d quads left out, mouth %.0f %.0f", skipped, P.x + g_cv_mouth.x, P.z + g_cv_mouth.z);
}

/* round 55b: the Ice Planet's pedestrian lanes (world space), kept here until the island's lanes are made - ice_walks() */
#define IPW_MAX 1600
static Vec3 g_ipw[IPW_MAX];
static u8 g_ipwb[IPW_MAX];
static int g_nipw;
static void ipw_add(Vec3 p, int brk) {
    if (g_nipw < IPW_MAX) g_ipw[g_nipw] = p, g_ipwb[g_nipw++] = (u8)brk;
}
static void ice_walks(void) { /* (worldgen: after the island's lanes) */
    for (int i = 0; i < g_nipw && g_w->walk && g_w->nwalk < MAX_WALK - 1; i++) {
        g_w->walk[g_w->nwalk] = g_ipw[i];
        g_w->walk_brk[g_w->nwalk++] = g_ipwb[i];
    }
    if (g_w->nwalk) g_w->walk_brk[g_w->nwalk - 1] = 1;
    if (plat_getenv("BRW_SITES")) LOG("ice planet: %d walk points (all lanes %d)", g_nipw, g_w->nwalk);
}
/* a paved path (Ice Planet tiles: light grey checks, blue edges) from a to b (planet-local), following the ground; drawn
 * in a mesh whose origin is o (local), dy over the snow; lane: also a pedestrian lane along it (world = P + local) */
static void ip_path(MeshBuilder *mb, Vec3 P, Vec3 o, Vec3 a, Vec3 b, f32 hw, int lane) {
    Vec3 d = v3_sub(b, a);
    d.y = 0;
    f32 len = v3_len(d);
    if (len < 0.5f) return;
    Vec3 f = v3_scale(d, 1.0f / len), sd = v3(-f.z, 0, f.x);
    /* round 55h: the plates reach hw past both ends - the pieces overlap at the corners (round the dome they left wedge-shaped gaps) */
    f32 ta = -hw, tl = len + 2.0f * hw;
    int n = (int)(tl / 3.0f) + 1;
    mb_texture(mb, texcache_get("gamedata/racec1r3/adnubint.brt")); /* (round 55c: LEGO knob plates) */
    for (int i = 0; i < n; i++) {
        f32 t0 = ta + tl * i / n, t1 = ta + tl * (i + 1) / n;
        f32 off[4] = {-hw, -hw + 0.8f, hw - 0.8f, hw};
        for (int k = 0; k < 3; k++) {
            Vec3 q[4];
            f32 tt[4] = {t0, t1, t1, t0}, ss[4] = {off[k], off[k], off[k + 1], off[k + 1]}, uv[8];
            u32 col = IP_WALK_RGB, cc[4] = {col, col, col, col}; /* (round 55h: dark grey all over - no blue edges) */
            for (int c = 0; c < 4; c++) {
                Vec3 w = v3_add(a, v3_add(v3_scale(f, tt[c]), v3_scale(sd, ss[c])));
                q[c] = v3(w.x - o.x, ip_h(w.x, w.z, NULL) + 0.13f - o.y, w.z - o.z); /* (one height: the overlaps lie in one plane) */
                uv[c * 2] = q[c].x * NUB_UV, uv[c * 2 + 1] = q[c].z * NUB_UV;
            }
            oquad4(mb, q, uv, cc, v3(0, 1, 0));
        }
    }
    mb_texture(mb, 0);
    if (lane) {
        int m = (int)(len / 5.0f) + 1;
        for (int i = 0; i <= m; i++) {
            Vec3 w = v3_add(a, v3_scale(f, len * i / m));
            ipw_add(v3(P.x + w.x, P.y + ip_h(w.x, w.z, NULL) + 0.4f, P.z + w.z), i == m);
        }
    }
}

/* the ring road (in the planet's mesh; its centre line goes to World.ip_road for the cars) */
static void ip_road(MeshBuilder *mb, Vec3 P) {
    enum { N = 120 };
    u32 t_trk = texcache_get("gamedata/racec1r3/ip_trk.brt"), t_nub = texcache_get("gamedata/racec1r3/adnubint.brt");
    static Vec3 c[N], sd[N];
    for (int i = 0; i < N; i++) {
        f32 th = 6.2831853f * i / N, r = rd_r(th);
        c[i] = v3(RD_X + cosf(th) * r, 0, RD_Z + sinf(th) * r);
    }
    for (int i = 0; i < N; i++) {
        Vec3 t = v3_sub(c[(i + 1) % N], c[(i + N - 1) % N]);
        sd[i] = v3_norm(v3(t.z, 0, -t.x)); /* (outwards) */
        if (v3_dot(sd[i], v3(c[i].x - RD_X, 0, c[i].z - RD_Z)) < 0) sd[i] = v3_scale(sd[i], -1.0f);
    }
    Vec3 *road = arena_alloc(g_a, N * sizeof(Vec3), 8);
    for (int i = 0; i < N; i++) {
        c[i].y = ip_h(c[i].x, c[i].z, NULL) + RD_LIFT;
        if (road) road[i] = v3_add(P, c[i]);
    }
    g_w->ip_road = road;
    g_w->nip_road = road ? N : 0;
    for (int i = 0; i < N; i++) {
        int i1 = (i + 1) % N;
        f32 off[5] = {-RD_W - 0.9f, -RD_W, 0, RD_W, RD_W + 0.9f}; /* kerb, lane, lane, kerb */
        Vec3 pa[5], pb[5];
        for (int k = 0; k < 5; k++) {
            pa[k] = v3_add(c[i], v3_scale(sd[i], off[k]));
            pb[k] = v3_add(c[i1], v3_scale(sd[i1], off[k]));
            pa[k].y = ip_h(pa[k].x, pa[k].z, NULL) + RD_LIFT;
            pb[k].y = ip_h(pb[k].x, pb[k].z, NULL) + RD_LIFT;
        }
        mb_texture(mb, t_trk);
        f32 v0 = (f32)(i % 32) * 0.5f;
        for (int k = 1; k < 3; k++) {
            Vec3 q[4] = {pa[k], pb[k], pb[k + 1], pa[k + 1]};
            f32 uv[8] = {(f32)(k - 1), v0, (f32)(k - 1), v0 + 0.5f, (f32)k, v0 + 0.5f, (f32)k, v0};
            u32 cc[4] = {0xD2DEF2, 0xD2DEF2, 0xD2DEF2, 0xD2DEF2};
            oquad4(mb, q, uv, cc, v3(0, 1, 0)); /* (no collision of its own: the ground's, RD_LIFT below - as on the island) */
        }
        mb_texture(mb, 0);
        for (int e = 0; e < 2; e++) { /* kerbs: blue and white blocks, a bit raised */
            int k = e ? 3 : 0;
            Vec3 u = v3(0, 0.22f, 0);
            oquad(mb, v3_add(pa[k], u), v3_add(pb[k], u), v3_add(pb[k + 1], u), v3_add(pa[k + 1], u), v3(0, 1, 0), (i & 1) ? IP_KERB_RGB : 0xF4F4F4); /* (round 55h: grey and white, not blue) */
            Vec3 o0 = e ? pa[4] : pa[0], o1 = e ? pb[4] : pb[0];
            oquad(mb, v3_add(o0, u), v3_add(o1, u), v3_sub(o1, v3(0, 0.6f, 0)), v3_sub(o0, v3(0, 0.6f, 0)), v3_scale(sd[i], e ? 1.0f : -1.0f), IP_WALK_SIDE);
        }
        for (int e = 0; e < 2; e++) { /* round 55b: the pavements, both sides - light grey checks, a blue outer edge */
            f32 sg = e ? 1.0f : -1.0f, o3[4] = {SW_IN, SW_IN + 2.35f, SW_OUT - 0.5f, SW_OUT};
            Vec3 qa[4], qb[4];
            for (int k = 0; k < 4; k++) {
                qa[k] = v3_add(c[i], v3_scale(sd[i], sg * o3[k]));
                qb[k] = v3_add(c[i1], v3_scale(sd[i1], sg * o3[k]));
                qa[k].y = ip_h(qa[k].x, qa[k].z, NULL) + SW_LIFT;
                qb[k].y = ip_h(qb[k].x, qb[k].z, NULL) + SW_LIFT;
            }
            mb_texture(mb, t_nub); /* (round 55c: LEGO knob plates - light grey, the outer edge blue) */
            for (int k = 0; k < 3; k++) {
                u32 col = IP_WALK_RGB; /* (round 55h: dark grey, no blue edge) */
                Vec3 q[4] = {qa[k], qb[k], qb[k + 1], qa[k + 1]};
                f32 uv[8];
                u32 cc[4] = {col, col, col, col};
                for (int c2 = 0; c2 < 4; c2++) uv[c2 * 2] = q[c2].x * NUB_UV, uv[c2 * 2 + 1] = q[c2].z * NUB_UV;
                oquad4(mb, q, uv, cc, v3(0, 1, 0));
            }
            mb_texture(mb, 0);
            Vec3 dn = v3(0, -0.9f, 0); /* its outer side, down into the snow */
            oquad(mb, qa[3], v3_add(qa[3], dn), v3_add(qb[3], dn), qb[3], v3_scale(sd[i], sg), IP_WALK_SIDE);
            Vec3 cd = v3(0, -(SW_LIFT - 0.3f), 0); /* (collision 0.3 over the ground: people stand on it) */
            cquad(v3_add(P, v3_add(qa[0], cd)), v3_add(P, v3_add(qb[0], cd)), v3_add(P, v3_add(qb[3], cd)), v3_add(P, v3_add(qa[3], cd)), S_ROAD);
        }
        if ((i & 3) < 2) { /* the dashed middle line (round 55h: white - orange before) */
            Vec3 a0 = v3_add(c[i], v3_scale(sd[i], -0.35f)), a1 = v3_add(c[i], v3_scale(sd[i], 0.35f));
            Vec3 b0 = v3_add(c[i1], v3_scale(sd[i1], -0.35f)), b1 = v3_add(c[i1], v3_scale(sd[i1], 0.35f));
            Vec3 u = v3(0, 0.06f, 0);
            oquad(mb, v3_add(a0, u), v3_add(b0, u), v3_add(b1, u), v3_add(a1, u), v3(0, 1, 0), 0xF4F4F4);
        }
        /* (round 55c: no lamp posts - they did not fit in) */
    }
    for (int e = 0; e < 2; e++) /* the pavements' pedestrian lanes (two a segment), each a loop */
        for (int i = 0; i <= N * 2; i++) {
            int a0 = (i / 2) % N, a1 = (a0 + 1) % N;
            f32 t = (i & 1) * 0.5f, so = (e ? 1.0f : -1.0f) * (SW_IN + SW_OUT) * 0.5f;
            Vec3 pa = v3_add(c[a0], v3_scale(sd[a0], so)), pb = v3_add(c[a1], v3_scale(sd[a1], so));
            Vec3 w = v3_add(pa, v3_scale(v3_sub(pb, pa), t));
            ipw_add(v3(P.x + w.x, P.y + ip_h(w.x, w.z, NULL) + 0.4f, P.z + w.z), i == N * 2);
        }
}

/* the secret cave in the mountain: a tunnel from the gully to a round room (ice walls), its doorway face; a chest, a
 * power-up, crystals, lights */
static void ip_cave(Vec3 P) {
    MeshBuilder mb;
    Vec3 C = v3(P.x + g_cv_room.x, P.y + CV_FY, P.z + g_cv_room.z); /* the room's floor centre (world): the mesh's origin */
    if (!mb_begin(&mb, g_a, 60.0f)) return;
    u32 t_icev = texcache_get("gamedata/racec1r3/ip_icev.brt"), t_tice = texcache_get("gamedata/racec1r3/ip_tice.brt");
    u32 t_snow = texcache_get("gamedata/racec1r3/ip_ice2.brt"), t_rock = texcache_get("gamedata/racec1r3/ipnwwal0.brt");
    Vec3 dir = v3(g_cv_dir.x, 0, g_cv_dir.z), side = v3(-g_cv_dir.z, 0, g_cv_dir.x);
    const int NW = 16;
    f32 dang = atan2f(dir.z, dir.x), gap = asinf((CV_TW + 0.3f) / CV_RR);
    for (int k = 0; k < NW; k++) { /* the room: wall, ceiling (a low cone), floor */
        f32 a0 = 6.2831853f * k / NW, a1 = 6.2831853f * (k + 1) / NW, am = (a0 + a1) * 0.5f;
        Vec3 e0 = v3(cosf(a0) * CV_RR, 0, sinf(a0) * CV_RR), e1 = v3(cosf(a1) * CV_RR, 0, sinf(a1) * CV_RR), in = v3(-cosf(am), 0, -sinf(am));
        f32 da = fabsf(remainderf(am - dang, 6.2831853f));
        Vec3 t0 = v3_add(e0, v3(0, CV_RH, 0)), t1 = v3_add(e1, v3(0, CV_RH, 0)), top = v3(0, CV_RH + 3.5f, 0);
        mb_texture(&mb, t_tice);
        f32 uv2[8] = {0, 0, 0, 1, 1, 1, 1, 0};
        u32 cl[4] = {0xC8DCF4, 0xC8DCF4, 0xE8F2FF, 0xE8F2FF};
        Vec3 cq[4] = {t0, t1, top, top};
        oquad4(&mb, cq, uv2, cl, v3(0, -1, 0));
        cquad(v3_add(C, t0), v3_add(C, t1), v3_add(C, top), v3_add(C, top), S_WALL);
        mb_texture(&mb, t_snow);
        Vec3 fq[4] = {v3(0, 0, 0), e0, e1, v3(0, 0, 0)};
        f32 fuv[8] = {0, 0, e0.x / 10.0f, e0.z / 10.0f, e1.x / 10.0f, e1.z / 10.0f, 0, 0};
        u32 fc[4] = {0xF4F8FF, 0xE0E8F6, 0xE0E8F6, 0xF4F8FF};
        oquad4(&mb, fq, fuv, fc, v3(0, 1, 0));
        cquad(v3_add(C, fq[0]), v3_add(C, fq[1]), v3_add(C, fq[2]), v3_add(C, fq[3]), S_ROAD);
        if (da < gap + 0.2f) continue; /* (the tunnel comes in here) */
        mb_texture(&mb, t_icev);
        Vec3 wq[4] = {v3_add(e0, v3(0, -0.5f, 0)), t0, t1, v3_add(e1, v3(0, -0.5f, 0))};
        f32 uv[8] = {k * 0.5f, 1, k * 0.5f, 0, (k + 1) * 0.5f, 0, (k + 1) * 0.5f, 1};
        u32 wc[4] = {0xB8D0F0, 0xE8F2FF, 0xE8F2FF, 0xB8D0F0};
        oquad4(&mb, wq, uv, wc, in);
        cquad(v3_add(C, wq[0]), v3_add(C, wq[1]), v3_add(C, wq[2]), v3_add(C, wq[3]), S_WALL);
    }
    /* the tunnel: from the room's wall out to just past the mouth */
    f32 a_in = sqrtf(CV_RR * CV_RR - CV_TW * CV_TW) - 1.0f, a_out = g_cv_len + 3.2f;
    for (int sgn = -1; sgn <= 1; sgn += 2) { /* round 55d: the room's wall is left out a little wider than the tunnel - a wedge
                                              * each side of the tunnel's start had neither wall nor floor (walking out of the room
                                              * there you fell into the planet). A cheek wall from the last wall corner to the tunnel. */
        Vec3 e = v3(0, 0, 0);
        f32 best = -1.0f;
        for (int k = 0; k <= NW; k++) {
            f32 an = 6.2831853f * k / NW, am0 = an - 3.1415927f / NW, am1 = an + 3.1415927f / NW;
            int sk0 = fabsf(remainderf(am0 - dang, 6.2831853f)) < gap + 0.2f, sk1 = fabsf(remainderf(am1 - dang, 6.2831853f)) < gap + 0.2f;
            if (sk0 == sk1) continue; /* (a corner between a left-out and a built piece of wall) */
            Vec3 c = v3(cosf(an) * CV_RR, 0, sinf(an) * CV_RR);
            f32 sd = v3_dot(c, side) * (f32)sgn;
            if (sd > best) best = sd, e = c;
        }
        if (best < 0) continue;
        Vec3 b0 = v3_add(v3_scale(dir, a_in), v3_scale(side, sgn * CV_TW));
        Vec3 wq[4] = {v3_add(e, v3(0, -0.5f, 0)), v3_add(e, v3(0, CV_RH, 0)), v3_add(b0, v3(0, CV_H, 0)), v3_add(b0, v3(0, -0.5f, 0))};
        f32 uv[8] = {0, 1, 0, 0, 0.5f, 0, 0.5f, 1};
        u32 wc[4] = {0xB8D0F0, 0xE8F2FF, 0xE8F2FF, 0xB8D0F0};
        mb_texture(&mb, t_icev);
        oquad4(&mb, wq, uv, wc, v3_scale(side, -(f32)sgn));
        cquad(v3_add(C, wq[0]), v3_add(C, wq[1]), v3_add(C, wq[2]), v3_add(C, wq[3]), S_WALL);
    }
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        Vec3 b0 = v3_add(v3_scale(dir, a_in), v3_scale(side, sgn * CV_TW)), b1 = v3_add(v3_scale(dir, a_out), v3_scale(side, sgn * CV_TW));
        Vec3 wq[4] = {v3_add(b0, v3(0, -0.5f, 0)), v3_add(b0, v3(0, CV_H, 0)), v3_add(b1, v3(0, CV_H, 0)), v3_add(b1, v3(0, -0.5f, 0))};
        f32 uv[8] = {0, 1, 0, 0, g_cv_len / 10.0f, 0, g_cv_len / 10.0f, 1};
        u32 wc[4] = {0xB8D0F0, 0xE8F2FF, 0xE8F2FF, 0xB8D0F0};
        mb_texture(&mb, t_icev);
        oquad4(&mb, wq, uv, wc, v3_scale(side, -(f32)sgn));
        cquad(v3_add(C, wq[0]), v3_add(C, wq[1]), v3_add(C, wq[2]), v3_add(C, wq[3]), S_WALL);
    }
    Vec3 o = v3_scale(dir, a_out);
    {
        Vec3 l0 = v3_add(v3_scale(dir, a_in), v3_scale(side, -CV_TW)), l1 = v3_add(v3_scale(dir, a_out), v3_scale(side, -CV_TW));
        Vec3 r0 = v3_add(v3_scale(dir, a_in), v3_scale(side, CV_TW)), r1 = v3_add(v3_scale(dir, a_out), v3_scale(side, CV_TW));
        Vec3 up = v3(0, CV_H, 0);
        Vec3 cq[4] = {v3_add(l0, up), v3_add(l1, up), v3_add(r1, up), v3_add(r0, up)};
        f32 uv[8] = {0, 0, g_cv_len / 10.0f, 0, g_cv_len / 10.0f, 1, 0, 1};
        u32 cc[4] = {0xC8DCF4, 0xC8DCF4, 0xC8DCF4, 0xC8DCF4};
        mb_texture(&mb, t_tice);
        oquad4(&mb, cq, uv, cc, v3(0, -1, 0));
        cquad(v3_add(C, cq[0]), v3_add(C, cq[1]), v3_add(C, cq[2]), v3_add(C, cq[3]), S_WALL);
        Vec3 fq[4] = {l0, l1, r1, r0};
        mb_texture(&mb, t_snow);
        u32 fc[4] = {0xE8EEF8, 0xE8EEF8, 0xE8EEF8, 0xE8EEF8};
        oquad4(&mb, fq, uv, fc, v3(0, 1, 0));
        cquad(v3_add(C, fq[0]), v3_add(C, fq[1]), v3_add(C, fq[2]), v3_add(C, fq[3]), S_ROAD);
    }
    { /* an apron of floor under the doorway (round 55): the ground's quads round the mouth (~8 big) are left out, and the
       * tunnel's floor only reached 3 past it - you fell through into the planet. A hair under the gully's own ground. */
        f32 a0 = g_cv_len - 4.0f, a1 = g_cv_len + 16.0f, w = CV_TW + 12.0f;
        Vec3 l0 = v3_add(v3_scale(dir, a0), v3_scale(side, -w)), l1 = v3_add(v3_scale(dir, a1), v3_scale(side, -w));
        Vec3 r0 = v3_add(v3_scale(dir, a0), v3_scale(side, w)), r1 = v3_add(v3_scale(dir, a1), v3_scale(side, w));
        Vec3 dn = v3(0, -0.06f, 0);
        Vec3 fq[4] = {v3_add(l0, dn), v3_add(l1, dn), v3_add(r1, dn), v3_add(r0, dn)};
        f32 uv[8];
        u32 fc[4] = {0xE8EEF8, 0xE8EEF8, 0xE8EEF8, 0xE8EEF8};
        for (int k = 0; k < 4; k++) uv[k * 2] = fq[k].x / 10.0f, uv[k * 2 + 1] = fq[k].z / 10.0f;
        mb_texture(&mb, t_snow);
        oquad4(&mb, fq, uv, fc, v3(0, 1, 0));
        cquad(v3_add(C, l0), v3_add(C, l1), v3_add(C, r1), v3_add(C, r0), S_ROAD);
    }
    { /* the doorway's face: a rock wall round the opening (hides the cut in the mountain) */
        mb_texture(&mb, t_rock);
        const f32 FW = CV_TW + 15.0f;
        /* round 68: the face's top follows the mountain just behind the mouth (it was a fixed 23 high and 41 wide rectangle: with
         * the lowered mountain (round 55h) its corners stuck out of the slopes as dark spikes - "holes" in the mountain) */
        f32 ba = g_cv_len - 0.5f; /* (behind the mouth: the mountain, not the gully's cut) */
        #define FACE_TOP(sv) (ip_h(g_cv_room.x + dir.x * ba + side.x * (sv), g_cv_room.z + dir.z * ba + side.z * (sv), NULL) - CV_FY + 0.2f)
        const int NF = 16;
        for (int k = 0; k < NF; k++) {
            f32 s0 = -FW + 2.0f * FW * k / NF, s1 = -FW + 2.0f * FW * (k + 1) / NF;
            f32 h0 = MAX(FACE_TOP(s0), 0.5f), h1 = MAX(FACE_TOP(s1), 0.5f);
            f32 lo0 = -1.0f, lo1 = -1.0f;
            if (s1 > -CV_TW && s0 < CV_TW) { /* over the doorway: the lintel from the door's top */
                if (s0 < -CV_TW || s1 > CV_TW) { /* (a strip across the door's edge: split it) */
                    f32 e = s0 < -CV_TW ? -CV_TW : CV_TW;
                    f32 he = MAX(FACE_TOP(e), CV_H + 0.5f);
                    Vec3 qa[4] = {v3_add(o, v3_add(v3_scale(side, s0), v3(0, s0 < -CV_TW ? -1.0f : CV_H, 0))), v3_add(o, v3_add(v3_scale(side, s0), v3(0, h0, 0))),
                                  v3_add(o, v3_add(v3_scale(side, e), v3(0, he, 0))), v3_add(o, v3_add(v3_scale(side, e), v3(0, s0 < -CV_TW ? -1.0f : CV_H, 0)))};
                    Vec3 qb[4] = {v3_add(o, v3_add(v3_scale(side, e), v3(0, s0 < -CV_TW ? CV_H : -1.0f, 0))), v3_add(o, v3_add(v3_scale(side, e), v3(0, he, 0))),
                                  v3_add(o, v3_add(v3_scale(side, s1), v3(0, h1, 0))), v3_add(o, v3_add(v3_scale(side, s1), v3(0, s0 < -CV_TW ? CV_H : -1.0f, 0)))};
                    for (int f = 0; f < 2; f++) {
                        Vec3 *q = f ? qb : qa;
                        f32 uv[8];
                        u32 fc4[4];
                        for (int m = 0; m < 4; m++) uv[m * 2] = v3_dot(q[m], side) / 12.0f, uv[m * 2 + 1] = (q[m].y + 1.0f) / 26.0f, fc4[m] = 0xE8EEFF;
                        oquad4(&mb, q, uv, fc4, dir);
                        if (q[0].y < 0) cquad(v3_add(C, q[0]), v3_add(C, q[1]), v3_add(C, q[2]), v3_add(C, q[3]), S_WALL);
                    }
                    continue;
                }
                lo0 = lo1 = CV_H;
                h0 = MAX(h0, CV_H + 0.5f), h1 = MAX(h1, CV_H + 0.5f);
            }
            Vec3 q[4] = {v3_add(o, v3_add(v3_scale(side, s0), v3(0, lo0, 0))), v3_add(o, v3_add(v3_scale(side, s0), v3(0, h0, 0))),
                         v3_add(o, v3_add(v3_scale(side, s1), v3(0, h1, 0))), v3_add(o, v3_add(v3_scale(side, s1), v3(0, lo1, 0)))};
            f32 uv[8];
            u32 fc4[4];
            for (int m = 0; m < 4; m++) uv[m * 2] = v3_dot(q[m], side) / 12.0f, uv[m * 2 + 1] = (q[m].y + 1.0f) / 26.0f, fc4[m] = 0xE8EEFF;
            oquad4(&mb, q, uv, fc4, dir);
            if (lo0 < 0) cquad(v3_add(C, q[0]), v3_add(C, q[1]), v3_add(C, q[2]), v3_add(C, q[3]), S_WALL);
        }
        { /* round 58: a lid of snow behind the face, over the left-out ground quads (just under the ground where there is
           * ground; where the quads are missing it is the ground) - there were holes behind the face's top into the planet */
            enum { NA = 8, NS = 12 };
            f32 la0 = g_cv_len - 16.0f, la1 = a_out, lw = FW + 6.0f;
            Vec3 g[NA + 1][NS + 1];
            for (int i = 0; i <= NA; i++)
                for (int j = 0; j <= NS; j++) {
                    Vec3 v = v3_add(v3_scale(dir, la0 + (la1 - la0) * i / NA), v3_scale(side, -lw + 2.0f * lw * j / NS));
                    f32 al = MIN(la0 + (la1 - la0) * i / NA, ba), sv = -lw + 2.0f * lw * j / NS; /* (round 68: the mountain's own height -
                                                               * behind the mouth, like the face's top; before at least FH: a slab over the slopes) */
                    f32 gh = ip_h(g_cv_room.x + dir.x * al + side.x * sv, g_cv_room.z + dir.z * al + side.z * sv, NULL) - CV_FY - 0.12f;
                    g[i][j] = v3(v.x, gh, v.z);
                }
            mb_texture(&mb, t_snow);
            for (int i = 0; i < NA; i++)
                for (int j = 0; j < NS; j++) {
                    Vec3 q[4] = {g[i][j], g[i + 1][j], g[i + 1][j + 1], g[i][j + 1]};
                    f32 uv[8];
                    u32 fc[4] = {0xE8EEF8, 0xE8EEF8, 0xE8EEF8, 0xE8EEF8};
                    for (int k = 0; k < 4; k++) uv[k * 2] = q[k].x / 16.0f, uv[k * 2 + 1] = q[k].z / 16.0f;
                    oquad4(&mb, q, uv, fc, v3(0, 1, 0));
                    cquad(v3_add(C, q[0]), v3_add(C, q[1]), v3_add(C, q[2]), v3_add(C, q[3]), S_ROAD);
                }
        }
        mb_texture(&mb, 0); /* an icy frame round the door: posts + lintel (pale blue ice blocks), icicles */
        for (int sgn = -1; sgn <= 1; sgn += 2)
            for (int k = 0; k < 5; k++) {
                Vec3 pc = v3_add(o, v3_scale(side, sgn * (CV_TW + 0.6f)));
                f32 y = k * 2.1f, w2 = 0.9f + 0.25f * (k & 1);
                mb_box(&mb, v3(pc.x - w2, y, pc.z - w2), v3(pc.x + w2, y + 2.0f, pc.z + w2), k & 1 ? 0xBFE6FF : 0xE6F6FF);
            }
        for (int k = -3; k <= 3; k++) {
            Vec3 pc = v3_add(o, v3_scale(side, k * 2.0f));
            mb_box(&mb, v3(pc.x - 1.1f, CV_H - 0.3f, pc.z - 1.1f), v3(pc.x + 1.1f, CV_H + 1.6f, pc.z + 1.1f), k & 1 ? 0xBFE6FF : 0xE6F6FF);
            if (k != 0) ice_crystal(&mb, v3(pc.x, CV_H - 0.3f, pc.z), -1.6f - (k & 1) * 1.2f, 0.35f, 0, 0.3f * k, 0xBFE6FF); /* icicles */
        }
    }
    mb_texture(&mb, 0);
    for (int k = 0; k < 12; k++) { /* crystals round the room's wall */
        f32 a = dang + 0.9f + k * 0.42f;
        if (fabsf(remainderf(a - dang, 6.2831853f)) < 0.7f) continue;
        Vec3 b = v3(cosf(a) * (CV_RR - 2.0f), 0, sinf(a) * (CV_RR - 2.0f));
        ice_crystal(&mb, b, 3.0f + (k % 3) * 1.6f, 0.7f + (k % 2) * 0.3f, -0.8f, a, k % 3 ? 0x9FDCFF : 0xC8B8FF);
        ice_crystal(&mb, v3_add(b, v3(cosf(a + 1.6f) * 1.3f, 0, sinf(a + 1.6f) * 1.3f)), 1.8f, 0.45f, -0.5f, a + 0.7f, 0xD8F4FF);
    }
    Model *m = mb_finish(&mb, "ice planet cave");
    if (m) add_inst(m, m4_translate(C), v3_add(C, v3(dir.x * g_cv_len * 0.5f, 6.0f, dir.z * g_cv_len * 0.5f)), g_cv_len + CV_RR + 16.0f);
    /* in the room: a chest of gold and the freeze pistol (the secret's reward), light */
    add_chest(v3_sub(C, v3_scale(dir, CV_RR - 5.0f)));
    add_wspot(v3_add(C, v3(side.x * 6.0f, 0.9f, side.z * 6.0f)), WSPOT_FREEZE); /* round 59: the freeze pistol (no power-up here any more) */
    if (g_w->nlamps < 699) {
        g_w->lamp_brk[g_w->nlamps] = 0, g_w->lamps[g_w->nlamps++] = v3_add(C, v3(0, 12.6f, 0));
        Vec3 tl = v3_add(C, v3_scale(dir, a_in + 8.0f));
        g_w->lamp_brk[g_w->nlamps] = 0, g_w->lamps[g_w->nlamps++] = v3_add(tl, v3(0, 12.6f, 0)); /* (the pool on the floor; the bulb is up in the rock) */
    }
    for (int sgn = -1; sgn <= 1; sgn += 2) /* round 58: two Blacktron guards in the room, watching the way in (laser guns) */
        add_post(v3_add(C, v3(dir.x * 3.0f + side.x * sgn * 7.0f, 0.3f, dir.z * 3.0f + side.z * sgn * 7.0f)), dir.x, dir.z, POST_GANG, GROUP_BLACKTRON_W, 1);
    g_w->ip_cave = C;
}

/* the orange laser dome on the hill (round 55): LEGO Racers' own dome (racec1r3/glass01 - the track only has half of
 * it, cut where it meets the track's blue base) mirrored across the cut into a whole, long dome, its red panels
 * recoloured orange and drawn see-through (World.dome_m: drawn last by the game, iceplanet.c); a doorway in the end
 * facing the portal; a blue base ring, a blue top with a satellite panel; two tables with Ice Planet computers inside,
 * Ice Planet people, the freeze pistol on the floor */
static void dome_orange(u8 *px, int n) {
    for (int i = 0; i < n; i++, px += 4) {
        f32 r = px[0], g = px[1];
        f32 v = MAX(r, g); /* (the panels are red: their brightness) */
        px[0] = (u8)MIN(255.0f, 70.0f + v * 0.85f);
        px[1] = (u8)MIN(255.0f, 22.0f + v * 0.5f);
        px[2] = (u8)(v * 0.08f);
    }
}
/* model point -> mesh space (the dome's floor centre at 0; x along fw = towards the door) */
static Vec3 dome_pt(Vec3 fw, Vec3 sd, f32 x, f32 y, f32 z, int mirror) {
    if (x < DM_CUT + 1.8f) x = DM_CUT; /* (the cut's vertices lie a little either side of it: on it, so the halves meet) */
    if (mirror) x = 2.0f * DM_CUT - x;
    f32 lx = (x - DM_CUT) * DM_S, ly = (y - DM_Y0) * DM_S, lz = z * DM_S;
    return v3_add(v3_scale(fw, lx), v3_add(v3(0, ly, 0), v3_scale(sd, lz)));
}
static int hull_xz(Vec3 *p, int n) { /* dedupe + sort round the centroid (the dome's outlines are convex) */
    int m = 0;
    for (int i = 0; i < n; i++) {
        int dup = 0;
        for (int k = 0; k < m && !dup; k++) dup = fabsf(p[k].x - p[i].x) + fabsf(p[k].z - p[i].z) < 0.5f;
        if (!dup) p[m++] = p[i];
    }
    f32 cx = 0, cz = 0;
    for (int i = 0; i < m; i++) cx += p[i].x, cz += p[i].z;
    cx /= (f32)MAX(m, 1), cz /= (f32)MAX(m, 1);
    for (int i = 1; i < m; i++)
        for (int k = i; k > 0 && atan2f(p[k].z - cz, p[k].x - cx) < atan2f(p[k - 1].z - cz, p[k - 1].x - cx); k--) {
            Vec3 t = p[k]; p[k] = p[k - 1]; p[k - 1] = t;
        }
    return m;
}
/* round 57: LEGO Racers' satellite dish on a post top p (world), scale s - an instance the game turns (World.dish_*) */
static void ip_dish(Vec3 p, f32 s) {
    Model *m = model_load(g_a, g_root, "gamedata/racec1r3/dish 16.brm");
    if (!m || g_w->ndish >= 4) return;
    Vec3 q = v3(p.x, p.y - m->h->bmin[1] * s, p.z); /* (its lowest point on the post) */
    Mat4 xf = {{s, 0, 0, 0, 0, s, 0, 0, 0, 0, s, 0, q.x, q.y, q.z, 1}};
    if (!add_inst(m, xf, q, 9.0f * s)) return;
    g_w->dish_inst[g_w->ndish] = g_w->ninst - 1;
    g_w->dish_s[g_w->ndish] = s;
    g_w->dish_c[g_w->ndish] = v3((m->h->bmin[0] + m->h->bmax[0]) * 0.5f * s, 0, (m->h->bmin[2] + m->h->bmax[2]) * 0.5f * s);
    g_w->dish_p[g_w->ndish++] = q;
}
static void ip_dome(Vec3 P) {
    f32 gy = ip_h(DM_X, DM_Z, NULL);
    Vec3 C = v3(P.x + DM_X, P.y + gy, P.z + DM_Z);
    Vec3 fw = dome_fw(), sd = v3(-fw.z, 0, fw.x); /* (the door: +fw; the portal: +sd) */
    Model *gm = model_load(g_a, g_root, "gamedata/racec1r3/glass01.brm");
    if (!gm) return;
    const BrmVert *V = gm->verts;
    f32 ps = 1.0f / (f32)(1 << gm->h->pos_frac), us = 1.0f / (f32)(1 << gm->h->uv_frac);
    int nt = (int)gm->h->nidx / 3;
    Vec3 foot[48], top[48];
    int nfoot = 0, ntop = 0;
    f32 height = 0;
    MeshBuilder mb;
    if (mb_begin(&mb, g_a, DM_HL + 6.0f)) { /* the shell: see-through orange panels */
        mb.alpha_rgb = 1;
        mb_texture(&mb, texcache_get_mapped("gamedata/racec1r3/iporan.brt", dome_orange));
        for (int mi = 0; mi < 2; mi++)
            for (int t = 0; t < nt; t++) {
                const BrmVert *v[3] = {&V[gm->idx[t * 3]], &V[gm->idx[t * 3 + 1]], &V[gm->idx[t * 3 + 2]]};
                int endw = 1;
                for (int k = 0; k < 3; k++) endw &= v[k]->pos[0] * ps > 10.5f && v[k]->pos[1] * ps < 1.0f;
                if (endw) continue; /* (the end walls: built below with the doorways - round 55b: a door at each end) */
                Vec3 p[4];
                f32 uv[8];
                u32 c[4];
                for (int k = 0; k < 4; k++) {
                    const BrmVert *q = v[k < 3 ? k : 2];
                    f32 x = q->pos[0] * ps, y = q->pos[1] * ps, z = q->pos[2] * ps;
                    p[k] = dome_pt(fw, sd, x, y, z, mi);
                    uv[k * 2] = q->uv[0] * us, uv[k * 2 + 1] = q->uv[1] * us;
                    u32 l = (q->rgba[0] + 255u) / 2u; /* (its baked shading, softened) */
                    c[k] = 0xA8000000u | l << 16 | l << 8 | l;
                    if (k < 3 && y < DM_Y0 + 0.5f && nfoot < 48) foot[nfoot++] = p[k];
                    if (k < 3 && y > -DM_Y0 - 0.5f && ntop < 48) top[ntop++] = p[k];
                    height = MAX(height, p[k].y);
                }
                mb_quad4(&mb, p, uv, c);
                Vec3 q4[4] = {p[0], p[2], p[1], p[1]};
                f32 u2[8] = {uv[0], uv[1], uv[4], uv[5], uv[2], uv[3], uv[2], uv[3]};
                mb_quad4(&mb, q4, u2, c); /* (both sides: seen from inside too) */
            }
        /* the end wall with the doorway: left, right and over the door, the texture stretched as on the whole wall */
        {
            f32 hz = 4.5f / DM_S, top_y = 0.25f, dy = DM_Y0 + 12.0f / DM_S; /* (the door: 9 wide, 12 high) */
            f32 zr[3][2] = {{-8.97f, -hz}, {hz, 8.97f}, {-hz, hz}}, yr[3][2] = {{DM_Y0, top_y}, {DM_Y0, top_y}, {dy, top_y}};
            for (int s = 0; s < 6; s++) {
                Vec3 p[4];
                f32 uv[8];
                u32 c[4];
                f32 zz[4] = {zr[s % 3][0], zr[s % 3][0], zr[s % 3][1], zr[s % 3][1]}, yy[4] = {yr[s % 3][0], yr[s % 3][1], yr[s % 3][1], yr[s % 3][0]};
                for (int k = 0; k < 4; k++) {
                    /* (round 55g: exactly on the model's own end corners - x 11.24 / 11.09, top 0.21 / 0.29, floor -11.44 / -11.37
                     * at z -8.97 / +8.97 - before a flat wall at 11.15 left a thin see-through line along the shell's edge) */
                    f32 t = (zz[k] + 8.97f) / 17.94f, ex = 11.24f - 0.15f * t;
                    f32 ey = yy[k] == top_y ? 0.21f + 0.08f * t : yy[k] == DM_Y0 ? DM_Y0 + 0.07f * t : yy[k];
                    p[k] = dome_pt(fw, sd, ex, ey, zz[k], s >= 3);
                    uv[k * 2] = 0.41f - (9.0f - zz[k]) / 18.0f * 0.35f; /* (z +9 -> u 0.41 .. -9 -> 0.06, as the model's) */
                    uv[k * 2 + 1] = 0.03f + (yy[k] - DM_Y0) / (top_y - DM_Y0) * 0.93f;
                    c[k] = 0xA8C8C8C8u;
                }
                mb_quad4(&mb, p, uv, c);
                Vec3 q[4] = {p[0], p[3], p[2], p[1]};
                f32 u2[8] = {uv[0], uv[1], uv[6], uv[7], uv[4], uv[5], uv[2], uv[3]};
                u32 c2[4] = {c[0], c[3], c[2], c[1]};
                mb_quad4(&mb, q, u2, c2);
            }
        }
        g_w->dome_m = mb_finish(&mb, "ice planet dome");
        g_w->dome_c = C;
        g_w->dome_r = DM_HL;
    }
    nfoot = hull_xz(foot, nfoot);
    ntop = hull_xz(top, ntop);
    f32 dhw = 4.5f; /* the doorway's half width */
    for (int k = 0; k < nfoot; k++) { /* the walls' collision (the door edge in two pieces) */
        Vec3 a = foot[k], b = foot[(k + 1) % nfoot];
        Vec3 wa = v3_add(C, v3(a.x, -0.5f, a.z)), wb = v3_add(C, v3(b.x, -0.5f, b.z));
        Vec3 up = v3(0, 20.0f, 0);
        f32 fa = v3_dot(a, fw), fb = v3_dot(b, fw);
        if ((fa > DM_HL - 2.0f && fb > DM_HL - 2.0f) || (fa < -DM_HL + 2.0f && fb < -DM_HL + 2.0f)) { /* (a door at each end) */
            Vec3 m = v3_scale(v3_add(wa, wb), 0.5f), e = v3_norm(v3_sub(wb, wa));
            Vec3 m0 = v3_sub(m, v3_scale(e, dhw)), m1 = v3_add(m, v3_scale(e, dhw));
            cquad(wa, v3_add(wa, up), v3_add(m0, up), m0, S_WALL);
            cquad(m1, v3_add(m1, up), v3_add(wb, up), wb, S_WALL);
            continue;
        }
        cquad(wa, v3_add(wa, up), v3_add(wb, up), wb, S_WALL);
    }
    if (mb_begin(&mb, g_a, 260.0f)) { /* the opaque parts: base ring, the top, the satellite, tables, computers */
        const u32 BL = 0x0055BF, DB = 0x0A3463, WH = 0xF4F4F4, GR = 0xA0A5A9, OR = 0xFE8A18;
        for (int k = 0; k < nfoot; k++) { /* the base ring (not across the doorway) */
            Vec3 a = foot[k], b = foot[(k + 1) % nfoot];
            Vec3 e = v3_norm(v3_sub(b, a)), o = v3(e.z, 0, -e.x);
            if (v3_dot(o, a) < 0) o = v3_scale(o, -1.0f);
            f32 fa = v3_dot(a, fw), fb = v3_dot(b, fw);
            int dr = (fa > DM_HL - 2.0f && fb > DM_HL - 2.0f) || (fa < -DM_HL + 2.0f && fb < -DM_HL + 2.0f);
            for (int s = 0; s < (dr ? 2 : 1); s++) {
                Vec3 a0 = a, b0 = b;
                if (dr) {
                    Vec3 m = v3_scale(v3_add(a, b), 0.5f);
                    if (s == 0) b0 = v3_sub(m, v3_scale(e, dhw));
                    else a0 = v3_add(m, v3_scale(e, dhw));
                }
                Vec3 i0 = v3_sub(a0, v3_scale(o, 0.8f)), i1 = v3_sub(b0, v3_scale(o, 0.8f));
                Vec3 o0 = v3_add(a0, v3_scale(o, 1.4f)), o1 = v3_add(b0, v3_scale(o, 1.4f));
                Vec3 h = v3(0, 1.6f, 0), lo = v3(0, -0.8f, 0);
                oquad(&mb, v3_add(i0, h), v3_add(o0, h), v3_add(o1, h), v3_add(i1, h), v3(0, 1, 0), BL);
                oquad(&mb, v3_add(o0, h), v3_add(o0, lo), v3_add(o1, lo), v3_add(o1, h), o, DB);
                oquad(&mb, v3_add(i0, h), v3_add(i0, lo), v3_add(i1, lo), v3_add(i1, h), v3_scale(o, -1.0f), DB);
            }
        }
        /* the top: a blue lid over the opening (LEGO Racers' half had none) */
        f32 ty = height;
        for (int k = 0; k < ntop; k++) {
            Vec3 a = top[k], b = top[(k + 1) % ntop];
            Vec3 a1 = v3(a.x, ty + 1.2f, a.z), b1 = v3(b.x, ty + 1.2f, b.z), a0 = v3(a.x, ty - 0.2f, a.z), b0 = v3(b.x, ty - 0.2f, b.z);
            Vec3 o = v3_norm(v3(a.x + b.x, 0, a.z + b.z));
            oquad(&mb, a1, v3(0, ty + 1.2f, 0), v3(0, ty + 1.2f, 0), b1, v3(0, 1, 0), BL);
            oquad(&mb, a0, a1, b1, b0, o, DB);
            oquad(&mb, a0, b0, v3(0, ty - 0.2f, 0), v3(0, ty - 0.2f, 0), v3(0, -1, 0), DB);
        }
        /* round 57: LEGO Racers' satellite dish (racec1r3/dish 16) turns round on top - a black plate and a grey post here, the
         * dish itself is an instance (ip_dish) the game turns */
        mb_box(&mb, v3(-3.0f, ty + 1.2f, -3.0f), v3(3.0f, ty + 1.8f, 3.0f), 0x1b1b1b);
        mb_box(&mb, v3(-0.6f, ty + 1.8f, -0.6f), v3(0.6f, ty + 4.2f, 0.6f), GR);
        f32 dish_y = ty + 4.2f;
        mb_texture(&mb, 0);
        { /* round 57: the weapons' patch of grey ground (fw -17..-44, sd -14..-26: three places along it) */
            Vec3 q[4], e = v3(0, 0.1f, 0);
            f32 f0 = -17.0f, f1 = -44.0f, s0 = -14.0f, s1 = -26.0f;
            for (int b = 0; b < 2; b++) { /* a dark rim, then the grey inside */
                f32 in = b ? 0.8f : 0.0f;
                q[0] = v3_add(v3_add(v3_scale(fw, f0 - in), v3_scale(sd, s0 - in)), v3_scale(e, 1.0f + b));
                q[1] = v3_add(v3_add(v3_scale(fw, f0 - in), v3_scale(sd, s1 + in)), v3_scale(e, 1.0f + b));
                q[2] = v3_add(v3_add(v3_scale(fw, f1 + in), v3_scale(sd, s1 + in)), v3_scale(e, 1.0f + b));
                q[3] = v3_add(v3_add(v3_scale(fw, f1 + in), v3_scale(sd, s0 - in)), v3_scale(e, 1.0f + b));
                oquad(&mb, q[0], q[1], q[2], q[3], v3(0, 1, 0), b ? 0x6A6C70 : 0x2E3034);
            }
            for (int k = 0; k < 3; k++) { /* a darker round-ish spot under each weapon */
                Vec3 c0 = v3_add(v3_scale(fw, -22.0f - k * 9.0f), v3_scale(sd, -20.0f));
                Vec3 r[4] = {v3_add(c0, v3_add(v3_scale(fw, 2.2f), v3(0, 0.24f, 0))), v3_add(c0, v3_add(v3_scale(sd, -2.2f), v3(0, 0.24f, 0))),
                             v3_add(c0, v3_add(v3_scale(fw, -2.2f), v3(0, 0.24f, 0))), v3_add(c0, v3_add(v3_scale(sd, 2.2f), v3(0, 0.24f, 0)))};
                oquad(&mb, r[0], r[1], r[2], r[3], v3(0, 1, 0), 0x4A4C50);
            }
        }
        /* two tables, left and right of the way in, their computers facing the middle */
        for (int t = 0; t < 2; t++) {
            f32 sg = t ? 1.0f : -1.0f;
            Vec3 tc = v3_add(v3_scale(sd, sg * 16.0f), v3_scale(fw, -6.0f)); /* (the table's centre, mesh space) */
            f32 hl = 6.5f, hw = 2.0f, ty = 2.6f;
            Vec3 ax = fw, az = v3_scale(sd, sg); /* along the table / away from the middle */
            Vec3 cr[4];
            for (int c = 0; c < 4; c++) cr[c] = v3_add(tc, v3_add(v3_scale(ax, (c & 1) ? hl : -hl), v3_scale(az, (c & 2) ? hw : -hw)));
            f32 x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
            for (int c = 0; c < 4; c++) x0 = MIN(x0, cr[c].x), x1 = MAX(x1, cr[c].x), z0 = MIN(z0, cr[c].z), z1 = MAX(z1, cr[c].z);
            Vec3 top[4] = {v3_add(cr[0], v3(0, ty, 0)), v3_add(cr[1], v3(0, ty, 0)), v3_add(cr[3], v3(0, ty, 0)), v3_add(cr[2], v3(0, ty, 0))};
            Vec3 tb[4];
            for (int e = 0; e < 4; e++) tb[e] = v3_add(top[e], v3(0, -0.35f, 0));
            oquad(&mb, top[0], top[1], top[2], top[3], v3(0, 1, 0), WH);
            for (int e = 0; e < 4; e++) oquad(&mb, top[e], tb[e], tb[(e + 1) & 3], top[(e + 1) & 3], v3_sub(v3_scale(v3_add(top[e], top[(e + 1) & 3]), 0.5f), v3_add(tc, v3(0, ty, 0))), e & 1 ? OR : BL);
            for (int c = 0; c < 4; c++) {
                Vec3 lc = v3_add(tc, v3_add(v3_scale(ax, (c & 1) ? hl - 0.8f : -hl + 0.8f), v3_scale(az, (c & 2) ? hw - 0.6f : -hw + 0.6f)));
                mb_box(&mb, v3(lc.x - 0.3f, 0, lc.z - 0.3f), v3(lc.x + 0.3f, ty - 0.35f, lc.z + 0.3f), DB);
            }
            cbox(v3_add(C, v3(x0 + 0.8f, 0, z0 + 0.8f)), v3_add(C, v3(x1 - 0.8f, ty, z1 - 0.8f)));
            /* the computers: built facing -z, then turned so they face the middle (-az) */
            for (int k = 0; k < 3; k++) {
                int v0 = mb.nv;
                ip_computer(&mb, v3(0, ty, 0), k + t * 2);
                Vec3 cp = v3_add(tc, v3_scale(ax, (k - 1) * 4.2f));
                f32 s = 1.0f / mb.scale;
                for (int vi = v0; vi < mb.nv; vi++) { /* local (x, z) -> x along ax, +z along az */
                    f32 lx = mb.v[vi].pos[0] * s, lz = mb.v[vi].pos[2] * s;
                    f32 wx = cp.x + ax.x * lx + az.x * lz, wz = cp.z + ax.z * lx + az.z * lz;
                    mb.v[vi].pos[0] = (s16)(wx * mb.scale);
                    mb.v[vi].pos[2] = (s16)(wz * mb.scale);
                }
            }
            /* 21-12: LR's computer brick (SVv0003) on the floor at the table's far end, facing the middle */
            bpl_prop("SVv0003", "white", v3_add(C, v3_add(tc, v3_scale(ax, hl + 2.6f))), v3_scale(az, -1.0f), 1.5f, 1);
            /* Ice Planet people at the computers (group 19, peaceful) */
            Vec3 pp = v3_add(C, v3_add(tc, v3_scale(az, -hw - 1.6f)));
            add_post(v3_add(pp, v3_scale(ax, -4.2f)), az.x, az.z, POST_CUSTOMER, 19, 0);
            if (t == 0) add_post(v3_add(pp, v3_scale(ax, 4.2f)), az.x, az.z, POST_CUSTOMER, 19, 0);
        }
        { /* the music player (round 55: inside, at the back, facing the door): a white table, on it a computer-style
           * player - white body, grey sloped top, two speakers in yellow frames, an equalizer, blue strips */
            const u32 YE = 0xF2CD37, BK = 0x1b1b1b, GN = 0x5ac83c;
            Vec3 mc = v3_add(v3_scale(sd, -(DM_HW - 15.0f)), v3_scale(fw, 12.0f)); /* (round 55b: by the side wall - a door at the back now) */
            f32 yaw = atan2f(-sd.x, -sd.z), cs = cosf(yaw), sn = sinf(yaw); /* (local -z = towards the middle) */
            int v0 = mb.nv;
            f32 hl = 4.2f, hw = 2.4f, ty = 2.6f;
            mb_box(&mb, v3(-hl, ty - 0.35f, -hw), v3(hl, ty, hw), WH);                 /* the table: white top ... */
            mb_box(&mb, v3(-hl - 0.05f, ty - 0.45f, -hw - 0.05f), v3(hl + 0.05f, ty - 0.3f, hw + 0.05f), OR); /* ... orange edge */
            for (int c = 0; c < 4; c++)
                mb_box(&mb, v3((c & 1 ? hl - 0.9f : -hl + 0.6f), 0, (c & 2 ? hw - 0.9f : -hw + 0.6f)), v3((c & 1 ? hl - 0.6f : -hl + 0.9f), ty - 0.45f, (c & 2 ? hw - 0.6f : -hw + 0.9f)), DB);
            mb_box(&mb, v3(-2.6f, ty, -1.0f), v3(2.6f, ty + 2.1f, 1.0f), WH);       /* the player's body */
            mb_box(&mb, v3(-2.6f, ty + 2.1f, -0.2f), v3(2.6f, ty + 2.9f, 1.0f), GR); /* its sloped-looking top (a step) */
            mb_box(&mb, v3(-2.5f, ty + 2.1f, -0.9f), v3(2.5f, ty + 2.3f, -0.2f), GR);
            mb_box(&mb, v3(-2.3f, ty + 2.15f, -0.85f), v3(2.3f, ty + 2.35f, -0.3f), BK);
            for (int k = 0; k < 6; k++) mb_box(&mb, v3(-2.0f + k * 0.7f, ty + 2.36f, -0.75f), v3(-1.6f + k * 0.7f, ty + 2.42f, -0.4f), k % 3 == 1 ? YE : BL);
            for (int k = -1; k <= 1; k += 2) { /* the speakers: yellow frames, black cones, blue centres (they pulse: spaceship.c) */
                f32 x = k * 1.15f;
                mb_box(&mb, v3(x - 0.95f, ty + 0.15f, -1.1f), v3(x + 0.95f, ty + 1.95f, -0.98f), YE);
                mb_box(&mb, v3(x - 0.75f, ty + 0.35f, -1.18f), v3(x + 0.75f, ty + 1.75f, -1.06f), BK);
                mb_box(&mb, v3(x - 0.25f, ty + 0.8f, -1.26f), v3(x + 0.25f, ty + 1.3f, -1.14f), BL);
            }
            mb_box(&mb, v3(-0.17f, ty + 0.2f, -1.12f), v3(0.17f, ty + 1.9f, -0.98f), BK); /* the equalizer between them */
            for (int k = 0; k < 4; k++) mb_box(&mb, v3(-0.12f, ty + 0.35f + k * 0.38f, -1.18f), v3(0.12f, ty + 0.6f + k * 0.38f, -1.1f), k < 3 ? GN : OR);
            mb_box(&mb, v3(-2.6f, ty + 0.0f, -1.12f), v3(2.6f, ty + 0.12f, -0.98f), BL);
            mb_box(&mb, v3(-0.15f, ty + 2.9f, 0.4f), v3(0.15f, ty + 3.6f, 0.7f), GR);    /* a monitor on top, behind */
            mb_box(&mb, v3(-1.6f, ty + 3.6f, 0.35f), v3(1.6f, ty + 5.6f, 0.8f), WH);
            mb_box(&mb, v3(-1.35f, ty + 3.85f, 0.3f), v3(1.35f, ty + 5.35f, 0.36f), BL);
            for (int k = 0; k < 7; k++) { /* (music bars on it) */
                f32 hh = 0.3f + 0.15f * (f32)((k * 5) % 7);
                mb_box(&mb, v3(-1.15f + k * 0.33f, ty + 4.0f, 0.26f), v3(-0.95f + k * 0.33f, ty + 4.0f + hh, 0.31f), k & 1 ? YE : WH);
            }
            f32 sc = 1.0f / mb.scale;
            for (int vi = v0; vi < mb.nv; vi++) { /* local -> the dome's mesh space */
                f32 lx = mb.v[vi].pos[0] * sc, lz = mb.v[vi].pos[2] * sc;
                mb.v[vi].pos[0] = (s16)((mc.x + lx * cs + lz * sn) * mb.scale);
                mb.v[vi].pos[2] = (s16)((mc.z - lx * sn + lz * cs) * mb.scale);
            }
            Vec3 wc = v3_add(C, mc);
            f32 rr = hl + 0.2f;
            cbox(v3(wc.x - rr, wc.y, wc.z - rr), v3(wc.x + rr, wc.y + ty + 3.0f, wc.z + rr)); /* (a square round it: a little wider than the table) */
            g_w->music_at = v3(wc.x, wc.y + ty + 1.05f, wc.z);
            g_w->music_yaw = yaw;
        }
        { /* round 55h: a table by the other side wall (opposite the music player) with a cluster of orange crystals
           * (the old ice crystals' model, in the dome's orange) - they glow (game: iceplanet_draw_dome) */
            Vec3 mc = v3_add(v3_scale(sd, DM_HW - 15.0f), v3_scale(fw, 12.0f));
            f32 yaw = atan2f(sd.x, sd.z), cs = cosf(yaw), sn = sinf(yaw);
            int v0 = mb.nv;
            f32 hl = 4.2f, hw = 2.4f, ty = 2.6f;
            mb_box(&mb, v3(-hl, ty - 0.35f, -hw), v3(hl, ty, hw), WH);
            mb_box(&mb, v3(-hl - 0.05f, ty - 0.45f, -hw - 0.05f), v3(hl + 0.05f, ty - 0.3f, hw + 0.05f), OR);
            for (int c = 0; c < 4; c++)
                mb_box(&mb, v3((c & 1 ? hl - 0.9f : -hl + 0.6f), 0, (c & 2 ? hw - 0.9f : -hw + 0.6f)), v3((c & 1 ? hl - 0.6f : -hl + 0.9f), ty - 0.45f, (c & 2 ? hw - 0.6f : -hw + 0.9f)), DB);
            const u32 CO = 0xFF8A1A;
            int vc0 = mb.nv;
            ice_crystal(&mb, v3(0, ty + 0.9f, 0), 3.4f, 0.75f, 0.35f, 0.3f, CO);
            ice_crystal(&mb, v3(1.1f, ty + 0.9f, 0.4f), 2.2f, 0.5f, 0.6f, 1.6f, ip_mix(CO, 0xFFD080, 0.35f));
            ice_crystal(&mb, v3(-0.9f, ty + 0.9f, -0.6f), 1.7f, 0.42f, -0.5f, 2.9f, ip_mix(CO, 0xFF5A00, 0.3f));
            ice_crystal(&mb, v3(-2.4f, ty + 0.9f, 0.7f), 1.9f, 0.45f, 0.4f, 4.1f, CO);
            ice_crystal(&mb, v3(2.7f, ty + 0.9f, -0.5f), 1.4f, 0.35f, -0.3f, 5.0f, ip_mix(CO, 0xFFD080, 0.2f));
            for (int vi = vc0; vi < mb.nv; vi++) { /* glowing: no shade - deep orange on the dim faces, light orange on the bright */
                f32 l = (mb.v[vi].rgba[0] + mb.v[vi].rgba[1] + mb.v[vi].rgba[2]) / (3.0f * 255.0f);
                u32 c = ip_mix(0xFF9A30, 0xFFE2A0, CLAMP((l - 0.3f) / 0.6f, 0.0f, 1.0f)); /* (light: the planet's blue night tint darkens them) */
                mb.v[vi].rgba[0] = (u8)(c >> 16), mb.v[vi].rgba[1] = (u8)(c >> 8), mb.v[vi].rgba[2] = (u8)c;
            }
            f32 sc = 1.0f / mb.scale;
            for (int vi = v0; vi < mb.nv; vi++) { /* local -> the dome's mesh space */
                f32 lx = mb.v[vi].pos[0] * sc, lz = mb.v[vi].pos[2] * sc;
                mb.v[vi].pos[0] = (s16)((mc.x + lx * cs + lz * sn) * mb.scale);
                mb.v[vi].pos[2] = (s16)((mc.z - lx * sn + lz * cs) * mb.scale);
            }
            Vec3 wc = v3_add(C, mc);
            f32 rr = hl + 0.2f;
            cbox(v3(wc.x - rr, wc.y, wc.z - rr), v3(wc.x + rr, wc.y + ty + 3.0f, wc.z + rr));
            g_w->dome_glow = v3(wc.x, wc.y + ty + 2.0f, wc.z);
        }
        add_post(v3_add(C, v3_add(v3_scale(fw, DM_HL - 8.0f), v3_scale(sd, 6.0f))), fw.x, fw.z, POST_CUSTOMER, 19, 0); /* one by the door, looking out */
        add_post(v3_add(C, v3_add(v3_scale(fw, 30.0f), v3_scale(sd, -12.0f))), sd.x, sd.z, POST_ICEMERCH, 19, 0); /* round 58g: sells an Ice Planet soldier */
        post_fixed();
        if (plat_getenv("BRW_SITES")) LOG("ice merchant at %.0f %.0f", C.x + fw.x * 30.0f - sd.x * 12.0f, C.z + fw.z * 30.0f - sd.z * 12.0f);
        { /* round 55b: paved paths - round the dome, through it from door to door and on out to the road's pavements, to the portal */
            Vec3 o = v3(DM_X, gy, DM_Z), dc = v3(DM_X, 0, DM_Z);
            Vec3 ring[48];
            f32 cx0 = 0, cz0 = 0;
            for (int k = 0; k < nfoot; k++) cx0 += foot[k].x / nfoot, cz0 += foot[k].z / nfoot;
            for (int k = 0; k < nfoot; k++) { /* the ring: the footprint pushed out 5 (corner by corner, along the two edges' normals) */
                Vec3 a = foot[(k + nfoot - 1) % nfoot], b = foot[k], cc = foot[(k + 1) % nfoot];
                Vec3 n1 = v3_norm(v3(b.z - a.z, 0, a.x - b.x)), n2 = v3_norm(v3(cc.z - b.z, 0, b.x - cc.x));
                if (n1.x * (b.x - cx0) + n1.z * (b.z - cz0) < 0) n1 = v3_scale(n1, -1.0f);
                if (n2.x * (b.x - cx0) + n2.z * (b.z - cz0) < 0) n2 = v3_scale(n2, -1.0f);
                Vec3 nm = v3_add(n1, n2);
                f32 dd = v3_dot(nm, n1);
                ring[k] = v3_add(v3_add(dc, b), v3_scale(nm, 6.0f / MAX(dd, 0.3f)));
            }
            for (int k = 0; k < nfoot; k++) ip_path(&mb, P, o, ring[k], ring[(k + 1) % nfoot], 3.0f, 1);
            for (int e = -1; e <= 1; e += 2) { /* through the doors and out to the road */
                Vec3 st = v3_add(dc, v3_scale(fw, (f32)e * -3.0f)), en = st; /* (round 55h: from past the middle - there was a gap) */
                for (f32 t = 3.0f; t < 400.0f; t += 1.0f) {
                    en = v3_add(dc, v3_scale(fw, (f32)e * t));
                    if (t > DM_HL + 12.0f && rd_dist(en.x, en.z) < SW_OUT - 1.5f) break;
                    if (en.x * en.x + en.z * en.z > (IP_R - 10.0f) * (IP_R - 10.0f)) break;
                }
                ip_path(&mb, P, o, e < 0 ? en : st, e < 0 ? st : en, 3.5f, 1);
            }
            Vec3 pt = v3_add(dc, v3_scale(sd, DM_HW + DM_PORTAL - 7.0f)), pr = v3_add(dc, v3_scale(sd, DM_HW + 4.0f));
            ip_path(&mb, P, o, pr, pt, 3.0f, 1); /* to the portal */
        }
        /* round 57: the Ice Planet weapons on a patch of grey ground in the back half, beside the path - the freeze
         * pistol (was on the floor in the middle), the chainsaw, and room for one more (WEAPON_SLOT3: next to come) */
        for (int k = 1; k < 2; k++) { /* round 59: the freeze pistol is in the ice cave now (k 0 left out) */
            static const int kinds[2] = {WSPOT_FREEZE, WSPOT_SAW};
            add_wspot(v3_add(C, v3_add(v3_add(v3_scale(fw, -22.0f - k * 9.0f), v3_scale(sd, -20.0f)), v3(0, 0.9f, 0))), kinds[k]);
        }
        Model *m = mb_finish(&mb, "ice planet dome base");
        if (m) add_inst(m, m4_translate(C), v3_add(C, v3(0, 20, 0)), 300.0f); /* (round 55h: the paths reach out to the road - with DM_HL + 10 they were culled and blinked) */
        ip_dish(v3_add(C, v3(0, dish_y, 0)), 0.85f);
    }
    /* round 57: two more dishes outside, each on a white box, and two glowing orange antennas */
    for (int k = 0; k < 2; k++) {
        Vec3 l = v3_add(v3_scale(fw, -(DM_HL + 16.0f)), v3_scale(sd, k ? 24.0f : -24.0f));
        f32 lx = DM_X + l.x, lz = DM_Z + l.z;
        Vec3 b = v3(P.x + lx, P.y + ip_h(lx, lz, NULL), P.z + lz);
        if (mb_begin(&mb, g_a, 12.0f)) {
            mb_box(&mb, v3(-2.6f, -1.0f, -2.6f), v3(2.6f, 3.6f, 2.6f), 0xF4F4F4); /* the white box */
            mb_box(&mb, v3(-2.8f, 3.6f, -2.8f), v3(2.8f, 4.0f, 2.8f), 0x0055BF);
            mb_box(&mb, v3(-0.45f, 4.0f, -0.45f), v3(0.45f, 5.8f, 0.45f), 0xA0A5A9); /* the post */
            Model *bm = mb_finish(&mb, "dish box");
            if (bm) add_inst(bm, m4_translate(b), v3_add(b, v3(0, 3, 0)), 8.0f);
        }
        cbox(v3_add(b, v3(-2.6f, -1.0f, -2.6f)), v3_add(b, v3(2.6f, 4.0f, 2.6f)));
        ip_dish(v3_add(b, v3(0, 5.8f, 0)), 0.6f);
    }
    for (int k = 0; k < 2; k++) {
        Vec3 l = v3_add(v3_scale(fw, DM_HL + 16.0f), v3_scale(sd, k ? 26.0f : -26.0f));
        f32 lx = DM_X + l.x, lz = DM_Z + l.z;
        Vec3 b = v3(P.x + lx, P.y + ip_h(lx, lz, NULL), P.z + lz);
        const f32 AH = 18.0f;
        if (mb_begin(&mb, g_a, AH + 2.0f)) {
            mb_box(&mb, v3(-1.4f, -0.8f, -1.4f), v3(1.4f, 0.9f, 1.4f), 0x0A3463); /* a dark blue foot */
            mb_box(&mb, v3(-0.22f, 0.9f, -0.22f), v3(0.22f, AH, 0.22f), 0xFF9A30); /* the thin orange rod (it glows: iceplanet.c) */
            mb_box(&mb, v3(-0.4f, AH, -0.4f), v3(0.4f, AH + 0.8f, 0.4f), 0xFFE0A0);
            Model *am = mb_finish(&mb, "ice antenna");
            if (am) add_inst(am, m4_translate(b), v3_add(b, v3(0, AH * 0.5f, 0)), AH);
        }
        cbox(v3_add(b, v3(-1.4f, -0.8f, -1.4f)), v3_add(b, v3(1.4f, 0.9f, 1.4f)));
        cbox(v3_add(b, v3(-0.3f, 0.9f, -0.3f)), v3_add(b, v3(0.3f, AH, 0.3f)));
        if (g_w->nant < 4) g_w->ant_tip[g_w->nant++] = v3_add(b, v3(0, AH + 0.4f, 0));
    }
}

/* ice crystal clusters scattered over the planet (not on the road, the mountain, the hill or near the places) */
__attribute__((unused)) static void ip_scatter(Vec3 P) { /* (round 55g: not used - the player removed them) */
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, IP_R)) return;
    u32 r = 4242u;
    int n = 0;
    for (int tries = 0; tries < 500 && n < 26; tries++) {
        r = r * 1664525u + 1013904223u;
        f32 a = (f32)(r >> 8) / 16777216.0f * 6.2831853f;
        r = r * 1664525u + 1013904223u;
        f32 d = 40.0f + (f32)(r >> 8) / 16777216.0f * (IP_R - 60.0f);
        f32 x = cosf(a) * d, z = sinf(a) * d;
        if (rd_dist(x, z) < RD_W + 6.0f || mt_h(x, z) > 2.0f || hl_h(x, z) > 0.5f) continue;
        Vec3 wp = v3_add(P, v3(x, 0, z));
        if (v3_len(v3_sub(wp, g_w->portal_p[1])) < 30.0f || v3_len(v3_sub(wp, g_w->ship_home)) < 26.0f || v3_len(v3_sub(wp, g_w->music_at)) < 14.0f) continue;
        f32 qx = x - g_cv_mouth.x, qz = z - g_cv_mouth.z;
        if (qx * g_cv_dir.x + qz * g_cv_dir.z > -5.0f && qx * qx + qz * qz < 75.0f * 75.0f) continue; /* (keep the gully clear) */
        f32 y = ip_h(x, z, NULL);
        int big = (r >> 4) % 3 == 0;
        u32 col = (r >> 9) % 4 == 0 ? 0xC8B8FF : (r >> 9) % 4 == 1 ? 0xD8F4FF : 0x9FDCFF;
        ice_crystal(&mb, v3(x, y, z), big ? 9.0f : 5.0f, big ? 1.6f : 1.0f, 0.8f, a, col);
        ice_crystal(&mb, v3(x + 1.8f, y, z + 0.6f), big ? 5.5f : 3.0f, big ? 1.0f : 0.6f, 1.4f, a + 1.3f, 0xD8F4FF);
        ice_crystal(&mb, v3(x - 1.2f, y, z - 1.5f), big ? 4.0f : 2.2f, big ? 0.8f : 0.5f, -1.2f, a + 2.6f, 0xB0E4FF);
        cbox(v3_add(P, v3(x - 1.3f, y, z - 1.3f)), v3_add(P, v3(x + 1.3f, y + (big ? 8.0f : 4.0f), z + 1.3f)));
        n++;
    }
    Model *m = mb_finish(&mb, "ice planet crystals");
    if (m) add_inst(m, m4_translate(P), v3_add(P, v3(0, 5, 0)), IP_R);
}

/* round 59: the Blacktron base on the Ice Planet, at the player's spot ~(-1319, -367) between the ring road's
 * pavement and the planet's edge - in the style of LEGO 6988 Alpha Centauri: a grey moon base plate with craters (studs
 * round its edge) and two big see-through neon yellow-green shields (LEGO 2408p01: a flat top, a curve, a long panel
 * down) with the Blacktron logo (black octagon, white rim, green B), a black gate between them (new Blacktron walk out of
 * it: raids.c), two neon green antennas, a chest and a power-up, Blacktron guards (posts group 20).
 * Local frame: x along the plate, z = front (towards the planet's middle and the road), y up. */
#define BT_HX 36.0f   /* half size of the plate (along / across) */
#define BT_HZ 18.0f
#define BT_SH 18.0f   /* the shields: height, half width, where they stand (x) */
#define BT_SW 6.0f
#define BT_SX 11.0f
static const f32 k_bt_prof[7][2] = {{-6.0f, 0}, {0.0f, 0}, {1.6f, -0.6f}, {2.6f, -1.9f}, {3.1f, -3.4f}, {5.4f, -BT_SH + 0.2f}, {5.9f, -BT_SH}};
static Vec3 bt_prof(int i, f32 x) { return v3(x, 0.6f + BT_SH + k_bt_prof[i][1], k_bt_prof[i][0]); } /* (z, y-from-top) -> local */
/* a quad seen from both sides (the logo on a see-through panel) */
static void bt_quad2(MeshBuilder *mb, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 n, u32 rgb) {
    oquad(mb, a, b, c, d, n, rgb);
    oquad(mb, a, b, c, d, v3_scale(n, -1.0f), rgb);
}
static void bt_logo(MeshBuilder *mb, Vec3 c, Vec3 u, Vec3 v, Vec3 n) {
    Vec3 o1 = v3_add(c, v3_scale(n, 0.06f)), o2 = v3_add(c, v3_scale(n, 0.12f));
    for (int k = 0; k < 8; k++) { /* the octagon: white rim, black inside */
        f32 a0 = 0.3927f + 0.7854f * k, a1 = a0 + 0.7854f;
        Vec3 e0 = v3_add(v3_scale(u, cosf(a0)), v3_scale(v, sinf(a0))), e1 = v3_add(v3_scale(u, cosf(a1)), v3_scale(v, sinf(a1)));
        bt_quad2(mb, v3_add(o1, v3_scale(e0, 3.4f)), v3_add(o1, v3_scale(e0, 3.95f)), v3_add(o1, v3_scale(e1, 3.95f)), v3_add(o1, v3_scale(e1, 3.4f)), n, 0xF4F4F4);
        bt_quad2(mb, o1, v3_add(o1, v3_scale(e0, 3.4f)), v3_add(o1, v3_scale(e1, 3.4f)), o1, n, 0x141416);
    }
    static const char *B[7] = {"11110", "11011", "11011", "11110", "11011", "11011", "11110"}; /* the B, row by row (top first) */
    const f32 cw = 0.66f, ch = 0.62f;
    for (int r = 0; r < 7; r++)
        for (int x0 = 0; x0 < 5;) {
            if (B[r][x0] != '1') { x0++; continue; }
            int x1 = x0;
            while (x1 < 5 && B[r][x1] == '1') x1++;
            f32 ua = (x0 - 2.5f) * cw + (3 - r) * 0.12f, ub = (x1 - 2.5f) * cw + (3 - r) * 0.12f, va = (3.5f - r) * ch, vb = va - ch;
            Vec3 p0 = v3_add(o2, v3_add(v3_scale(u, ua), v3_scale(v, vb))), p1 = v3_add(o2, v3_add(v3_scale(u, ub), v3_scale(v, vb)));
            Vec3 p2 = v3_add(o2, v3_add(v3_scale(u, ub + 0.12f), v3_scale(v, va))), p3 = v3_add(o2, v3_add(v3_scale(u, ua + 0.12f), v3_scale(v, va)));
            bt_quad2(mb, p0, p1, p2, p3, n, 0x35D043);
            x0 = x1;
        }
}
static void ip_btbase(Vec3 P) {
    const f32 ux0 = -1319.0f - P.x, uz0 = -367.0f - P.z, ul = sqrtf(ux0 * ux0 + uz0 * uz0);
    const Vec3 out = v3(ux0 / ul, 0, uz0 / ul), f = v3_scale(out, -1.0f), sx = v3(f.z, 0, -f.x); /* (front = towards the middle) */
    f32 cr = ul; /* between the road's pavement (+6) and the edge (R - 8): the middle of the gap */
    {
        f32 s_in = 150.0f;
        while (s_in < IP_R && rd_dist(out.x * s_in, out.z * s_in) > SW_OUT) s_in += 0.5f; /* (out to the road, */
        while (s_in < IP_R && rd_dist(out.x * s_in, out.z * s_in) < SW_OUT + 6.0f) s_in += 0.5f; /* over it and 6 past its pavement) */
        cr = (s_in + IP_R - 8.0f) * 0.5f;
    }
    f32 lx = out.x * cr, lz = out.z * cr;
    f32 gy = ip_h(lx, lz, NULL);
    for (int a = -2; a <= 2; a++) /* (the plate stands on the highest ground under it) */
        for (int b = -2; b <= 2; b++) {
            f32 x = lx + sx.x * BT_HX * a * 0.5f + f.x * BT_HZ * b * 0.5f, z = lz + sx.z * BT_HX * a * 0.5f + f.z * BT_HZ * b * 0.5f;
            gy = MAX(gy, ip_h(x, z, NULL));
        }
    const f32 TOP = 0.6f;
    Vec3 C = v3(P.x + lx, P.y + gy, P.z + lz);
    Mat4 xf = {{sx.x, 0, sx.z, 0, 0, 1, 0, 0, f.x, 0, f.z, 0, C.x, C.y, C.z, 1}};
    g_w->bt_c = v3_add(C, v3(0, TOP, 0));
    g_w->bt_xf = xf;
    const Mat4 *scx = g_cxf;
    g_cxf = &xf;
    MeshBuilder mb;
    if (mb_begin(&mb, g_a, BT_HX + 8.0f)) {
        /* the plate: grey moon ground, sunk into the snow */
        mb_box(&mb, v3(-BT_HX, -1.6f, -BT_HZ), v3(BT_HX, TOP, BT_HZ), 0x8C9094);
        cquad(v3(-BT_HX, TOP, -BT_HZ), v3(-BT_HX, TOP, BT_HZ), v3(BT_HX, TOP, BT_HZ), v3(BT_HX, TOP, -BT_HZ), S_ROAD);
        for (int e = 0; e < 4; e++) { /* low sloping edges (you walk up onto it) */
            f32 sg = (e & 1) ? 1.0f : -1.0f;
            if (e < 2) cquad(v3(-BT_HX, TOP, sg * BT_HZ), v3(BT_HX, TOP, sg * BT_HZ), v3(BT_HX, -0.4f, sg * (BT_HZ + 1.5f)), v3(-BT_HX, -0.4f, sg * (BT_HZ + 1.5f)), S_ROAD);
            else cquad(v3(sg * BT_HX, TOP, -BT_HZ), v3(sg * BT_HX, TOP, BT_HZ), v3(sg * (BT_HX + 1.5f), -0.4f, BT_HZ), v3(sg * (BT_HX + 1.5f), -0.4f, -BT_HZ), S_ROAD);
        }
        for (f32 x = -BT_HX + 1.0f; x < BT_HX - 0.5f; x += 2.0f) /* studs round the edge, as on the LEGO base plate */
            for (int sg = -1; sg <= 1; sg += 2) mb_box(&mb, v3(x - 0.55f, TOP, sg * (BT_HZ - 1.0f) - 0.55f), v3(x + 0.55f, TOP + 0.4f, sg * (BT_HZ - 1.0f) + 0.55f), 0x8C9094);
        for (f32 z = -BT_HZ + 3.0f; z < BT_HZ - 2.5f; z += 2.0f)
            for (int sg = -1; sg <= 1; sg += 2) mb_box(&mb, v3(sg * (BT_HX - 1.0f) - 0.55f, TOP, z - 0.55f), v3(sg * (BT_HX - 1.0f) + 0.55f, TOP + 0.4f, z + 0.55f), 0x8C9094);
        static const f32 cr3[][3] = {{-28, 9, 4.2f}, {-20, -10, 5.0f}, {-31, -7, 3.0f}, {24, 10, 4.6f}, {29, -8, 3.6f}, {20, -11, 3.0f},
                                     {-7, 13, 2.6f}, {8, 12, 3.2f}, {-21, -1, 1.8f}, {22, -1, 2.0f}, {-27, -13, 1.8f}, {31, 4, 1.6f}};
        for (int c = 0; c < (int)(sizeof cr3 / sizeof *cr3); c++) { /* craters: a light rim, a dark floor */
            f32 r = cr3[c][2];
            Vec3 m = v3(cr3[c][0], TOP + 0.02f, cr3[c][1]);
            for (int k = 0; k < 14; k++) {
                f32 a0 = 6.2831853f * k / 14, a1 = 6.2831853f * (k + 1) / 14;
                Vec3 d0 = v3(cosf(a0), 0, sinf(a0)), d1 = v3(cosf(a1), 0, sinf(a1));
                Vec3 i0 = v3_add(m, v3_scale(d0, r * 0.72f)), i1 = v3_add(m, v3_scale(d1, r * 0.72f));
                Vec3 t0 = v3_add(v3_add(m, v3_scale(d0, r * 0.86f)), v3(0, 0.32f, 0)), t1 = v3_add(v3_add(m, v3_scale(d1, r * 0.86f)), v3(0, 0.32f, 0));
                Vec3 o0 = v3_add(m, v3_scale(d0, r)), o1 = v3_add(m, v3_scale(d1, r));
                oquad(&mb, m, i0, i1, m, v3(0, 1, 0), 0x55585C);
                oquad(&mb, i0, t0, t1, i1, v3_norm(v3(-d0.x, 1.0f, -d0.z)), 0x6E7276);
                oquad(&mb, t0, o0, o1, t1, v3_norm(v3(d0.x, 1.0f, d0.z)), 0xC4C8CC);
            }
        }
        /* the shields' black supports: two legs under the back of each top, a bar along it */
        for (int k = -1; k <= 1; k += 2) {
            f32 cx = k * BT_SX;
            for (int sg = -1; sg <= 1; sg += 2) {
                mb_box(&mb, v3(cx + sg * (BT_SW - 0.6f) - 0.45f, TOP, -5.6f), v3(cx + sg * (BT_SW - 0.6f) + 0.45f, BT_SH - 0.1f, -4.7f), 0x1B1B1E);
                cbox(v3(cx + sg * (BT_SW - 0.6f) - 0.45f, TOP, -5.6f), v3(cx + sg * (BT_SW - 0.6f) + 0.45f, BT_SH - 0.1f, -4.7f));
            }
            mb_box(&mb, v3(cx - BT_SW + 0.2f, BT_SH - 1.0f, -5.7f), v3(cx + BT_SW - 0.2f, BT_SH - 0.1f, -4.6f), 0x1B1B1E);
            mb_box(&mb, v3(cx - BT_SW, TOP, 4.6f), v3(cx + BT_SW, TOP + 0.5f, 6.6f), 0x1B1B1E); /* (the foot the panel stands in) */
            /* the logo on the panel (half way down its long straight part) */
            Vec3 a = bt_prof(4, cx), b = bt_prof(5, cx), t = v3_norm(v3_sub(a, b)), n = v3_norm(v3(0, -t.z, t.y));
            if (n.z < 0) n = v3_scale(n, -1.0f);
            bt_logo(&mb, v3_add(b, v3_scale(v3_sub(a, b), 0.55f)), v3(1, 0, 0), t, n);
            for (int i = 1; i < 6; i++) /* its collision: the panel (walls) and the flat top */
                cquad(bt_prof(i, cx - BT_SW), bt_prof(i, cx + BT_SW), bt_prof(i + 1, cx + BT_SW), bt_prof(i + 1, cx - BT_SW), i == 1 ? S_ROAD : S_WALL);
            cquad(bt_prof(0, cx - BT_SW), bt_prof(0, cx + BT_SW), bt_prof(1, cx + BT_SW), bt_prof(1, cx - BT_SW), S_ROAD);
            if (k < 0) g_w->bt_glow[0] = m4_point(&xf, v3(cx, BT_SH * 0.55f, 2.0f));
            else g_w->bt_glow[1] = m4_point(&xf, v3(cx, BT_SH * 0.55f, 2.0f));
        }
        /* the gate between the shields: two black posts, a bar, red lamps - new Blacktron come out of it */
        for (int sg = -1; sg <= 1; sg += 2) {
            mb_box(&mb, v3(sg * 4.0f - 0.6f, TOP, -0.6f), v3(sg * 4.0f + 0.6f, 11.0f, 0.6f), 0x1B1B1E);
            cbox(v3(sg * 4.0f - 0.6f, TOP, -0.6f), v3(sg * 4.0f + 0.6f, 11.0f, 0.6f));
            mb_box(&mb, v3(sg * 4.0f - 0.5f, 11.0f, -0.5f), v3(sg * 4.0f + 0.5f, 11.8f, 0.5f), 0xE02020);
        }
        mb_box(&mb, v3(-4.6f, 11.0f, -0.7f), v3(4.6f, 12.0f, 0.7f), 0x1B1B1E);
        mb_box(&mb, v3(-3.4f, 11.2f, 0.7f), v3(3.4f, 11.8f, 0.8f), 0xF2CD37); /* (a yellow stripe) */
        mb_box(&mb, v3(-4.0f, TOP, -0.4f), v3(4.0f, TOP + 0.12f, 0.4f), 0x35D043); /* (a green line on the floor) */
        /* two consoles: black, a green screen */
        for (int sg = -1; sg <= 1; sg += 2) {
            Vec3 m = v3(sg * 23.0f, TOP, 8.0f);
            mb_box(&mb, v3_add(m, v3(-1.6f, 0, -1.0f)), v3_add(m, v3(1.6f, 2.6f, 1.0f)), 0x1B1B1E);
            mb_box(&mb, v3_add(m, v3(-1.2f, 1.4f, 1.0f)), v3_add(m, v3(1.2f, 2.4f, 1.1f)), 0x35D043);
            cbox(v3_add(m, v3(-1.6f, 0, -1.0f)), v3_add(m, v3(1.6f, 2.6f, 1.0f)));
        }
        /* two neon green antennas at the back corners (they glow: iceplanet.c) */
        const f32 AH = 22.0f;
        for (int k = 0; k < 2; k++) {
            Vec3 m = v3(k ? 31.0f : -31.0f, TOP, -13.0f);
            mb_box(&mb, v3_add(m, v3(-1.4f, 0, -1.4f)), v3_add(m, v3(1.4f, 1.6f, 1.4f)), 0x1B1B1E);
            mb_box(&mb, v3_add(m, v3(-0.22f, 1.6f, -0.22f)), v3_add(m, v3(0.22f, AH, 0.22f)), 0x9CFF30);
            mb_box(&mb, v3_add(m, v3(-0.45f, AH, -0.45f)), v3_add(m, v3(0.45f, AH + 0.8f, 0.45f)), 0xE0FFA0);
            cbox(v3_add(m, v3(-1.4f, 0, -1.4f)), v3_add(m, v3(1.4f, 1.6f, 1.4f)));
            cbox(v3_add(m, v3(-0.3f, 1.6f, -0.3f)), v3_add(m, v3(0.3f, AH, 0.3f)));
            g_w->bt_ant[k] = m4_point(&xf, v3_add(m, v3(0, AH + 0.4f, 0)));
        }
        Model *m = mb_finish(&mb, "blacktron base");
        if (m) add_inst(m, xf, v3_add(C, v3(0, 8, 0)), BT_HX + 10.0f);
    }
    if (mb_begin(&mb, g_a, BT_HX)) { /* the shields themselves: see-through neon yellow-green (drawn by the game, last) */
        mb.alpha_rgb = 1;
        for (int k = -1; k <= 1; k += 2) {
            f32 cx = k * BT_SX;
            for (int i = 0; i < 6; i++) {
                Vec3 q[4] = {bt_prof(i, cx - BT_SW), bt_prof(i, cx + BT_SW), bt_prof(i + 1, cx + BT_SW), bt_prof(i + 1, cx - BT_SW)};
                f32 uv[8] = {0};
                u32 ca = (i < 2 ? 0x88E2FF50u : 0x70CCFF38u), cb = (i + 1 < 2 ? 0x88E2FF50u : i + 1 == 6 ? 0x90B4F020u : 0x70CCFF38u);
                u32 c[4] = {ca, ca, cb, cb};
                mb_quad4(&mb, q, uv, c);
                Vec3 q2[4] = {q[0], q[3], q[2], q[1]};
                u32 c2[4] = {ca, cb, cb, ca};
                mb_quad4(&mb, q2, uv, c2);
            }
            for (int sg = -1; sg <= 1; sg += 2) /* (a brighter edge down each side) */
                for (int i = 0; i < 6; i++) {
                    f32 ex = cx + sg * BT_SW;
                    Vec3 q[4] = {bt_prof(i, ex - 0.25f), bt_prof(i, ex + 0.25f), bt_prof(i + 1, ex + 0.25f), bt_prof(i + 1, ex - 0.25f)};
                    for (int j = 0; j < 4; j++) q[j].y += 0.01f, q[j].z += 0.02f;
                    f32 uv[8] = {0};
                    u32 c[4] = {0xC0F0FF80u, 0xC0F0FF80u, 0xC0F0FF80u, 0xC0F0FF80u};
                    mb_quad4(&mb, q, uv, c);
                    Vec3 q2[4] = {q[0], q[3], q[2], q[1]};
                    mb_quad4(&mb, q2, uv, c);
                }
        }
        g_w->bt_shield_m = mb_finish(&mb, "blacktron shields");
    }
    /* 21-12: LR's Blacktron antennas (salnpst) and satellite dishes (Salndsh) at the back (bricks.bpl; breakable) */
    for (int sg = -1; sg <= 1; sg += 2) {
        bpl_prop_at(&xf, "salnpst", "green", v3(sg * 8.0f, TOP, -15.0f), v3(0, 0, 1), 2.5f, 1);
        bpl_prop_at(&xf, "Salndsh", "dkgray", v3(sg * 23.0f, TOP, -12.0f), v3(0, 0, 1), 2.0f, 1);
    }
    /* a chest behind the gate, a power-up at the side, the gate's way out, the guards */
    add_chest(v3(0, TOP, -9.0f));
    if (g_w->npu_spot < 32) g_w->pu_spot[g_w->npu_spot++] = m4_point(&xf, v3(-29.0f, TOP + 0.6f, 1.5f));
    g_w->bt_gate = m4_point(&xf, v3(0, TOP + 0.3f, 2.5f));
    static const f32 gp[8][2] = {{-11, 10}, {11, 10}, {-26, 4}, {26, 3}, {-16, -13}, {16, -13}, {-3, 7}, {3, 7}};
    for (int k = 0; k < 8; k++) add_post(v3(gp[k][0], TOP + 0.3f, gp[k][1]), 0, 1, POST_GANG, GROUP_BLACKTRON_W, 1);
    g_cxf = scx;
    if (plat_getenv("BRW_SITES")) LOG("blacktron base %.0f %.0f %.0f (r %.0f from the planet's middle), gate %.0f %.0f", C.x, C.y, C.z, cr, g_w->bt_gate.x, g_w->bt_gate.z);
}

static void ice_planet(void) {
    const Vec3 P = v3(IP_X, IP_Y, IP_Z);
    const f32 R = IP_R;
    const Mat4 *sx = g_cxf;
    g_cxf = NULL;
    g_w->planet_c = P;
    g_w->planet_r = R;
    g_nipw = 0;
    ip_cave_setup();
    u32 t_ice = texcache_get("gamedata/racec1r3/ip_tice.brt");
    for (int lod = 0; lod < 2; lod++) { /* 0: the planet up close (with its collision), 1: a coarse one far away */
        const int NS = lod ? 28 : 84, NU = lod ? 4 : 8; /* (the same segments as the ground at the edge) */
        MeshBuilder mb;
        if (!mb_begin(&mb, g_a, R + 80.0f)) continue;
        ip_ground(&mb, P, lod); /* the top: the landscape */
        if (!lod) ip_road(&mb, P);
        mb_texture(&mb, t_ice); /* the snow bank round the edge (a rim you can walk over) and the round underside: ice */
        for (int j = 0; j < NS; j++) {
            f32 a0 = 6.2831853f * j / NS, a1 = 6.2831853f * (j + 1) / NS;
            Vec3 e0 = v3(cosf(a0), 0, sinf(a0)), e1 = v3(cosf(a1), 0, sinf(a1)), em = v3(cosf((a0 + a1) * 0.5f), 0, sinf((a0 + a1) * 0.5f));
            if (!lod) { /* the bank: up from the snow, flat top, down to the edge */
                f32 rr[4] = {R - 6.0f, R - 3.0f, R - 0.6f, R}, yy[4] = {0.0f, 1.9f, 1.9f, 0.0f};
                Vec3 nn[3] = {v3_scale(em, -1.0f), v3(0, 1, 0), em};
                for (int b = 0; b < 3; b++) {
                    Vec3 q[4] = {v3(e0.x * rr[b], yy[b], e0.z * rr[b]), v3(e0.x * rr[b + 1], yy[b + 1], e0.z * rr[b + 1]),
                                 v3(e1.x * rr[b + 1], yy[b + 1], e1.z * rr[b + 1]), v3(e1.x * rr[b], yy[b], e1.z * rr[b])};
                    f32 uv[8] = {a0 * 20, b * 0.3f, a0 * 20, (b + 1) * 0.3f, a1 * 20, (b + 1) * 0.3f, a1 * 20, b * 0.3f};
                    u32 c[4] = {0xF0F6FF, 0xF0F6FF, 0xF0F6FF, 0xF0F6FF};
                    oquad4(&mb, q, uv, c, v3_add(nn[b], v3(0, 0.5f, 0)));
                    if (b < 2) cquad(v3_add(P, q[0]), v3_add(P, q[1]), v3_add(P, q[2]), v3_add(P, q[3]), S_ROAD); /* (round 52: you walk over
                                                       * the bank and can go over the edge - no invisible wall) */
                }
            }
            for (int i = 0; i < NU; i++) { /* the underside, from the edge down to the bottom point */
                f32 p0 = 1.5707963f * i / NU, p1 = 1.5707963f * (i + 1) / NU;
                f32 r0 = R * cosf(p0), r1 = R * cosf(p1), y0 = -R * sinf(p0), y1 = -R * sinf(p1);
                Vec3 q[4] = {v3(e0.x * r0, y0, e0.z * r0), v3(e0.x * r1, y1, e0.z * r1), v3(e1.x * r1, y1, e1.z * r1), v3(e1.x * r0, y0, e1.z * r0)};
                f32 uv[8] = {j * 0.75f, i * 0.75f, j * 0.75f, (i + 1) * 0.75f, (j + 1) * 0.75f, (i + 1) * 0.75f, (j + 1) * 0.75f, i * 0.75f};
                /* light from above: white at the edge, a cold blue towards the bottom */
                u32 cA = ip_mix(0xF2F7FF, 0x8EA6CE, (f32)i / NU), cB = ip_mix(0xF2F7FF, 0x8EA6CE, (f32)(i + 1) / NU);
                u32 c[4] = {cA, cB, cB, cA};
                Vec3 out = v3(em.x * cosf((p0 + p1) * 0.5f), -sinf((p0 + p1) * 0.5f), em.z * cosf((p0 + p1) * 0.5f));
                oquad4(&mb, q, uv, c, out);
                if (!lod) cquad(v3_add(P, q[0]), v3_add(P, q[1]), v3_add(P, q[2]), v3_add(P, q[3]), S_WALL);
            }
        }
        Model *m = mb_finish(&mb, lod ? "ice planet far" : "ice planet");
        if (lod) g_w->planet_lo = m;
        else g_w->planet_m = m;
    }
    { /* the portal on the planet (always on - portal.c): you come out of it when you go through the one in the space base */
        Vec3 fw = dome_fw(); /* (round 55: beside the dome, up on its hill) */
        f32 px = DM_X - fw.z * (DM_HW + DM_PORTAL), pz = DM_Z + fw.x * (DM_HW + DM_PORTAL);
        Vec3 pp = v3(P.x + px, P.y + ip_h(px, pz, NULL), P.z + pz);
        portal_build(1, v3(pp.x, pp.y + 0.12f, pp.z), v3(-fw.z, 0, fw.x)); /* (round 57: facing away from the dome) */
    }
    /* what the player kept from the space base for the Ice Planet: its rock spires ("missiles") */
    g_skip_clear = 1;
    { /* round 55g: no more missiles/crystals all over - one missile at each of the player's two spots */
        static const f32 ms[2][2] = {{-1572.0f, -80.0f}, {-1414.0f, -89.0f}};
        for (int k = 0; k < 2; k++) {
            f32 lx = ms[k][0] - P.x, lz = ms[k][1] - P.z;
            ip_prop(k ? "gamedata/racec1r3/iprock02.brm" : "gamedata/racec1r3/iprock01.brm", ms[k][0], ms[k][1], P.y + ip_h(lx, lz, NULL), 22.0f, 0.4f + k * 2.6f, 1);
        }
    }
    g_skip_clear = 0;
    /* round 53: the Ice Planet spaceship (the one from the space base) is for sale here - spaceship.c draws it, a sign in front */
    { /* (round 55c: the player's spot, (-1396, 461, -115) - beside the dome, on its hill) */
        f32 lx = -1396.0f - P.x, lz = -115.0f - P.z;
        g_w->ship_home = v3(P.x + lx, P.y + ip_h(lx, lz, NULL) + 0.12f, P.z + lz);
    }
    g_w->ship_yaw = 2.4f;
    {
        f32 lx = g_w->ship_home.x - P.x - 12.0f, lz = g_w->ship_home.z - P.z - 12.0f;
        add_build(BUILD_SHIP, v3(P.x + lx, P.y + ip_h(lx, lz, NULL) + 0.12f, P.z + lz), 2.4f - 1.5707963f, v3(0, 0, 0), -1);
    }
    { /* round 55g: the hovering spaceship (dp_def, once over the space base's landing pad) at (-1609, -190);
       * the game bobs and turns it (spacebase.c, World.ufo_inst) */
        Model *m = model_load(g_a, g_root, "gamedata/racec1r3/dp_def.brm");
        if (m) {
            f32 s = 34.0f / (m->h->bmax[0] - m->h->bmin[0]), lx = -1609.0f - P.x, lz = -190.0f - P.z;
            Vec3 p = v3(P.x + lx, P.y + ip_h(lx, lz, NULL) + 13.0f, P.z + lz);
            Mat4 xf = {{s, 0, 0, 0, 0, s, 0, 0, 0, 0, s, 0, p.x, p.y, p.z, 1}};
            add_inst(m, xf, p, 30.0f);
            g_w->ufo_inst = g_w->ninst - 1;
            g_w->ufo_pos = p;
        }
    }
    ip_cave(P);    /* round 54: the secret cave, */
    ip_dome(P);    /* the orange dome, */
    ip_btbase(P);  /* round 59: the Blacktron base, */
    g_cxf = sx;
    if (plat_getenv("BRW_SITES")) LOG("ice planet: dome %.0f %.0f %.0f, cave room %.0f %.0f %.0f, road %d samples", g_w->dome_c.x, g_w->dome_c.y, g_w->dome_c.z,
                                      g_w->ip_cave.x, g_w->ip_cave.y, g_w->ip_cave.z, g_w->nip_road);
    if (plat_getenv("BRW_SITES")) LOG("ice planet: centre %.0f %.0f %.0f r %.0f, portals %.0f %.0f %.0f -> %.0f %.0f %.0f", P.x, P.y, P.z, R,
                                      g_w->portal_p[0].x, g_w->portal_p[0].y, g_w->portal_p[0].z, g_w->portal_p[1].x, g_w->portal_p[1].y, g_w->portal_p[1].z);
}
