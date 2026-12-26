/* 18-12: the sky ramp - a second concrete car bridge off the car park house's roof, like the one up to the DJ club:
 * out through the roof's west parapet (where the player stood, ~(-1821, 39)), round the tall town tower west of the house in a
 * corkscrew (1.1 turns, going down), on over the town between the houses, and down a ramp cut through the bank beside the main
 * road (the player's spot ~(-2049, -211)) onto the road itself. A traffic road all the way: from the car park's road (on the roof)
 * over the bridge to the main road (worldgen links both ends; cars turn off the main road up it, and off the roof down it).
 * sky_plan() (before the terrain is built: it cuts the bank) lays the centre line; sky_build() (in park_house) makes the
 * concrete; sky_blocks() keeps palms, lamps and boxes out from under it. World coordinates; g_sky[].y = the deck's top. */
#define SKY_MAX 260
#define SKY_TX (-2040.0f)         /* the corner over the town: past the two houses at (-2042, -115), north of them (18-12 v2: */
#define SKY_TZ (-82.0f)           /* at -115 its curve cut the gun shop's corner) */
#define SKY_UX (-2049.0f)         /* the player's spot at its foot */
#define SKY_UZ (-211.0f)
#define SKY_AX (-1938.0f)         /* (18-12 v3: it winds in BEHIND the billboard seen from (-1956, -47)) the bends */
#define SKY_AZ (-0.5f)            /* before it: west between the billboard (-1974, -33) and the party house (moved back to z 32 */
#define SKY_BX (-2012.0f)         /* for it, worldgen), then south past the maths school */
#define SKY_BZ (-0.5f)
#define SKY_CX (-1880.5f)         /* the tall town tower it winds round */
#define SKY_CZ (0.5f)
#define SKY_FOOT 48.0f            /* the last bit: down at 1 in 4.2 to the road (18-12 v3: then level across the pavement, at its */
#define SKY_MERGE 31.5f           /* height - walkers go over it; it turns in to the road from SKY_MERGE out, beside the road */
static Vec3 g_sky[SKY_MAX];
static f32 g_sky_s[SKY_MAX]; /* (the length along it from the roof; SKY_HW, SKY_ZL, g_nsky: worldgen.c) */
static f32 g_sky_flat;       /* (the level bit at the foot, its length) */
/* 18-12 v3: other decks in the air that palms must keep out of (the DJ club's car bridge): straight pieces a -> b, half wide hw */
static struct { Vec3 a, b; f32 hw; } g_dseg[6];
static int g_ndseg;
static void sky_seg(Vec3 a, Vec3 b, f32 hw) {
    if (g_ndseg < 6) g_dseg[g_ndseg].a = a, g_dseg[g_ndseg].b = b, g_dseg[g_ndseg++].hw = hw;
}
static int g_sky_road = -1; /* g_sky_road: the g_path sample at its foot */
#define SKY_LANE_MAX 240
static Vec3 g_sky_lane[SKY_LANE_MAX];
static int g_nsky_lane;

static f32 pk_floor0(void) { /* the car park house's ground floor (as park_house works it out) */
    f32 g0 = -1e9f;
    for (f32 x = PK_X0; x <= PK_X1; x += 6)
        for (f32 z = PK_Z0; z <= PK_Z1; z += 6) g0 = MAX(g0, isl_h(x - g_ic.x, z - g_ic.z));
    return g0 + 0.2f;
}

static void sky_add(f32 x, f32 z) {
    if (g_nsky >= SKY_MAX) return;
    f32 s = 0;
    if (g_nsky) {
        Vec3 p = g_sky[g_nsky - 1];
        f32 d = sqrtf((x - p.x) * (x - p.x) + (z - p.z) * (z - p.z));
        if (d < 1.0f) return;
        s = g_sky_s[g_nsky - 1] + d;
    }
    g_sky[g_nsky] = v3(x, 0, z), g_sky_s[g_nsky++] = s;
}

/* yes if something standing at (x, z) up to height `top` (top < -1e8: a lamp-sized thing on the ground) with radius r would be
 * in the deck's way */
