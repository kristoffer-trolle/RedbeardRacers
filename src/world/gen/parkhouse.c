/* 16-12: a big grey concrete multi-storey car park at the end of the dead-end road at ~(-1826, 77) (where four
 * town buildings stood - k_house_gone - and the rope bridges' town tower, now at (-1808, 147)). Three floors: the ground
 * (grey, kerbed, open sides with pillars), floor 1 and the open roof (floor 2), each with a parapet round it and white
 * bays; ramp A up the east side (south -> north) to floor 1, ramp B up the west side (north -> south) to the roof. On the
 * roof a kicker: fly off it and catch the power-up hanging in the air. A few cars stand in the bays (World.pk_car, drive.c
 * parks them at the start). Local coordinates round the middle (g_cxf = a translation), y = world y. */
#define PK_X0 (-1822.0f)
#define PK_X1 (-1742.0f)
#define PK_Z0 (26.0f)
#define PK_Z1 (132.0f)
#define PK_EZ (77.0f)   /* the entrance (west side, where the road ends) */
#define PK_FLOOR 22.4f  /* floor to floor (16-12: 4x the first 8 - it was far too low; then 30 % lower) */
#define PK_BX (-2.0f)  /* 17-12: the bridge to the DJ club leaves the roof's north edge here (local x), this half wide */
#define PK_BW 10.0f
#define PK_WALL 2.2f    /* the walls round every floor: up to Redbeard's belly (16-12: the low kerbs let cars fall off) */
static int pk_in(f32 wx, f32 wz) { return wx > PK_X0 - 8.0f && wx < PK_X1 + 8.0f && wz > PK_Z0 - 8.0f && wz < PK_Z1 + 8.0f; }

static void pk_slab(MeshBuilder *mb, f32 x0, f32 z0, f32 x1, f32 z1, f32 y0, f32 y1, u32 rgb) { /* solid concrete + drivable top */
    if (x1 - x0 < 0.05f || z1 - z0 < 0.05f) return;
    pbox(mb, ART_CONCRETE, v3(x0, y0, z0), v3(x1, y1, z1), rgb); /* (19-12: concrete) */
    cbox(v3(x0, y0, z0), v3(x1, y1, z1));
    cquad(v3(x0, y1 + 0.01f, z0), v3(x0, y1 + 0.01f, z1), v3(x1, y1 + 0.01f, z1), v3(x1, y1 + 0.01f, z0), S_ROAD);
}
static void pk_wall(MeshBuilder *mb, f32 x0, f32 z0, f32 x1, f32 z1, f32 y0, f32 y1, u32 rgb) {
    if (x1 - x0 < 0.05f || z1 - z0 < 0.05f) return;
    pbox(mb, ART_CONCRETE, v3(x0, y0, z0), v3(x1, y1, z1), rgb); /* (19-12: concrete) */
    cbox(v3(x0, y0, z0), v3(x1, y1, z1));
}
static void pk_quad2(MeshBuilder *mb, Vec3 a, Vec3 b, Vec3 c, Vec3 d, u32 rgb, f32 sh) { /* a quad seen from both sides */
    u32 t = art_tex(ART_CONCRETE); /* 19-12 (2): the parapets and edges in concrete too */
    f32 lu = v3_len(v3_sub(c, b)), lv = v3_len(v3_sub(b, a));
    if (t && lu > 2.0f && lv > 0.5f) {
        mb_texture(mb, t);
        mb_quad_uv(mb, a, b, c, d, 0, 0, lu / 8.0f, lv / 8.0f, rgb, sh);
        mb_quad_uv(mb, d, c, b, a, lu / 8.0f, lv / 8.0f, 0, 0, rgb, sh);
        mb_texture(mb, 0);
        return;
    }
    mb_quad(mb, a, b, c, d, rgb, sh);
    mb_quad(mb, d, c, b, a, rgb, sh);
}
/* a ramp along z from (z0, y0) to (z1, y1), x0..x1; low walls on the sides that are not open */
/* 19-12: the decks and ramps in concrete (tools/art/concrete.png; light grey, tinted): u across p1->p2, v along p0->p1, 8 units a repeat */
static void pk_concrete(MeshBuilder *mb, const Vec3 p[4], u32 rgb) {
    u32 t = art_tex(ART_CONCRETE);
    if (!t) { mb_quad(mb, p[0], p[1], p[2], p[3], rgb, 1.0f); return; }
    mb_texture(mb, t);
    mb_quad_uv(mb, p[0], p[1], p[2], p[3], 0, 0, v3_len(v3_sub(p[2], p[1])) / 8.0f, v3_len(v3_sub(p[1], p[0])) / 8.0f, rgb, 1.0f);
    mb_texture(mb, 0);
}
static void pk_ramp(MeshBuilder *mb, f32 x0, f32 x1, f32 z0, f32 y0, f32 z1, f32 y1, int wall_lo, int wall_hi) {
    Vec3 p[4] = {v3(x0, y0, z0), v3(x0, y1, z1), v3(x1, y1, z1), v3(x1, y0, z0)};
    pk_concrete(mb, p, 0x9a9a96);
    f32 lo = MIN(y0, y1) - 0.8f;
    mb_quad(mb, v3(x0, y0 - 0.8f, z0), v3(x0, y1 - 0.8f, z1), v3(x1, y1 - 0.8f, z1), v3(x1, y0 - 0.8f, z0), 0x7a7a76, 0.8f); /* (its underside) */
    cquad(p[0], p[1], p[2], p[3], S_ROAD);
    for (int k = 0; k < 6; k++) { /* yellow arrows of paint up the middle */
        f32 t0 = (k + 0.3f) / 6.0f, t1 = (k + 0.6f) / 6.0f, xm = (x0 + x1) * 0.5f;
        f32 za = z0 + (z1 - z0) * t0, zb = z0 + (z1 - z0) * t1, ya = y0 + (y1 - y0) * t0 + 0.04f, yb = y0 + (y1 - y0) * t1 + 0.04f;
        mb_quad(mb, v3(xm - 1.6f, ya, za), v3(xm, yb, zb), v3(xm + 1.6f, ya, za), v3(xm, ya + (yb - ya) * 0.4f, za + (zb - za) * 0.4f), 0xF2CD37, 1.0f);
    }
    for (int sd = 0; sd < 2; sd++) { /* the walls: one straight sloping slab along it (16-12: they were stepped boxes) */
        if (!(sd ? wall_hi : wall_lo)) continue;
        f32 x = sd ? x1 : x0, xs[2] = {sd ? x - 0.6f : x, sd ? x : x + 0.6f};
        const u32 WC = 0xb4b4b0;
        for (int f = 0; f < 2; f++) { /* the two faces (both ways round: seen from the ramp and from outside) */
            Vec3 a = v3(xs[f], y0 - 0.8f, z0), b = v3(xs[f], y0 + PK_WALL, z0), c = v3(xs[f], y1 + PK_WALL, z1), d = v3(xs[f], y1 - 0.8f, z1);
            pk_quad2(mb, a, b, c, d, WC, 0.88f);
            cquad(a, b, c, d, S_WALL);
        }
        Vec3 t[4] = {v3(xs[0], y0 + PK_WALL, z0), v3(xs[0], y1 + PK_WALL, z1), v3(xs[1], y1 + PK_WALL, z1), v3(xs[1], y0 + PK_WALL, z0)};
        if (v3_cross(v3_sub(t[1], t[0]), v3_sub(t[2], t[0])).y < 0) { Vec3 q = t[0]; t[0] = t[1], t[1] = q; q = t[2]; t[2] = t[3], t[3] = q; }
        mb_quad(mb, t[0], t[1], t[2], t[3], WC, 1.0f); /* its top */
        for (int e = 0; e < 2; e++) { /* its ends */
            f32 z = e ? z1 : z0, y = e ? y1 : y0;
            pk_quad2(mb, v3(xs[0], y - 0.8f, z), v3(xs[0], y + PK_WALL, z), v3(xs[1], y + PK_WALL, z), v3(xs[1], y - 0.8f, z), WC, 0.8f);
        }
    }
    (void)lo;
}
/* white bay lines: a row of bays from x0 to x1, z from za (the line's start) to zb */
static void pk_bays(MeshBuilder *mb, f32 x0, f32 x1, f32 za, f32 zb, f32 y) {
    for (f32 x = x0; x <= x1 + 0.01f; x += 6.0f) mb_box(mb, v3(x - 0.15f, y, MIN(za, zb)), v3(x + 0.15f, y + 0.04f, MAX(za, zb)), 0xF4F4F4);
}