static int sky_blocks(f32 x, f32 z, f32 top, f32 r) {
    for (int i = 0; i < g_nsky; i++) {
        f32 dx = x - g_sky[i].x, dz = z - g_sky[i].z, w = SKY_HW + 2.0f + r;
        if (dx * dx + dz * dz > w * w) continue;
        f32 t = top < -1e8f ? isl_h(x - g_ic.x, z - g_ic.z) + 20.0f : top;
        if (t > g_sky[i].y - 1.5f) return 1;
    }
    for (int k = 0; k < g_ndseg && top > -1e8f; k++) { /* (the other decks: only things that stand up into them) */
        Vec3 a = g_dseg[k].a, b = g_dseg[k].b;
        f32 sx = b.x - a.x, sz = b.z - a.z, l2 = sx * sx + sz * sz + 1e-4f;
        f32 w = g_dseg[k].hw + 2.0f + r;
        for (f32 t = 0; t <= 1.001f; t += 1.0f / 32.0f) { /* (anywhere along it within reach: a palm's crown under its low end) */
            f32 dx = a.x + sx * t - x, dz = a.z + sz * t - z;
            if (dx * dx + dz * dz < w * w && top > a.y + (b.y - a.y) * t - 1.5f) return 1;
        }
        (void)l2;
    }
    return 0;
}