/* 17-12: a concrete car bridge from the roof's north edge up to DJ Redbeard's club on the volcano - a straight ramp
 * north, a flat landing on pillars where it turns, a second ramp up to a car park in the air on pillars beside the club (like
 * its deck). And a traffic road (g_pk_lane, worldgen adds it to World.lane): from the dead-end road at the entrance in through
 * the ground floor, up ramp A and ramp B, over the roof and both bridges to the lot - one road all the way (its end: the cars
 * turn round on the lot and drive all the way back). World coordinates here (g_cxf = NULL). */
#define PK_LANE_MAX 240
static Vec3 g_pk_lane[PK_LANE_MAX];
static int g_npk_lane;
static void pk_deck(MeshBuilder *mb, Vec3 a, Vec3 b, f32 hw, u32 rgb) { /* a concrete deck from a to b (centre line, with y), 0.8 thick */
    Vec3 u = v3_norm(v3(b.x - a.x, 0, b.z - a.z)), v = v3(-u.z, 0, u.x);
    Vec3 p[4] = {v3_add(a, v3_scale(v, -hw)), v3_add(b, v3_scale(v, -hw)), v3_add(b, v3_scale(v, hw)), v3_add(a, v3_scale(v, hw))};
    if (v3_cross(v3_sub(p[1], p[0]), v3_sub(p[2], p[0])).y < 0) { Vec3 t = p[0]; p[0] = p[3], p[3] = t; t = p[1]; p[1] = p[2], p[2] = t; }
    pk_concrete(mb, p, rgb);
    cquad(p[0], p[1], p[2], p[3], S_ROAD);
    Vec3 q[4];
    for (int i = 0; i < 4; i++) q[i] = v3(p[i].x, p[i].y - 0.8f, p[i].z);
    mb_quad(mb, q[3], q[2], q[1], q[0], 0x7a7a76, 0.75f); /* the underside */
    for (int i = 0; i < 4; i++) { int j = (i + 1) % 4; pk_quad2(mb, q[i], p[i], p[j], q[j], 0x9a9a96, 0.8f); } /* the edges */
}
/* a strip the cars drive through (a wall on an edge stops short of it): centre line from a along u, half width hw */
typedef struct { Vec3 a, u; f32 hw, len; } PkStrip;
static int pk_in_strip(const PkStrip *s, int n, f32 x, f32 z) {
    for (int i = 0; i < n; i++) {
        f32 dx = x - s[i].a.x, dz = z - s[i].a.z, al = dx * s[i].u.x + dz * s[i].u.z, ac = -dx * s[i].u.z + dz * s[i].u.x;
        if (al > -0.5f && al < s[i].len && fabsf(ac) < s[i].hw) return 1;
    }
    return 0;
}
/* a parapet along a -> b on a deck (y along it), 0.6 thick on the inner side (in = the side towards the deck), except where a
 * strip crosses it */