static void sky_plan(void) {
    g_nsky = 0, g_sky_road = -1;
    if (!g_npath) return;
    /* the foot: the main road beside the player's spot */
    int bi = -1;
    f32 bd = 60.0f * 60.0f;
    for (int i = 1; i + 1 < g_npath; i++) {
        f32 dx = g_path[i].x + g_ic.x - SKY_UX, dz = g_path[i].z + g_ic.z - SKY_UZ;
        if (dx * dx + dz * dz < bd && g_path[i - 1].pid == g_path[i].pid && g_path[i + 1].pid == g_path[i].pid) bd = dx * dx + dz * dz, bi = i;
    }
    if (bi < 0) { LOG("sky ramp: no road at its foot"); return; }
    Vec3 rc = v3(g_path[bi].x + g_ic.x, g_path[bi].h, g_path[bi].z + g_ic.z);
    Vec3 rd = v3_norm(v3(g_path[bi + 1].x - g_path[bi - 1].x, 0, g_path[bi + 1].z - g_path[bi - 1].z)), pp = v3(-rd.z, 0, rd.x);
    if ((SKY_UX - rc.x) * pp.x + (SKY_UZ - rc.z) * pp.z < 0) pp = v3_scale(pp, -1.0f);
    const Vec3 E = v3(rc.x + pp.x * 12.0f, rc.y + 0.08f, rc.z + pp.z * 12.0f); /* (the deck's end: on the road at the lanes' edge) */
    Vec3 rn = rd; /* (along the road, back towards the town) */
    if ((SKY_TX - rc.x) * rn.x + (SKY_TZ - rc.z) * rn.z < 0) rn = v3_scale(rn, -1.0f);
    const Vec3 M = v3(rc.x + pp.x * SKY_MERGE + rn.x * 15.0f, 0, rc.z + pp.z * SKY_MERGE + rn.z * 15.0f); /* (18-12 v3: beside the road, it turns
                                                                                                         * in across the pavement) */
    const f32 cx = (PK_X0 + PK_X1) * 0.5f, cz = (PK_Z0 + PK_Z1) * 0.5f, L2 = pk_floor0() + 2 * PK_FLOOR;
    const Vec3 S = v3(PK_X0, L2, cz + SKY_ZL);
    (void)cx;
    /* the roof -> the tower: straight west to above the tower's middle, then round it (the angle growing: west first) */
    const f32 R = S.z - SKY_CZ;
    for (f32 x = S.x; x > SKY_CX + 0.5f; x -= 3.0f) sky_add(x, S.z);
    f32 tx = SKY_AX - SKY_CX, tz = SKY_AZ - SKY_CZ, D = sqrtf(tx * tx + tz * tz);
    f32 phi = atan2f(tz, tx);
    if (phi < 0) phi += 6.2831853f;
    f32 a0 = 1.5707963f, a1 = phi - acosf(MIN(1.0f, R / D)); /* (where the tangent points at the corner over the town) */
    while (a1 < a0 + 6.2831853f) a1 += 6.2831853f;            /* (more than a whole turn) */
    for (f32 a = a0; a < a1; a += 3.0f / R) sky_add(SKY_CX + R * cosf(a), SKY_CZ + R * sinf(a));
    /* -> the bends over the town (rounded) -> the road */
    {
        Vec3 W[6] = {v3(SKY_CX + R * cosf(a1), 0, SKY_CZ + R * sinf(a1)), v3(SKY_AX, 0, SKY_AZ), v3(SKY_BX, 0, SKY_BZ), v3(SKY_TX, 0, SKY_TZ), M, v3(E.x, 0, E.z)};
        Vec3 from = W[0];
        for (int c = 1; c < 5; c++) { /* each corner: straight up to it, a curve round it */
            Vec3 A = W[c - 1], T = W[c], B = W[c + 1];
            f32 la = v3_len(v3_sub(T, A)), lb = v3_len(v3_sub(B, T)), cr = MIN(25.0f, MIN(la, lb) * 0.45f);
            Vec3 Ts = v3_add(T, v3_scale(v3_sub(A, T), cr / la)), Te = v3_add(T, v3_scale(v3_sub(B, T), cr / lb));
            f32 ls = v3_len(v3_sub(Ts, from));
            for (f32 d = 3.0f; d < ls; d += 3.0f) { Vec3 q = v3_lerp(from, Ts, d / ls); sky_add(q.x, q.z); }
            for (int k = 0; k <= 16; k++) {
                f32 t = k / 16.0f, m = 1 - t;
                sky_add(m * m * Ts.x + 2 * m * t * T.x + t * t * Te.x, m * m * Ts.z + 2 * m * t * T.z + t * t * Te.z);
            }
            from = Te;
        }
        f32 ls = v3_len(v3_sub(W[5], from));
        for (f32 d = 3.0f; d < ls; d += 3.0f) { Vec3 q = v3_lerp(from, W[5], d / ls); sky_add(q.x, q.z); }
        sky_add(E.x, E.z);
    }
    if (g_nsky < 20 || g_nsky >= SKY_MAX) { LOG("sky ramp: %d samples - left out", g_nsky); g_nsky = 0; return; }
    /* the heights: level on the roof, then a steady slope down, the last SKY_FOOT down at 1 in 4.2, then level across the
     * pavement at its height (18-12 v3: it blocked the pavement - walkers go over it now) and a little step down onto
     * the road (smoothed). The level bit: until both its edges are off the pavement. */
    f32 L = g_sky_s[g_nsky - 1];
    g_sky_flat = 3.0f;
    for (int i = g_nsky - 1; i > 0; i--) {
        Vec3 t = v3_norm(v3(g_sky[i].x - g_sky[i - 1].x, 0, g_sky[i].z - g_sky[i - 1].z));
        f32 ok = 1;
        for (int sd = -1; sd <= 1; sd += 2) {
            f32 ex = g_sky[i].x - t.z * sd * SKY_HW, ez = g_sky[i].z + t.x * sd * SKY_HW;
            if (road_dist(ex - g_ic.x, ez - g_ic.z) < ROAD_HW + 1.0f) ok = 0;
        }
        if (road_dist(g_sky[i].x - g_ic.x, g_sky[i].z - g_ic.z) < ROAD_HW + 1.0f) ok = 0;
        if (ok) break;
        g_sky_flat = L - g_sky_s[i] + 2.0f;
    }
    const f32 uf = g_sky_flat, Y1 = rc.y + CURB_H + 0.06f, hf = Y1 + SKY_FOOT / 4.2f;
#define SKY_Y(u_) ((u_) < 3.0f ? E.y + (Y1 - E.y) * (u_) / 3.0f : (u_) < uf ? Y1 : (u_) < uf + SKY_FOOT ? Y1 + ((u_) - uf) / 4.2f : 1e9f)
    for (int i = 0; i < g_nsky; i++) {
        f32 s = g_sky_s[i], u = L - s;
        g_sky[i].y = s < 12.0f ? L2 : u < uf + SKY_FOOT ? SKY_Y(u) : hf + (L2 - hf) * (u - uf - SKY_FOOT) / (L - 12.0f - SKY_FOOT - uf);
    }
    static f32 tmp[SKY_MAX];
    for (int pass = 0; pass < 6; pass++) {
        for (int i = 0; i < g_nsky; i++) tmp[i] = g_sky[i].y;
        for (int i = 4; i + 1 < g_nsky; i++) g_sky[i].y = (tmp[i - 1] + 2 * tmp[i] + tmp[i + 1]) * 0.25f;
    }
    for (int i = 0; i < g_nsky; i++) /* (the level bit stays level) */
        if (L - g_sky_s[i] < uf) g_sky[i].y = SKY_Y(L - g_sky_s[i]);
#undef SKY_Y
    g_sky_road = bi;
    /* the bank: cut down under the low end (never the road, never a tunnel) - the ramp lies in a cutting */
    int nc = 0;
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N; ix++) {
            f32 vx = -ISL_HALF + ix * ISL_CELL, vz = -ISL_HALF + iz * ISL_CELL, wx = vx + g_ic.x, wz = vz + g_ic.z;
            if (wx < E.x - 80 || wx > SKY_TX + 80 || wz < E.z - 40 || wz > SKY_TZ + 60) continue;
            int k = hf_index(ix, iz);
            if (g_rd[k] < ROAD_HW + ISL_CELL * 1.2f + 1.0f || g_roof[k] || g_tcut[k]) continue;
            f32 want = 1e9f;
            for (int i = 0; i < g_nsky; i++) {
                if (L - g_sky_s[i] > 140.0f) continue;
                f32 dx = wx - g_sky[i].x, dz = wz - g_sky[i].z, d = sqrtf(dx * dx + dz * dz);
                if (d > SKY_HW + 16.0f) continue;
                want = MIN(want, g_sky[i].y - 1.0f + MAX(0.0f, d - SKY_HW - 1.5f) * 0.9f);
            }
            if (want < g_hd[k]) g_hd[k] = want, nc++;
        }
    if (plat_getenv("BRW_SITES"))
        LOG("sky ramp: %d samples, %.0f long, roof %.0f %.1f %.0f, round the tower r %.0f (%.2f turns), foot %.0f %.1f %.0f (road %d), %d ground cells cut",
            g_nsky, L, S.x, S.y, S.z, R, (a1 - a0) / 6.2831853f, E.x, E.y, E.z, g_path[bi].pid, nc);
    if (plat_getenv("BRW_SITES")) LOG("sky ramp: level across the pavement for the last %.1f, turns in from %.0f %.0f", uf, M.x, M.z);
}

/* in park_house (its roof's floor and the car park road known): the concrete, its walls, pillars, and the traffic road */
static void sky_build(void) {
    if (g_nsky < 20) return;
    f32 x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    for (int i = 0; i < g_nsky; i++) x0 = MIN(x0, g_sky[i].x), x1 = MAX(x1, g_sky[i].x), z0 = MIN(z0, g_sky[i].z), z1 = MAX(z1, g_sky[i].z);
    const Vec3 bc = v3((x0 + x1) * 0.5f, 0, (z0 + z1) * 0.5f);
    Mat4 bxf = m4_translate(bc), ibx = m4_translate(v3(-bc.x, 0, -bc.z));
    const Mat4 *old = g_cxf;
    g_cxf = &bxf;
    MeshBuilder mb;
    mb_begin(&mb, g_a, MAX(MAX(x1 - x0, z1 - z0) * 0.5f + 20.0f, 100.0f));
#define BL(p_) m4_point(&ibx, (p_))
    const u32 TOP = 0xa8a8a4, UND = 0x7a7a76, SIDE = 0x9a9a96;
    static Vec3 lft[SKY_MAX], rgt[SKY_MAX], nrm[SKY_MAX];
    const f32 L = g_sky_s[g_nsky - 1];
    for (int i = 0; i < g_nsky; i++) {
        Vec3 a = g_sky[i > 0 ? i - 1 : 0], b = g_sky[i + 1 < g_nsky ? i + 1 : i];
        Vec3 t = v3_norm(v3(b.x - a.x, 0, b.z - a.z));
        nrm[i] = v3(-t.z, 0, t.x);
        lft[i] = v3_add(g_sky[i], v3_scale(nrm[i], SKY_HW)), rgt[i] = v3_sub(g_sky[i], v3_scale(nrm[i], SKY_HW));
    }
    for (int i = 0; i + 1 < g_nsky; i++) {
        Vec3 p[4] = {BL(lft[i]), BL(lft[i + 1]), BL(rgt[i + 1]), BL(rgt[i])};
        if (v3_cross(v3_sub(p[1], p[0]), v3_sub(p[2], p[0])).y < 0) { Vec3 t = p[0]; p[0] = p[3], p[3] = t; t = p[1]; p[1] = p[2], p[2] = t; }
        mb_quad(&mb, p[0], p[1], p[2], p[3], TOP, 1.0f);
        cquad(p[0], p[1], p[2], p[3], S_ROAD);
        Vec3 q[4];
        for (int k = 0; k < 4; k++) q[k] = v3(p[k].x, p[k].y - 0.8f, p[k].z);
        mb_quad(&mb, q[3], q[2], q[1], q[0], UND, 0.75f);
        pk_quad2(&mb, q[0], p[0], p[1], q[1], SIDE, 0.8f); /* the two long edges */
        pk_quad2(&mb, q[2], p[2], p[3], q[3], SIDE, 0.8f);
    }
    /* the walls on both edges: one smooth band each (18-12 v2: short pieces with gaps looked like teeth, and a car
     * scraping along them caught on their ends), not on the last bit where it lies on the road */
    {
        const u32 WC = 0xb4b4b0;
        int ie = g_nsky - 1;
        while (ie > 1 && L - g_sky_s[ie] < MAX(14.0f, g_sky_flat + 3.0f)) ie--; /* (not over the pavement) */
        for (int sd = -1; sd <= 1; sd += 2) {
            for (int i = 0; i < ie; i++) {
                Vec3 o0 = sd > 0 ? lft[i] : rgt[i], o1 = sd > 0 ? lft[i + 1] : rgt[i + 1];
                Vec3 n0 = v3_add(o0, v3_scale(nrm[i], -sd * 0.6f)), n1 = v3_add(o1, v3_scale(nrm[i + 1], -sd * 0.6f));
                Vec3 f[2][2] = {{o0, o1}, {n0, n1}};
                for (int k = 0; k < 2; k++) {
                    Vec3 a = f[k][0], b = f[k][1];
                    Vec3 qa = BL(v3(a.x, a.y - 0.8f, a.z)), qb = BL(v3(a.x, a.y + PK_WALL, a.z)), qc = BL(v3(b.x, b.y + PK_WALL, b.z)), qd = BL(v3(b.x, b.y - 0.8f, b.z));
                    pk_quad2(&mb, qa, qb, qc, qd, WC, k ? 0.95f : 0.82f);
                    cquad(qa, qb, qc, qd, S_WALL);
                }
                pk_quad2(&mb, BL(v3(o0.x, o0.y + PK_WALL, o0.z)), BL(v3(o1.x, o1.y + PK_WALL, o1.z)), BL(v3(n1.x, n1.y + PK_WALL, n1.z)), BL(v3(n0.x, n0.y + PK_WALL, n0.z)), WC, 1.0f);
            }
            for (int e = 0; e < 2; e++) { /* the two ends */
                int i = e ? ie : 0;
                Vec3 o = sd > 0 ? lft[i] : rgt[i], n = v3_add(o, v3_scale(nrm[i], -sd * 0.6f));
                pk_quad2(&mb, BL(v3(o.x, o.y - 0.8f, o.z)), BL(v3(o.x, o.y + PK_WALL, o.z)), BL(v3(n.x, n.y + PK_WALL, n.z)), BL(v3(n.x, n.y - 0.8f, n.z)), WC, 0.8f);
            }
        }
    }
    /* pillars: every 15 along, both sides - not on a road, not in a building, not over a lower turn of itself */
    int npil = 0;
    for (int i = 3; i < g_nsky; i += 5) {
        for (int sd = -1; sd <= 1; sd += 2) {
            Vec3 q = v3_add(g_sky[i], v3_scale(nrm[i], sd * (SKY_HW - 2.0f)));
            f32 g = isl_h(q.x - g_ic.x, q.z - g_ic.z);
            if (g_sky[i].y - g < 3.0f || road_dist(q.x - g_ic.x, q.z - g_ic.z) < ROAD_HW + 1.5f) continue;
            int bad = 0;
            for (int j = 0; j < g_nsky && !bad; j++) {
                f32 dx = q.x - g_sky[j].x, dz = q.z - g_sky[j].z;
                if (g_sky[j].y < g_sky[i].y - 2.0f && dx * dx + dz * dz < (SKY_HW + 2.0f) * (SKY_HW + 2.0f)) bad = 1;
            }
            for (int k = 0; k < g_w->ninst && !bad; k++) {
                const WorldInst *in = &g_w->inst[k];
                if (in->radius > 90.0f || fabsf(in->pos.x - q.x) > 60.0f || fabsf(in->pos.z - q.z) > 60.0f) continue;
                const Model *m = in->model;
                f32 mn[2] = {1e9f, 1e9f}, mx[2] = {-1e9f, -1e9f};
                for (int c = 0; c < 8; c++) {
                    Vec3 v = m4_point(&in->xf, v3((c & 1) ? m->h->bmax[0] : m->h->bmin[0], (c & 2) ? m->h->bmax[1] : m->h->bmin[1], (c & 4) ? m->h->bmax[2] : m->h->bmin[2]));
                    mn[0] = MIN(mn[0], v.x), mn[1] = MIN(mn[1], v.z), mx[0] = MAX(mx[0], v.x), mx[1] = MAX(mx[1], v.z);
                }
                if (mx[0] - mn[0] > 70.0f || mx[1] - mn[1] > 70.0f) continue; /* (the ground's tiles, the car park house) */
                if (q.x > mn[0] - 1.5f && q.x < mx[0] + 1.5f && q.z > mn[1] - 1.5f && q.z < mx[1] + 1.5f) bad = 1;
            }
            if (bad) continue;
            pk_pillar(&mb, q, bc, g_sky[i].y);
            npil++;
        }
    }
#undef BL
    if (plat_getenv("BRW_SITES") || mb.nv >= 65000) LOG("sky ramp model: %d vertices, %d indices (max 65535)", mb.nv, mb.ni);
    Model *m = mb_finish(&mb, "sky ramp");
    f32 ymid = (g_sky[0].y + g_sky[g_nsky - 1].y) * 0.5f;
    if (m) add_inst(m, bxf, v3(bc.x, ymid, bc.z), 0.5f * sqrtf((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0)) + 30.0f);
    g_cxf = old;
    /* the traffic road: from the car park road on the roof (ramp B's top) out over the edge, all along, onto the main road */
    {
        const f32 cx = (PK_X0 + PK_X1) * 0.5f;
        static Vec3 pts[SKY_MAX + 4];
        int np = 0;
        pts[np++] = v3(cx + PK_X0 - cx + 19.5f * 0.5f, g_sky[0].y, g_sky[0].z); /* (ramp B's middle: PK_X0 + RW / 2) */
        for (int i = 0; i < g_nsky; i++) pts[np++] = g_sky[i];
        pts[np++] = v3(g_path[g_sky_road].x + g_ic.x, g_path[g_sky_road].h, g_path[g_sky_road].z + g_ic.z);
        g_nsky_lane = 0;
        g_sky_lane[g_nsky_lane++] = pts[0];
        f32 carry = 0;
        for (int i = 0; i + 1 < np; i++) {
            Vec3 a = pts[i], b = pts[i + 1];
            f32 l = sqrtf((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z));
            for (f32 d = 4.0f - carry; d <= l && g_nsky_lane < SKY_LANE_MAX - 1; d += 4.0f) g_sky_lane[g_nsky_lane++] = v3_lerp(a, b, d / MAX(l, 1e-3f));
            carry = fmodf(carry + l, 4.0f);
        }
        g_sky_lane[g_nsky_lane++] = pts[np - 1];
    }
    if (plat_getenv("BRW_SITES")) {
        f32 worst = -1e9f, wx = 0, wz = 0;
        for (int i = 0; i < g_nsky; i++) {
            f32 h = isl_h(g_sky[i].x - g_ic.x, g_sky[i].z - g_ic.z) - (g_sky[i].y - 0.8f);
            if (h > worst) worst = h, wx = g_sky[i].x, wz = g_sky[i].z;
        }
        LOG("sky ramp: %d pillars, %d lane samples, ground over the deck's underside by %.1f at most (at %.0f %.0f); heights roof %.1f, tower exit %.1f, foot %.1f",
            npil, g_nsky_lane, worst, wx, wz, g_sky[0].y, g_sky[g_nsky / 2].y, g_sky[g_nsky - 1].y);
        for (int i = 0; i < g_nsky; i += 10) LOG("sky ramp sample %d: %.0f %.1f %.0f (s %.0f, ground %.1f)", i, g_sky[i].x, g_sky[i].y, g_sky[i].z, g_sky_s[i], isl_h(g_sky[i].x - g_ic.x, g_sky[i].z - g_ic.z));
    }
}