static void pk_rail(MeshBuilder *mb, Vec3 a, Vec3 b, Vec3 in, const PkStrip *st, int nst) {
    f32 len = sqrtf((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z));
    int n = MAX(1, (int)(len / 0.5f)), run = -1;
    const u32 WC = 0xb4b4b0;
    for (int k = 0; k <= n; k++) {
        f32 t = (f32)k / n;
        Vec3 p = v3_add(a, v3_scale(v3_sub(b, a), t));
        int open = k == n || pk_in_strip(st, nst, p.x + in.x * 0.3f, p.z + in.z * 0.3f);
        if (!open && run < 0) run = k;
        if ((open || k == n) && run >= 0) {
            int e = open ? k - 1 : k;
            if (e > run) {
                Vec3 p0 = v3_add(a, v3_scale(v3_sub(b, a), (f32)run / n)), p1 = v3_add(a, v3_scale(v3_sub(b, a), (f32)e / n));
                Vec3 i0 = v3_add(p0, v3_scale(in, 0.6f)), i1 = v3_add(p1, v3_scale(in, 0.6f));
                Vec3 f[2][2] = {{p0, p1}, {i0, i1}};
                for (int s = 0; s < 2; s++) {
                    Vec3 c0 = f[s][0], c1 = f[s][1];
                    Vec3 qa = v3(c0.x, c0.y - 0.8f, c0.z), qb = v3(c0.x, c0.y + PK_WALL, c0.z), qc = v3(c1.x, c1.y + PK_WALL, c1.z), qd = v3(c1.x, c1.y - 0.8f, c1.z);
                    pk_quad2(mb, qa, qb, qc, qd, WC, s ? 0.95f : 0.82f);
                    cquad(qa, qb, qc, qd, S_WALL);
                }
                Vec3 t4[4] = {v3(p0.x, p0.y + PK_WALL, p0.z), v3(p1.x, p1.y + PK_WALL, p1.z), v3(i1.x, i1.y + PK_WALL, i1.z), v3(i0.x, i0.y + PK_WALL, i0.z)};
                pk_quad2(mb, t4[0], t4[1], t4[2], t4[3], WC, 1.0f);
                for (int s = 0; s < 2; s++) { Vec3 c = s ? p1 : p0, ci = s ? i1 : i0; pk_quad2(mb, v3(c.x, c.y - 0.8f, c.z), v3(c.x, c.y + PK_WALL, c.z), v3(ci.x, ci.y + PK_WALL, ci.z), v3(ci.x, ci.y - 0.8f, ci.z), WC, 0.8f); }
            }
            run = -1;
        }
    }
}
static void pk_pillar(MeshBuilder *mb, Vec3 wq, Vec3 o, f32 top) { /* a square concrete post from the ground up under a deck (wq: world, o: the model's origin) */
    f32 g = isl_h(wq.x - g_ic.x, wq.z - g_ic.z) - 1.0f, x = wq.x - o.x, z = wq.z - o.z;
    if (g > top - 1.0f) return;
    pk_wall(mb, x - 0.8f, z - 0.8f, x + 0.8f, z + 0.8f, g, top - 0.8f, 0xb8b8b4);
}
/* the traffic road: waypoints (world, with y) -> corners rounded (radius r, at most half a side) -> samples ~4 apart */
static void pk_lane_build(const Vec3 *w, const f32 *rad, int nw) {
    Vec3 pts[256];
    int np = 0;
    pts[np++] = w[0];
    for (int i = 1; i + 1 < nw && np < 240; i++) {
        Vec3 a = w[i - 1], c = w[i], b = w[i + 1];
        f32 la = sqrtf((c.x - a.x) * (c.x - a.x) + (c.z - a.z) * (c.z - a.z)), lb = sqrtf((b.x - c.x) * (b.x - c.x) + (b.z - c.z) * (b.z - c.z));
        f32 r = MIN(rad[i], MIN(la, lb) * 0.5f);
        if (r < 0.5f) { pts[np++] = c; continue; }
        Vec3 s = v3_add(c, v3_scale(v3_sub(a, c), r / la)), e = v3_add(c, v3_scale(v3_sub(b, c), r / lb));
        for (int k = 0; k <= 8 && np < 250; k++) { /* a quadratic curve s -> e round c */
            f32 t = k / 8.0f, m = 1 - t;
            pts[np++] = v3(m * m * s.x + 2 * m * t * c.x + t * t * e.x, m * s.y + t * e.y, m * m * s.z + 2 * m * t * c.z + t * t * e.z);
        }
    }
    pts[np++] = w[nw - 1];
    g_npk_lane = 0;
    f32 carry = 0;
    g_pk_lane[g_npk_lane++] = pts[0];
    for (int i = 0; i + 1 < np; i++) {
        Vec3 a = pts[i], b = pts[i + 1];
        f32 l = sqrtf((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z));
        for (f32 d = 4.0f - carry; d <= l && g_npk_lane < PK_LANE_MAX; d += 4.0f) g_pk_lane[g_npk_lane++] = v3_lerp(a, b, d / MAX(l, 1e-3f));
        carry = fmodf(carry + l, 4.0f);
    }
    if (g_npk_lane < PK_LANE_MAX) g_pk_lane[g_npk_lane++] = pts[np - 1];
}