/* (test, BRW_SITES) everything whose box reaches into the deck or its walls */
static void sky_check(void) {
    int n = 0;
    for (int k = 0; k < g_w->ninst; k++) {
        const WorldInst *in = &g_w->inst[k];
        const Model *m = in->model;
        if (!m || (m->name && (!strcmp(m->name, "sky ramp") || !strcmp(m->name, "car park house")))) continue;
        f32 mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
        for (int c = 0; c < 8; c++) {
            Vec3 v = m4_point(&in->xf, v3((c & 1) ? m->h->bmax[0] : m->h->bmin[0], (c & 2) ? m->h->bmax[1] : m->h->bmin[1], (c & 4) ? m->h->bmax[2] : m->h->bmin[2]));
            mn[0] = MIN(mn[0], v.x), mn[1] = MIN(mn[1], v.y), mn[2] = MIN(mn[2], v.z), mx[0] = MAX(mx[0], v.x), mx[1] = MAX(mx[1], v.y), mx[2] = MAX(mx[2], v.z);
        }
        if (mx[0] - mn[0] > 90.0f || mx[2] - mn[2] > 90.0f) continue; /* (the ground's tiles) */
        for (int i = 0; i < g_nsky; i++) {
            Vec3 q = g_sky[i];
            f32 dx = MAX(0.0f, MAX(mn[0] - q.x, q.x - mx[0])), dz = MAX(0.0f, MAX(mn[2] - q.z, q.z - mx[2]));
            if (dx * dx + dz * dz > (SKY_HW + 0.6f) * (SKY_HW + 0.6f) || mx[1] < q.y - 0.8f || mn[1] > q.y + PK_WALL) continue;
            LOG("sky ramp: in its way: %s box %.0f..%.0f %.0f..%.0f (y %.0f..%.0f), at sample %d (%.0f %.1f %.0f)", m->name ? m->name : "?", mn[0], mx[0], mn[2], mx[2], mn[1], mx[1], i, q.x, q.y, q.z);
            n++;
            break;
        }
    }
    for (int k = 0; k < g_w->ninst; k++) { /* (18-12 v3: and the DJ club's car bridge) */
        const WorldInst *in = &g_w->inst[k];
        const Model *m = in->model;
        if (!m || (m->name && (!strcmp(m->name, "car bridge") || !strcmp(m->name, "car park house")))) continue;
        f32 mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
        for (int c = 0; c < 8; c++) {
            Vec3 v = m4_point(&in->xf, v3((c & 1) ? m->h->bmax[0] : m->h->bmin[0], (c & 2) ? m->h->bmax[1] : m->h->bmin[1], (c & 4) ? m->h->bmax[2] : m->h->bmin[2]));
            mn[0] = MIN(mn[0], v.x), mn[1] = MIN(mn[1], v.y), mn[2] = MIN(mn[2], v.z), mx[0] = MAX(mx[0], v.x), mx[1] = MAX(mx[1], v.y), mx[2] = MAX(mx[2], v.z);
        }
        if (mx[0] - mn[0] > 90.0f || mx[2] - mn[2] > 90.0f) continue;
        int hit = 0;
        for (int d = 0; d < g_ndseg && !hit; d++)
            for (f32 t = 0; t <= 1.0f && !hit; t += 0.05f) {
                Vec3 q = v3_lerp(g_dseg[d].a, g_dseg[d].b, t);
                f32 dx = MAX(0.0f, MAX(mn[0] - q.x, q.x - mx[0])), dz = MAX(0.0f, MAX(mn[2] - q.z, q.z - mx[2]));
                if (dx * dx + dz * dz < g_dseg[d].hw * g_dseg[d].hw && mx[1] > q.y - 0.8f && mn[1] < q.y + PK_WALL) hit = 1;
            }
        if (hit) LOG("car bridge: in its way: %s box %.0f..%.0f %.0f..%.0f (y %.0f..%.0f)", m->name ? m->name : "?", mn[0], mx[0], mn[2], mx[2], mn[1], mx[1]), n++;
    }
    for (int k = 0; k < g_w->ncage; k++) {
        Vec3 c = g_w->cage[k];
        for (int i = 0; i < g_nsky; i++)
            if (v3_len(v3(c.x - g_sky[i].x, 0, c.z - g_sky[i].z)) < SKY_HW + 4.0f && c.y + 6.0f > g_sky[i].y - 1.0f) { LOG("sky ramp: in its way: cage %d", k); n++; break; }
    }
    LOG("sky ramp: %d things in its way", n);
}