static void park_house(void) {
    const f32 cx = (PK_X0 + PK_X1) * 0.5f, cz = (PK_Z0 + PK_Z1) * 0.5f;
    f32 g0 = -1e9f;
    for (f32 x = PK_X0; x <= PK_X1; x += 6)
        for (f32 z = PK_Z0; z <= PK_Z1; z += 6) g0 = MAX(g0, isl_h(x - g_ic.x, z - g_ic.z));
    g0 += 0.2f;
    const f32 L1 = g0 + PK_FLOOR, L2 = g0 + 2 * PK_FLOOR, X0 = PK_X0 - cx, X1 = PK_X1 - cx, Z0 = PK_Z0 - cz, Z1 = PK_Z1 - cz, EZ = PK_EZ - cz;
    const u32 CON = 0xa4a4a0, CON2 = 0xb8b8b4, CON3 = 0x8c8c88;
    Mat4 xf = m4_translate(v3(cx, 0, cz));
    const Mat4 *old = g_cxf;
    g_cxf = &xf;
    MeshBuilder mb;
    mb_begin(&mb, g_a, 200.0f); /* (y is world height: up to g0 + 2 floors + the kicker) */
    /* the ground floor: a grey slab, a kerb round it (open at the entrance), the entry ramp from the road */
    pk_slab(&mb, X0, Z0, X1, Z1, g0 - 6.0f, g0, CON3);
    /* (16-12: belly-high walls, a doorway for walking out in the middle of the north and south sides) */
    /* (16-12: wide enough for a car - between the pillars, which stand every 20 from X0; v2 was 7 wide) */
    const f32 DW = 7.5f, DX = 10.0f; /* half a doorway, its middle */
    const f32 EAZ = Z0 + 15.5f, EAW = 6.5f; /* the east way in (16-12): the aisle south of ramp A, past the stair tower */
    for (int e = 0; e < 2; e++) {
        f32 za = e ? Z1 : Z0 - 0.6f, zb = e ? Z1 + 0.6f : Z0;
        pk_wall(&mb, X0 - 0.6f, za, DX - DW, zb, g0, g0 + PK_WALL, CON2);
        pk_wall(&mb, DX + DW, za, X1 + 0.6f, zb, g0, g0 + PK_WALL, CON2);
    }
    pk_wall(&mb, X1, Z0, X1 + 0.6f, EAZ - EAW, g0, g0 + PK_WALL, CON2);
    pk_wall(&mb, X1, EAZ + EAW, X1 + 0.6f, Z1, g0, g0 + PK_WALL, CON2);
    pk_wall(&mb, X0 - 0.6f, Z0, X0, EZ - 10.0f, g0, g0 + PK_WALL, CON2);
    pk_wall(&mb, X0 - 0.6f, EZ + 10.0f, X0, Z1, g0, g0 + PK_WALL, CON2);
    /* the ways in: the drive from the road (west), the two doorways and the east way - each a gentle slope from the ground outside
     * up to the floor, its low end sunk a little into the ground (no edge to hop over) */
    for (int k = 0; k < 4; k++) {
        f32 L = k == 0 ? 16.0f : 10.0f, hw = k == 0 ? 10.0f : k == 3 ? EAW : DW;
        Vec3 o = k == 0 ? v3(X0, 0, EZ) : k == 3 ? v3(X1 + 0.6f, 0, EAZ) : v3(DX, 0, k == 1 ? Z0 - 0.6f : Z1 + 0.6f);
        Vec3 out = k == 0 ? v3(-1, 0, 0) : k == 3 ? v3(1, 0, 0) : v3(0, 0, k == 1 ? -1.0f : 1.0f), ac = v3(-out.z, 0, out.x);
        Vec3 fa = v3(o.x + out.x * L, 0, o.z + out.z * L);
        f32 ry = isl_h(fa.x + cx - g_ic.x, fa.z + cz - g_ic.z) - 0.15f;
        ry = MIN(ry, g0 - 0.05f);
        Vec3 p[4] = {v3(fa.x - ac.x * hw, ry, fa.z - ac.z * hw), v3(fa.x + ac.x * hw, ry, fa.z + ac.z * hw), v3(o.x + ac.x * hw, g0, o.z + ac.z * hw), v3(o.x - ac.x * hw, g0, o.z - ac.z * hw)};
        if (v3_cross(v3_sub(p[1], p[0]), v3_sub(p[2], p[0])).y < 0) { Vec3 t = p[0]; p[0] = p[1], p[1] = t; t = p[2]; p[2] = p[3], p[3] = t; } /* (facing up) */
        mb_quad(&mb, p[0], p[1], p[2], p[3], CON3, 1.0f);
        cquad(p[0], p[1], p[2], p[3], S_ROAD);
        for (int sd = 0; sd < 2; sd++) { /* its sides, down into the ground */
            Vec3 a = sd ? p[1] : p[0], b = sd ? p[2] : p[3];
            mb_quad(&mb, v3(a.x, a.y - 3.0f, a.z), a, b, v3(b.x, b.y - 3.0f, b.z), CON3, 0.8f);
            mb_quad(&mb, v3(b.x, b.y - 3.0f, b.z), b, a, v3(a.x, a.y - 3.0f, a.z), CON3, 0.8f);
        }
    }
    /* the ramps: A on the east side south -> north up to floor 1, B on the west side north -> south up to the roof */
    /* (16-12: steeper, so there is room at the foot and the top of each to turn the car onto it - 22.4 up over 60,
     * 23 free at each end; 19.5 wide - 50 % wider than v2) */
    const f32 RW = 19.5f, AZ0 = -30.0f, AZ1 = 30.0f, BZ1 = 30.0f, BZ0 = -30.0f;
    pk_ramp(&mb, X1 - RW, X1, AZ0, g0, AZ1, L1, 1, 1);
    pk_ramp(&mb, X0, X0 + RW, BZ1, L1, BZ0, L2, 1, 1);
    /* floor 1 (a hole over ramp A) and the roof (a hole over ramp B) */
    for (int f = 1; f <= 2; f++) {
        f32 y = f == 1 ? L1 : L2, hx0 = f == 1 ? X1 - RW : X0, hx1 = f == 1 ? X1 : X0 + RW, hz0 = f == 1 ? AZ0 : BZ0, hz1 = f == 1 ? AZ1 : BZ1;
        pk_slab(&mb, X0, Z0, X1, hz0, y - 0.8f, y, CON);
        pk_slab(&mb, X0, hz1, X1, Z1, y - 0.8f, y, CON);
        pk_slab(&mb, X0, hz0, hx0, hz1, y - 0.8f, y, CON);
        pk_slab(&mb, hx1, hz0, X1, hz1, y - 0.8f, y, CON);
        /* the parapet all round (a deep band outside, like the real ones) */
        pk_wall(&mb, X0 - 0.6f, Z0 - 0.6f, X1 + 0.6f, Z0, y - 2.2f, y + PK_WALL, CON2);
        if (f == 2) { /* (17-12: the bridge to the DJ club leaves the roof here - no parapet in its way) */
            pk_wall(&mb, X0 - 0.6f, Z1, PK_BX - PK_BW, Z1 + 0.6f, y - 2.2f, y + PK_WALL, CON2);
            pk_wall(&mb, PK_BX + PK_BW, Z1, X1 + 0.6f, Z1 + 0.6f, y - 2.2f, y + PK_WALL, CON2);
            pk_wall(&mb, PK_BX - PK_BW, Z1, PK_BX + PK_BW, Z1 + 0.6f, y - 2.2f, y - 0.8f, CON2);
        } else pk_wall(&mb, X0 - 0.6f, Z1, X1 + 0.6f, Z1 + 0.6f, y - 2.2f, y + PK_WALL, CON2);
        if (f == 2 && g_nsky) { /* (18-12: the sky ramp leaves the roof through the west parapet - an opening for it) */
            pk_wall(&mb, X0 - 0.6f, Z0, X0, SKY_ZL - SKY_HW, y - 2.2f, y + PK_WALL, CON2);
            pk_wall(&mb, X0 - 0.6f, SKY_ZL + SKY_HW, X0, Z1, y - 2.2f, y + PK_WALL, CON2);
            pk_wall(&mb, X0 - 0.6f, SKY_ZL - SKY_HW, X0, SKY_ZL + SKY_HW, y - 2.2f, y - 0.8f, CON2);
        } else pk_wall(&mb, X0 - 0.6f, Z0, X0, Z1, y - 2.2f, y + PK_WALL, CON2);
        pk_wall(&mb, X1, Z0, X1 + 0.6f, Z1, y - 2.2f, y + PK_WALL, CON2);
        /* a low wall round the hole (except where the ramp comes up) */
        if (f == 1) pk_wall(&mb, hx0 - 0.6f, hz0, hx0, hz1, y, y + PK_WALL, CON2), pk_wall(&mb, hx0 - 0.6f, hz0 - 0.6f, hx1, hz0, y, y + PK_WALL, CON2);
        else pk_wall(&mb, hx1, hz0, hx1 + 0.6f, hz1, y, y + PK_WALL, CON2), pk_wall(&mb, hx0, hz1, hx1 + 0.6f, hz1 + 0.6f, y, y + PK_WALL, CON2);
    }
    for (f32 x = X0; x <= X1 + 0.01f; x += 20.0f) /* pillars round the outside, from the ground to the roof */
        for (int e = 0; e < 2; e++) pk_wall(&mb, x - 0.7f, (e ? Z1 : Z0) - 0.7f, x + 0.7f, (e ? Z1 : Z0) + 0.7f, g0, L2 - 0.8f, CON2);
    for (f32 z = Z0 + 26.5f; z < Z1 - 5.0f; z += 26.5f)
        for (int e = 0; e < 2; e++)
            if (e || fabsf(z - EZ) > 12.0f) pk_wall(&mb, (e ? X1 : X0) - 0.7f, z - 0.7f, (e ? X1 : X0) + 0.7f, z + 0.7f, g0, L2 - 0.8f, CON2);
    for (int e = 0; e < 2; e++) /* the stair towers in the two south corners (like the photos; out of the ramps' way) */
        pk_wall(&mb, e ? X1 - 7.0f : X0, Z0, e ? X1 : X0 + 7.0f, Z0 + 7.0f, g0, L2 + 4.0f, CON2);
    /* the bays: along the north and south sides on every floor (not where a ramp is) */
    /* (16-12: never where the cars drive - the doorways, the foot and top of the ramps, the kicker) */
    {
        const f32 y0 = g0 + 0.02f, y1 = L1 + 0.02f, y2 = L2 + 0.02f;
        pk_bays(&mb, -24.0f, 0.0f, Z0 + 0.5f, Z0 + 10.0f, y0); /* ground: west of the doorways */
        pk_bays(&mb, -24.0f, 0.0f, Z1 - 0.5f, Z1 - 10.0f, y0);
        pk_bays(&mb, 20.0f, 32.0f, Z1 - 0.5f, Z1 - 10.0f, y0);
        pk_bays(&mb, X0 + RW + 4.0f, X1 - RW - 4.0f, Z0 + 0.5f, Z0 + 10.0f, y1); /* floor 1: the south side and a double row */
        pk_bays(&mb, -15.0f, 15.0f, -10.0f, 0.0f, y1);                           /* in the middle, between the ramps */
        pk_bays(&mb, -15.0f, 15.0f, 0.0f, 10.0f, y1);
        mb_box(&mb, v3(-15.0f, y1, -0.15f), v3(15.0f, y1 + 0.04f, 0.15f), 0xF4F4F4);
        pk_bays(&mb, X0 + 8.0f, -14.0f, Z1 - 0.5f, Z1 - 10.0f, y2); /* the roof: the north side (not at the bridge) and a little row on the south */
        pk_bays(&mb, 10.0f, X1 - 8.0f, Z1 - 0.5f, Z1 - 10.0f, y2);
        pk_bays(&mb, -14.0f, 4.0f, Z0 + 0.5f, Z0 + 10.0f, y2);
    }
    /* the roof's kicker: red/white lip, pointing at the islanders' camp (16-12: it pointed at the volcano); a
     * power-up hangs over the jump */
    {
        static const f32 kz[] = {-6.0f, 2.0f, 8.0f, 12.0f, 15.0f}, ky[] = {0.0f, 1.0f, 2.6f, 4.2f, 5.8f};
        const f32 W = 7.0f;
        /* (16-12: out on the south edge, driving away from the volcano - its lip at the parapet, so you fly off the
         * house over the town) */
        f32 ddx = cx - g_w->lava_c.x, ddz = cz - g_w->lava_c.z, dl = sqrtf(ddx * ddx + ddz * ddz);
        Vec3 d = dl > 1.0f ? v3(ddx / dl, 0, ddz / dl) : v3(0, 0, -1);
        if (d.z > -0.8f) d = v3(d.x < 0 ? -0.6f : 0.6f, 0, -0.8f); /* (keep it off the south edge's corners) */
        const Vec3 ac = v3(d.z, 0, -d.x), lip = v3(17.0f, 0, Z0 + 0.8f + W * fabsf(d.x)), O = v3(lip.x - 15.0f * d.x, 0, lip.z - 15.0f * d.z);
        if (plat_getenv("BRW_SITES")) LOG("car park kicker: away from the volcano %.2f %.2f, lip at %.0f %.0f", d.x, d.z, lip.x + cx, lip.z + cz);
#define KP(v_, y_, u_) v3(O.x + (v_) * ac.x + (u_) * d.x, (y_), O.z + (v_) * ac.z + (u_) * d.z)
        for (int i = 0; i < 4; i++) {
            f32 z0 = kz[i], z1 = kz[i + 1], y0 = L2 + ky[i], y1 = L2 + ky[i + 1];
            mb_quad(&mb, KP(-W, y0, z0), KP(-W, y1, z1), KP(W, y1, z1), KP(W, y0, z0), i >= 3 ? 0xC81E1E : 0xd8d8d0, 1.0f);
            cquad(KP(-W, y0, z0), KP(-W, y1, z1), KP(W, y1, z1), KP(W, y0, z0), i >= 2 ? S_JUMP : S_ROAD);
            for (int sd = -1; sd <= 1; sd += 2) {
                f32 x = sd * W;
                mb_quad(&mb, KP(x, L2, z0), KP(x, y0, z0), KP(x, y1, z1), KP(x, L2, z1), 0xF2CD37, 0.85f);
                cquad(KP(x, L2, z0), KP(x, y0, z0), KP(x, y1, z1), KP(x, L2, z1), S_WALL);
            }
        }
        mb_quad(&mb, KP(-W, L2, kz[4]), KP(-W, L2 + ky[4], kz[4]), KP(W, L2 + ky[4], kz[4]), KP(W, L2, kz[4]), 0x5a5a5a, 0.9f);
        cquad(KP(-W, L2, kz[4]), KP(-W, L2 + ky[4], kz[4]), KP(W, L2 + ky[4], kz[4]), KP(W, L2, kz[4]), S_WALL);
        if (g_w->npu_spot < 32) g_w->pu_type[g_w->npu_spot] = 1, /* 20-12: always the jump power-up (PU_JUMP) */
                                g_w->pu_spot[g_w->npu_spot++] = m4_point(&xf, KP(0.0f, L2 + ky[4] + 8.0f, kz[4] + 18.0f));
#undef KP
    }
    /* a big blue P sign on the front over the entrance and one on the roof's stair tower */
    {
        static const char *P[] = {"XXXX.", "X...X", "X...X", "XXXX.", "X....", "X....", "X...."};
        for (int s = 0; s < 2; s++) {
            f32 x = s ? X1 - 3.5f : X0 - 0.75f, /* (the roof's on the south-east stair tower - 16-12: not at the top of ramp B) */ y0 = s ? L2 + 4.0f : L1 + 2.5f, z0 = s ? Z0 - 0.1f : EZ;
            f32 px = 0.7f, w = 7.0f, h = 8.0f;
            if (s == 0) {
                mb_box(&mb, v3(x - 0.3f, y0, z0 - w * 0.5f), v3(x, y0 + h, z0 + w * 0.5f), 0x1a50c0);
                for (int r = 0; r < 7; r++)
                    for (int c = 0; c < 5; c++)
                        if (P[r][c] == 'X') mb_box(&mb, v3(x - 0.4f, y0 + h - 0.6f - (r + 1) * px, z0 - 1.75f + c * px), v3(x - 0.3f, y0 + h - 0.6f - r * px, z0 - 1.75f + (c + 1) * px), 0xF4F4F4);
            } else {
                mb_box(&mb, v3(x - w * 0.5f, y0, z0 - 0.3f), v3(x + w * 0.5f, y0 + h, z0), 0x1a50c0);
                for (int r = 0; r < 7; r++)
                    for (int c = 0; c < 5; c++)
                        if (P[r][c] == 'X') mb_box(&mb, v3(x + 1.75f - (c + 1) * px, y0 + h - 0.6f - (r + 1) * px, z0 - 0.4f), v3(x + 1.75f - c * px, y0 + h - 0.6f - r * px, z0 - 0.3f), 0xF4F4F4);
                mb_box(&mb, v3(x - 0.3f, L2 + 4.0f - 0.1f, z0 - 0.3f), v3(x + 0.3f, y0, z0), 0x5a5a5a);
            }
        }
    }
    Model *m = mb_finish(&mb, "car park house");
    if (m) add_inst(m, xf, m4_point(&xf, v3(0, L1, 0)), 75.0f);
    /* parked cars (drive.c puts them there): in the bays, facing out of them */
    /* {bay's west line, floor, z of its middle (- = nose south)} - 16-12: none at the top of ramp A any more */
    /* 17-12 (more of the racers' cars in the bays) - 13, each a different car (drive.c: (k * 7 + 3) % 19); never in the
     * traffic road's lanes (ground: x 10 and z -42 east of it; floor 1: the east/west sides and z 42; the roof: z -42 and x -2) */
    static const f32 pc[][3] = {{-24.0f, 0, -48.0f}, {-12.0f, 0, 48.0f}, {-4.5f, 1, -48.0f}, {3.0f, 1, 5.0f}, {-28.0f, 2, 48.0f},
                                {-24.0f, 0, 48.0f}, {-6.0f, 0, -45.5f} /* (20-12: was in the wall) */, {26.0f, 0, 48.0f}, {7.5f, 1, -48.0f}, {-15.0f, 1, -5.0f},
                                {9.0f, 1, -5.0f}, {-9.0f, 1, 5.0f}, {16.0f, 2, 48.0f}};
    g_w->npk_car = 0;
    for (int i = 0; i < (int)(sizeof pc / sizeof *pc); i++) {
        f32 z = pc[i][2], sd = z < 0 ? -1.0f : 1.0f, y = g0 + pc[i][1] * PK_FLOOR + 0.3f;
        if (pc[i][1] == 1 && fabsf(z) < 20.0f) sd = -sd; /* (the middle rows: nose to the middle line) */
        g_w->pk_car[g_w->npk_car] = m4_point(&xf, v3(pc[i][0] + 3.0f, y, z));
        g_w->pk_yaw[g_w->npk_car++] = sd < 0 ? 1.5707963f : -1.5707963f; /* (nose to the wall: yaw 0 = +x) */
        if (plat_getenv("BRW_SITES")) LOG("car park car %d at %.1f %.1f %.1f", i, g_w->pk_car[g_w->npk_car - 1].x, g_w->pk_car[g_w->npk_car - 1].y, g_w->pk_car[g_w->npk_car - 1].z);
    }
    if (g_nroof_cage < 4) g_roof_cage[g_nroof_cage++] = v3(-1813.0f, L1 + 0.1f, 46.0f); /* 20-12: a cage on the 1st floor, west side */
    g_cxf = old;
    if (plat_getenv("BRW_SITES")) LOG("car park house: %.0f..%.0f x %.0f..%.0f, floors %.1f %.1f %.1f", PK_X0, PK_X1, PK_Z0, PK_Z1, g0, L1, L2);
    sky_build(); /* 18-12: the sky ramp off the roof (gen/skyramp.c) */
    if (g_dj_lx > 1e8f) return;
    { /* 17-12: the bridge to the DJ club and the car park in the air beside it */
        const Vec3 H = v3(g_ic.x + g_dj_lx, 0, g_ic.z + g_dj_lz);
        const f32 ly = isl_h(g_dj_lx, g_dj_lz) + 0.15f; /* (the club's floor) */
        Vec3 f = v3(g_dj_fx, 0, g_dj_fz), pdir = v3(-f.z, 0, f.x);
        if (pdir.x < 0) pdir = v3_scale(pdir, -1.0f); /* (the club's side towards the car park) */
        const Vec3 S = v3(cx + PK_BX, L2, cz + Z1); /* the roof's edge */
        const f32 LH = 12.0f; /* the landing's half size */
        Vec3 LC = v3(S.x, 0, S.z + 58.0f);
        Vec3 C = v3_add(H, v3_scale(pdir, 40.0f)); /* the lot: beside the club - pushed out until it is clear of the hall and its deck */
        const f32 LL = 18.0f, LW = 15.0f;
        Vec3 u2 = v3(0, 0, 1), v2 = v3(1, 0, 0);
        for (int it = 0; it < 60; it++) {
            u2 = v3_norm(v3(C.x - LC.x, 0, C.z - LC.z)), v2 = v3(-u2.z, 0, u2.x);
            int hit = 0;
            for (int cu = -1; cu <= 1; cu += 2)
                for (int cv = -1; cv <= 1; cv += 2) {
                    Vec3 q = v3_add(C, v3_add(v3_scale(u2, cu * LL), v3_scale(v2, cv * LW)));
                    f32 hx = (q.x - H.x) * pdir.x + (q.z - H.z) * pdir.z, hz = (q.x - H.x) * f.x + (q.z - H.z) * f.z;
                    if (fabsf(hx) < DJ_DX + 3.0f && hz > DJ_Z0 - 3.0f && hz < DJ_DECK + 3.0f) hit = 1;
                }
            if (!hit) break;
            C = v3_add(C, pdir);
        }
        C.y = ly;
        const Vec3 E2 = v3_sub(C, v3_scale(u2, LL)); /* the lot's way in */
        /* heights: the slope the same on both ramps */
        f32 d1 = (LC.z - LH) - S.z, d2 = sqrtf((E2.x - LC.x) * (E2.x - LC.x) + (E2.z - LC.z) * (E2.z - LC.z));
        LC.y = L2 + (ly - L2) * d1 / (d1 + d2);
        const Vec3 B1 = v3(S.x, LC.y, LC.z - LH);
        /* 18-12 v3 (a palm's leaf through it): the palms placed after this keep out of it (gen/skyramp.c) */
        sky_seg(S, B1, PK_BW), sky_seg(v3(LC.x, LC.y, LC.z - LH), v3(LC.x, LC.y, LC.z + LH), LH);
        sky_seg(LC, v3(E2.x, ly, E2.z), PK_BW), sky_seg(v3(E2.x, ly, E2.z), v3_add(C, v3_scale(u2, LL)), LW);
        Vec3 bc = v3(S.x, 0, (S.z + LC.z + LH) * 0.5f);
        bc.y = L2;
        Mat4 bxf = m4_translate(v3(bc.x, 0, bc.z)), ibx = m4_translate(v3(-bc.x, 0, -bc.z));
        g_cxf = &bxf;
        MeshBuilder bm;
        mb_begin(&bm, g_a, 160.0f);
#define BL(p_) m4_point(&ibx, (p_))
        const u32 CONB = 0xa8a8a4;
        pk_deck(&bm, BL(S), BL(B1), PK_BW, CONB);                                                    /* ramp 1 */
        pk_deck(&bm, BL(v3(LC.x, LC.y, LC.z - LH)), BL(v3(LC.x, LC.y, LC.z + LH)), LH, CONB);        /* the landing */
        pk_deck(&bm, BL(LC), BL(E2), PK_BW, CONB);                                                   /* ramp 2 (from the landing's middle) */
        pk_deck(&bm, BL(E2), BL(v3_add(C, v3_scale(u2, LL))), LW, 0x9e9e9a);                         /* the lot */
        PkStrip st[3] = {{BL(S), v3(0, 0, 1), PK_BW, d1 + LH}, {BL(LC), u2, PK_BW, d2 + 1.0f}, {BL(E2), u2, LW, 2 * LL}};
        st[0].a.y = 0;
        { /* ramp 1's walls */
            for (int sd = -1; sd <= 1; sd += 2)
                pk_rail(&bm, BL(v3(S.x + sd * PK_BW, L2, S.z + 0.6f)), BL(v3(S.x + sd * PK_BW, LC.y, LC.z - LH)), v3((f32)-sd, 0, 0), NULL, 0);
        }
        { /* the landing's walls (not where a ramp crosses) */
            Vec3 c4[4] = {v3(LC.x - LH, LC.y, LC.z - LH), v3(LC.x + LH, LC.y, LC.z - LH), v3(LC.x + LH, LC.y, LC.z + LH), v3(LC.x - LH, LC.y, LC.z + LH)};
            for (int e = 0; e < 4; e++) {
                Vec3 a = c4[e], b = c4[(e + 1) % 4], in = v3_norm(v3(LC.x - (a.x + b.x) * 0.5f, 0, LC.z - (a.z + b.z) * 0.5f));
                pk_rail(&bm, BL(a), BL(b), in, st, 2);
            }
        }
        { /* ramp 2's walls: from where they leave the landing */
            for (int sd = -1; sd <= 1; sd += 2) {
                f32 t0 = 0;
                for (; t0 < d2; t0 += 0.5f) {
                    Vec3 q = v3_add(LC, v3_add(v3_scale(u2, t0), v3_scale(v2, sd * PK_BW)));
                    if (fabsf(q.x - LC.x) > LH || fabsf(q.z - LC.z) > LH) break;
                }
                Vec3 a = v3_add(LC, v3_add(v3_scale(u2, t0), v3_scale(v2, sd * PK_BW))), b = v3_add(E2, v3_scale(v2, sd * PK_BW));
                a.y = LC.y + (ly - LC.y) * t0 / d2, b.y = ly;
                pk_rail(&bm, BL(a), BL(b), v3_scale(v2, (f32)-sd), NULL, 0);
            }
        }
        { /* the lot's walls - open on the way in and on the side towards the club */
            Vec3 c4[4] = {v3_add(E2, v3_scale(v2, -LW)), v3_add(E2, v3_scale(v2, LW)), v3_add(v3_add(C, v3_scale(u2, LL)), v3_scale(v2, LW)), v3_add(v3_add(C, v3_scale(u2, LL)), v3_scale(v2, -LW))};
            int open = -1;
            f32 best = -1e9f;
            for (int e = 0; e < 4; e++) {
                Vec3 m = v3_scale(v3_add(c4[e], c4[(e + 1) % 4]), 0.5f), o = v3_norm(v3(m.x - C.x, 0, m.z - C.z));
                f32 dd = o.x * (H.x - C.x) + o.z * (H.z - C.z);
                if (e != 0 && dd > best) best = dd, open = e;
            }
            for (int e = 0; e < 4; e++) {
                if (e == open) continue;
                Vec3 a = c4[e], b = c4[(e + 1) % 4];
                a.y = b.y = ly;
                Vec3 in = v3_norm(v3(C.x - (a.x + b.x) * 0.5f, 0, C.z - (a.z + b.z) * 0.5f));
                if (e == 0) pk_rail(&bm, BL(a), BL(b), in, st + 1, 1);
                else pk_rail(&bm, BL(a), BL(b), in, NULL, 0);
            }
            for (int k = -2; k <= 2; k++) { /* white bays across the far half */
                Vec3 a = v3_add(C, v3_scale(v2, k * 6.0f)), b = v3_add(a, v3_scale(u2, LL - 1.0f));
                a.y = b.y = ly + 0.03f;
                Vec3 w = v3_scale(v2, 0.15f);
                Vec3 q[4] = {BL(v3_sub(a, w)), BL(v3_sub(b, w)), BL(v3_add(b, w)), BL(v3_add(a, w))};
                if (v3_cross(v3_sub(q[1], q[0]), v3_sub(q[2], q[0])).y < 0) { Vec3 t = q[0]; q[0] = q[3], q[3] = t; t = q[1]; q[1] = q[2], q[2] = t; }
                mb_quad(&bm, q[0], q[1], q[2], q[3], 0xF4F4F4, 1.0f);
            }
            if (plat_getenv("BRW_SITES")) LOG("car bridge: lot at %.0f %.1f %.0f (open side %d), landing %.0f %.1f %.0f", C.x, C.y, C.z, open, LC.x, LC.y, LC.z);
        }
        /* pillars: under the ramps, the landing and the lot */
        for (f32 t = 10.0f; t < d1; t += 12.0f)
            for (int sd = -1; sd <= 1; sd += 2) pk_pillar(&bm, v3(S.x + sd * (PK_BW - 2.0f), 0, S.z + t), bc, L2 + (LC.y - L2) * t / d1);
        for (int cu = -1; cu <= 1; cu += 2)
            for (int cv = -1; cv <= 1; cv += 2) pk_pillar(&bm, v3(LC.x + cu * (LH - 2.0f), 0, LC.z + cv * (LH - 2.0f)), bc, LC.y);
        for (f32 t = LH + 6.0f; t < d2; t += 12.0f)
            for (int sd = -1; sd <= 1; sd += 2) pk_pillar(&bm, v3_add(LC, v3_add(v3_scale(u2, t), v3_scale(v2, sd * (PK_BW - 2.0f)))), bc, LC.y + (ly - LC.y) * t / d2);
        for (int cu = -1; cu <= 1; cu++)
            for (int cv = -1; cv <= 1; cv++) pk_pillar(&bm, v3_add(C, v3_add(v3_scale(u2, cu * (LL - 3.0f)), v3_scale(v2, cv * (LW - 3.0f)))), bc, ly);
#undef BL
        Model *bmod = mb_finish(&bm, "car bridge");
        if (bmod) add_inst(bmod, bxf, v3(bc.x, (L2 + ly) * 0.5f, bc.z), 110.0f);
        g_cxf = NULL;
        if (plat_getenv("BRW_SITES")) { /* (the ground must stay under it) */
            f32 worst = -1e9f, wx = 0, wz = 0;
            for (f32 t = 0; t <= 1.0f; t += 0.02f) {
                Vec3 q = v3_lerp(S, B1, t);
                f32 h = isl_h(q.x - g_ic.x, q.z - g_ic.z) - q.y;
                if (h > worst) worst = h, wx = q.x, wz = q.z;
                q = v3_lerp(LC, E2, t);
                h = isl_h(q.x - g_ic.x, q.z - g_ic.z) - q.y;
                if (h > worst) worst = h, wx = q.x, wz = q.z;
            }
            LOG("car bridge: ground over the deck by %.1f at most (at %.0f %.0f)", worst, wx, wz);
        }
        /* the traffic road: in from the dead-end road, the ground floor, ramp A, floor 1, ramp B, the roof, the bridge, the lot */
        f32 ex = X0 - 4.0f, fa = X0 - 16.0f, ry = MIN(isl_h(fa + cx - g_ic.x, EZ + cz - g_ic.z) - 0.15f, g0 - 0.05f);
        const f32 AX = X1 - RW * 0.5f, BX = X0 + RW * 0.5f;
        Vec3 wp[24];
        f32 rd[24];
        int nw = 0;
#define WP(x_, y_, z_, r_) (wp[nw] = v3(cx + (x_), (y_), cz + (z_)), rd[nw++] = (r_))
        WP(ex, ry + (g0 - ry) * (ex - fa) / 16.0f, EZ, 0);
        WP(X0 + 4.0f, g0, EZ, 0);
        WP(10.0f, g0, EZ, 9);
        WP(10.0f, g0, -42.0f, 8);
        WP(AX, g0, -42.0f, 8);
        WP(AX, g0, AZ0, 0);
        WP(AX, L1, AZ1, 0);
        WP(AX, L1, 42.0f, 9);
        WP(BX, L1, 42.0f, 9);
        WP(BX, L1, BZ1, 0);
        WP(BX, L2, BZ0, 0);
        WP(BX, L2, -42.0f, 9);
        WP(PK_BX, L2, -42.0f, 9);
        WP(PK_BX, L2, Z1, 0);
#undef WP
        wp[nw] = B1, rd[nw++] = 0;
        wp[nw] = LC, rd[nw++] = 9;
        wp[nw] = E2, rd[nw++] = 0;
        wp[nw] = v3_add(C, v3_scale(u2, 6.0f)), wp[nw - 1].y = ly, rd[nw++] = 0;
        pk_lane_build(wp, rd, nw);
        if (plat_getenv("BRW_SITES")) LOG("car park road: %d samples, %.0f %.1f %.0f -> %.0f %.1f %.0f", g_npk_lane, g_pk_lane[0].x, g_pk_lane[0].y, g_pk_lane[0].z, g_pk_lane[g_npk_lane - 1].x, g_pk_lane[g_npk_lane - 1].y, g_pk_lane[g_npk_lane - 1].z);
    }
}