/* 18-12 v3 (people walked inside the ramp): walking points under the deck where it is too low to walk under go
 * out to its side; where it lies level on the pavement they walk over it. (Moved, never removed: other things count them.) */
static void sky_walkers(void) {
    if (g_nsky < 20 || !g_w->walk) return;
    int moved = 0, over = 0;
    for (int w = 0; w < g_w->nwalk; w++) {
        Vec3 *p = &g_w->walk[w];
        if (p->y > 250.0f || p->y < -12.0f) continue; /* (the Ice Planet up in the sky, the space base down below) */
        for (int it = 0; it < 6; it++) {
            int hit = -1;
            f32 bd = 1e9f;
            for (int i = 0; i < g_nsky; i++) {
                f32 dx = p->x - g_sky[i].x, dz = p->z - g_sky[i].z, d2 = dx * dx + dz * dz;
                if (d2 < (SKY_HW + 1.0f) * (SKY_HW + 1.0f) && d2 < bd) bd = d2, hit = i;
            }
            if (hit < 0) break;
            f32 y = g_sky[hit].y, g = p->y - 0.3f;
            if (y - g > 7.0f) break;                              /* (high enough to walk under) */
            if (y - g < 0.7f) { p->y = y + 0.3f, over++; break; } /* (level on the pavement: over it) */
            int a = hit > 0 ? hit - 1 : 0, b = hit + 1 < g_nsky ? hit + 1 : hit;
            Vec3 t = v3_norm(v3(g_sky[b].x - g_sky[a].x, 0, g_sky[b].z - g_sky[a].z)), n = v3(-t.z, 0, t.x);
            f32 off = (p->x - g_sky[hit].x) * n.x + (p->z - g_sky[hit].z) * n.z, side = off < 0 ? -1.0f : 1.0f;
            p->x = g_sky[hit].x + n.x * side * (SKY_HW + 1.8f) + t.x * ((p->x - g_sky[hit].x) * t.x + (p->z - g_sky[hit].z) * t.z);
            p->z = g_sky[hit].z + n.z * side * (SKY_HW + 1.8f) + t.z * ((p->x - g_sky[hit].x) * t.x + (p->z - g_sky[hit].z) * t.z);
            p->y = isl_h(p->x - g_ic.x, p->z - g_ic.z) + 0.3f;
            if (!it) moved++;
        }
    }
    if (plat_getenv("BRW_SITES")) LOG("sky ramp: %d walking points moved out from under it, %d walk over its foot", moved, over);
}
