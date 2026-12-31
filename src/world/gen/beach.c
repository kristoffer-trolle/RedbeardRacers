/* The beaches: a wide sandy shore that slopes down into the sea, from the volcano round to just before the knights' castle, and
 * from just after the castle round to just before the harbour (none across the inlet); behind the volcano it goes on to the ships. Included by worldgen.c.
 * Made on the finished height field: for every angle round the island's centre the old shore is found, and the sand is laid from
 * there BCH_W further out (never lower than the ground that was there). The rest of the island keeps its rnd() sequence: the
 * scattering loops decide by the old heights (g_hold, bch_old) and place_model lifts what stands on the raised sand.
 * On it, with their own hash: towels, parasols, tables and chairs, sand castles, balls and the people; and a lane without
 * paving for people walking along. The upper edge and the water's edge stay clear to drive on. */
#define BCH_N 720           /* angles */
#define BCH_TOP 3.3f        /* the sand's top level (where it meets the grass) */
#define BCH_W 56.0f         /* from the old shore's top out to the new water line */
#define BCH_WALK 0.2f       /* the walking lane: this far down the slope (0 = the top, 1 = the water line) */
#define BCH_END 157.0f      /* degrees: the end by the harbour */
#define BCH_SPLIT 239        /* the angle's index from where the stretch behind the volcano has a stall and things of its own */
static f32 g_brc[BCH_N], g_br1[BCH_N], g_bw[BCH_N]; /* per angle: the sand's top edge, the water line, how much beach (0..1) */

static f32 bch_lerp(const f32 *t, f32 a) {
    f32 q = a / 6.2831853f * BCH_N;
    q -= floorf(q / BCH_N) * BCH_N;
    int i = (int)q % BCH_N;
    return t[i] + (t[(i + 1) % BCH_N] - t[i]) * (q - floorf(q));
}
/* how far down the beach a point is (0 = the top edge, 1 = the water line); -9 = not on it */
static f32 bch_t(f32 x, f32 z) {
    f32 a = atan2f(z, x), r = sqrtf(x * x + z * z);
    if (bch_lerp(g_bw, a) < 0.25f) return -9.0f;
    f32 c = bch_lerp(g_brc, a), e = bch_lerp(g_br1, a);
    return r < c - 6.0f || e < c + 4.0f ? -9.0f : (r - c) / (e - c);
}
static f32 bch_lift(f32 x, f32 z) { /* (new height - old) */
    if (!g_hold || !g_bch_old) return 0;
    HeightField f = {-ISL_HALF, -ISL_HALF, ISL_CELL, ISL_N, ISL_N, g_hd, NULL}, o = f;
    o.h = g_hold;
    return hf_get(&f, x, z) - hf_get(&o, x, z);
}
static f32 bch_ramp(f32 d, f32 a0, f32 a1, f32 fade) { /* 1 inside a0..a1 (degrees), 0 'fade' outside */
    return MIN(smooth01((d - a0) / fade), smooth01((a1 - d) / fade));
}

static void bch_shape(const Site *s, int ns) {
    static f32 rc[BCH_N], rw[BCH_N];
    memset(g_bw, 0, sizeof g_bw);
    g_hold = (f32 *)malloc(sizeof(f32) * ISL_N * ISL_N);
    if (!g_hold) { LOG("beach: no memory"); return; }
    memcpy(g_hold, g_hd, sizeof(f32) * ISL_N * ISL_N);
    for (int i = 0; i < BCH_N; i++) {
        f32 a = i * 6.2831853f / BCH_N, ca = cosf(a), sa = sinf(a), r = ISL_HALF * 1.4f, d = i * 360.0f / BCH_N;
        while (r > 300.0f && isl_h(ca * r, sa * r) < BCH_TOP) r -= 1.0f;
        rc[i] = r;
        f32 w = r;
        while (w < r + 45.0f && isl_h(ca * w, sa * w) > -0.6f) w += 1.0f; /* (at most: a sandbar out to an islet) */
        rw[i] = w;
        /* angles clockwise seen from above, 0 = east (the castle), 90 = the desert town's side */
        f32 k = MAX(bch_ramp(d, 30.0f, BCH_END, 10.0f), bch_ramp(d, 198.0f, 340.0f, 9.0f));
        k *= 1.0f - bch_ramp(d, 257.0f, 288.0f, 8.0f); /* the inlet with the bridge, Ben Gunn's island close by */
        g_bw[i] = k;
    }
    for (int i = 0; i < BCH_N; i++) { /* smoothed: the shore is wiggly */
        f32 sc = 0, sw = 0, ws = 0;
        for (int k = -7; k <= 7; k++) {
            int j = (i + k + BCH_N) % BCH_N;
            f32 g = (8.0f - fabsf((f32)k)) * (g_bw[j] > 0 ? 1.0f : 0.05f);
            sc += rc[j] * g, sw += rw[j] * g, ws += g;
        }
        f32 a = i * 6.2831853f / BCH_N, edge = 606.0f / MAX(fabsf(cosf(a)), fabsf(sinf(a))); /* (the height field's edge) */
        g_brc[i] = sc / ws;
        f32 full = MIN(MAX(g_brc[i] + BCH_W, sw / ws + 26.0f), edge), old = sw / ws;
        g_br1[i] = MAX(old, old + (full - old) * g_bw[i]);
    }
    int raised = 0;
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N; ix++) {
            f32 x = -ISL_HALF + ix * ISL_CELL, z = -ISL_HALF + iz * ISL_CELL, a = atan2f(z, x), r = sqrtf(x * x + z * z);
            f32 w = bch_lerp(g_bw, a), c = bch_lerp(g_brc, a), e = bch_lerp(g_br1, a);
            int k = hf_index(ix, iz);
            if (w <= 0.01f || r < c - 16.0f || g_rd[k] < ROAD_HW + 9.0f || g_roof[k] || g_tcut[k] || g_ugm[k]) continue;
            f32 near = 1.0f; /* houses near the shore keep the ground they stand on */
            for (int q = 0; q < ns; q++) near = MIN(near, smooth01((MAX(fabsf(s[q].x - x) - s[q].hx, fabsf(s[q].z - z) - s[q].hz) - 3.0f) / 9.0f));
            f32 h = r <= e ? BCH_TOP * MIN(1.0f, (e - r) / MAX(e - c, 1.0f)) : -(r - e) * 0.11f;
            h -= 0.6f * CLAMP((r - c) / MAX(e - c, 1.0f), 0.0f, 1.0f); /* (the sea lies at -0.6) */
            if (h > g_hd[k]) {
                g_hd[k] += (h - g_hd[k]) * near;
                raised++;
            }
            f32 in = c - 7.0f + 5.0f * sinf(a * 41.0f) + 3.0f * sinf(a * 97.0f); /* the edge to the grass: wobbly */
            if (r > in && w > 0.25f && near > 0.2f) g_sandm[k] = 1;
        }
    if (plat_getenv("BRW_SITES")) LOG("beach: %d points of the ground raised", raised);
}

/* the furniture: built before the island (no MeshBuilder open) */
static Model *g_bch_stand, *g_bch_guns;
static Model *g_bch_towel[4], *g_bch_para[4], *g_bch_castle, *g_bch_ball;
static void bch_models(Arena *a) {
    static const u32 col[4] = {0xA8261C, 0x24508C, 0xD9A52B, 0xD070A0};
    MeshBuilder mb;
    for (int t = 0; t < 4; t++) {
        mb_begin(&mb, a, 6.0f); /* a towel along x, 7 long: striped */
        for (int k = 0; k < 7; k++) mb_box(&mb, v3(-3.5f + k, -0.3f, -1.6f), v3(-2.5f + k, 0.14f, 1.6f), (k & 1) ? 0xE8E6DC : col[t]);
        g_bch_towel[t] = mb_finish(&mb, "beach towel");
        mb_begin(&mb, a, 10.0f); /* a parasol: an eight-sided top in two colours */
        rod(&mb, v3(0, -0.4f, 0), v3(0, 8.3f, 0), 0.14f, 0.11f, 6, 0xD0CEC4);
        for (int k = 0; k < 8; k++) {
            f32 a0 = k * 0.7853982f, a1 = a0 + 0.7853982f, R = 4.6f;
            Vec3 c = v3(0, 7.9f, 0), p = v3(cosf(a0) * R, 6.3f, sinf(a0) * R), q = v3(cosf(a1) * R, 6.3f, sinf(a1) * R);
            u32 cc = (k & 1) ? 0xE8E6DC : col[t], dk = mul_rgb(cc, 170, 170, 180), ct[3] = {cc, cc, cc}, cb[3] = {dk, dk, dk};
            f32 uv[6] = {0};
            Vec3 up[3] = {c, q, p}, dn[3] = {c, p, q};
            mb_tri(&mb, up, uv, ct), mb_tri(&mb, dn, uv, cb);
        }
        g_bch_para[t] = mb_finish(&mb, "beach parasol");
    }
    mb_begin(&mb, a, 12.0f); /* an ice cream stand: a striped counter along z (the customers at -x), the tubs, cones, a big cone on a pole */
    for (int k = 0; k < 8; k++) mb_box(&mb, v3(-1.25f, -0.8f, -4.0f + k), v3(1.25f, 2.7f, -3.0f + k), (k & 1) ? 0xE8E6DC : 0xD070A0);
    mb_box(&mb, v3(-1.5f, 2.7f, -4.2f), v3(1.5f, 2.95f, 4.2f), 0xE8E6DC);
    static const u32 tub[4] = {0xFF8AC0, 0xFFF4D8, 0x6a3c20, 0x8ae0b0};
    for (int k = 0; k < 4; k++) {
        f32 z = -3.2f + 1.45f * k;
        mb_box(&mb, v3(-0.75f, 2.95f, z - 0.6f), v3(0.75f, 3.25f, z + 0.6f), 0xb8c0c8);
        for (int q = 0; q < 3; q++) sh_ball(&mb, v3(-0.4f + 0.4f * q, 3.25f + 0.1f * (q & 1), z + (q & 1 ? 0.15f : -0.1f)), 0.34f, 0.3f, 7, tub[k]);
    }
    for (int k = 0; k < 3; k++) { /* cones in a rack */
        f32 z = 2.7f + 0.55f * k;
        turned_at(&mb, v3(0, 2.95f, z), 6, 0.06f, 0.2f, 0.65f, 0xC8924C, 1);
        if (k == 1) sh_ball(&mb, v3(0, 3.72f, z), 0.26f, 0.24f, 7, tub[0]);
    }
    rod(&mb, v3(-0.95f, -0.8f, 4.55f), v3(-0.95f, 6.3f, 4.55f), 0.16f, 0.16f, 6, 0xD0CEC4);
    sh_ice_cream(&mb, v3(-0.95f, 6.0f, 4.55f), 2.7f);
    g_bch_stand = mb_finish(&mb, "ice cream stand");
    mb_begin(&mb, a, 14.0f); /* a gun stall, like the market's: a counter along z (the customers at -x), posts, a striped awning, guns laid out, a sign */
    mb_box(&mb, v3(-2.0f, -0.8f, -5), v3(1.6f, 3.0f, 5), 0x8a6038);
    mb_box(&mb, v3(-2.2f, 3.0f, -5.2f), v3(1.8f, 3.3f, 5.2f), 0xc8a070);
    for (int p = 0; p < 4; p++) {
        f32 px = (p & 1) ? 1.7f : -2.1f, pz = (p & 2) ? 4.9f : -4.9f;
        turned_at(&mb, v3(px, -0.8f, pz), 7, 0.36f, 0.28f, 8.8f, 0x5E3F26, 1);
    }
    static const u32 cloth_c[2] = {0x262a30, 0xE8E6DC};
    awning(&mb, v3(3.0f, 9.0f, -5.6f), v3(0, 0, 11.2f), v3(-6.4f, -1.6f, 0), 7, cloth_c, 2);
    for (int k = 0; k < 4; k++) { /* pistols and long guns */
        f32 z = -3.8f + 2.4f * k, l = (k & 1) ? 1.5f : 0.7f;
        rod(&mb, v3(-0.2f, 3.44f, z + l), v3(-0.2f, 3.44f, z - l), 0.17f, 0.12f, 7, 0x3A3C3E);
        rod(&mb, v3(-0.2f, 3.42f, z + l - 0.1f), v3(-0.9f, 3.42f, z + l + 0.25f), 0.17f, 0.2f, 6, 0x744C28);
        if (k & 1) rod(&mb, v3(-0.2f, 3.42f, z + l), v3(-0.2f, 3.42f, z - 0.2f), 0.2f, 0.16f, 6, 0x744C28), rod(&mb, v3(-0.2f, 3.44f, z - l), v3(-0.2f, 3.44f, z - l - 0.25f), 0.12f, 0.24f, 7, 0xC79A3A);
    }
    mb_box(&mb, v3(-2.6f, 8.2f, -3.8f), v3(-2.2f, 12.0f, 3.8f), 0x5a3a20);
    art_decal(&mb, ART_WEAPONS, v3(-2.64f, 10.1f, 0), v3(0, 0, 1), 7.0f, 3.5f);
    g_bch_guns = mb_finish(&mb, "beach gun stall");
    mb_begin(&mb, a, 6.0f); /* a sand castle with a little flag */
    const u32 S = 0xE0C080, D = 0xC8A468;
    mb_box(&mb, v3(-1.9f, -0.4f, -1.9f), v3(1.9f, 0.7f, 1.9f), D);
    turned_at(&mb, v3(0, -0.4f, 0), 8, 2.9f, 2.3f, 0.9f, D, 1); /* heaped sand, a wall, four bucket towers, a keep */
    mb_box(&mb, v3(-1.5f, 0.3f, -1.5f), v3(1.5f, 1.15f, 1.5f), S);
    for (int k = 0; k < 5; k++) {
        f32 x = k == 4 ? 0 : (k & 1) ? 1.5f : -1.5f, z = k == 4 ? 0 : (k & 2) ? 1.5f : -1.5f, h = k == 4 ? 2.6f : 1.6f, r = k == 4 ? 0.95f : 0.68f;
        turned_at(&mb, v3(x, 0.2f, z), 8, r, r * 0.82f, h - 0.2f, S, 1);
        for (int q = 0; q < 4; q++) { /* its crenels */
            f32 an = 1.5708f * q + 0.785f;
            turned_at(&mb, v3(x + cosf(an) * r * 0.62f, h - 0.02f, z + sinf(an) * r * 0.62f), 4, r * 0.24f, r * 0.2f, 0.26f, D, 1);
        }
    }
    mb_quad(&mb, v3(-0.3f, 0.35f, -1.52f), v3(-0.3f, 0.95f, -1.52f), v3(0.3f, 0.95f, -1.52f), v3(0.3f, 0.35f, -1.52f), 0x6E5836, 1.0f); /* the gate */
    rod(&mb, v3(0, 2.6f, 0), v3(0, 4.0f, 0), 0.05f, 0.04f, 5, 0x5E3F26);
    static const f32 fg[3][2] = {{0.04f, 3.3f}, {1.1f, 3.62f}, {0.04f, 3.95f}};
    sh_prof(&mb, fg, 3, -0.03f, 0.03f, 0xA8261C, 0);
    g_bch_castle = mb_finish(&mb, "sand castle");
    mb_begin(&mb, a, 3.0f); /* a beach ball */
    static const u32 bc[6] = {0xA8261C, 0xE8E6DC, 0x24508C, 0xE8E6DC, 0xD9A52B, 0xE8E6DC};
    for (int k = 0; k < 6; k++)
        for (int j = 0; j < 4; j++) {
            f32 a0 = k * 1.0471976f, a1 = a0 + 1.0471976f, b0 = -1.5707963f + j * 0.7853982f, b1 = b0 + 0.7853982f, R = 1.0f;
            Vec3 p[4] = {v3(cosf(b0) * cosf(a0) * R, R + sinf(b0) * R, cosf(b0) * sinf(a0) * R), v3(cosf(b1) * cosf(a0) * R, R + sinf(b1) * R, cosf(b1) * sinf(a0) * R),
                         v3(cosf(b1) * cosf(a1) * R, R + sinf(b1) * R, cosf(b1) * sinf(a1) * R), v3(cosf(b0) * cosf(a1) * R, R + sinf(b0) * R, cosf(b0) * sinf(a1) * R)};
            u32 c = j < 2 ? mul_rgb(bc[k], 200, 200, 210) : bc[k], c4[4] = {c, c, c, c};
            f32 uv[8] = {0};
            mb_quad4(&mb, p, uv, c4);
        }
    g_bch_ball = mb_finish(&mb, "beach ball");
}

static u32 g_bhs;
static f32 bch_rnd(void) { g_bhs ^= g_bhs << 13, g_bhs ^= g_bhs >> 17, g_bhs ^= g_bhs << 5; return (f32)(g_bhs & 0xffffff) / 16777216.0f; }
/* the frame of a group: its centre on the sand, local +x out to sea; every piece at the ground's own height */
static struct { f32 x, z, ca, sa; } g_bf;
static Vec3 bch_at(f32 lx, f32 lz) {
    f32 x = g_bf.x + g_bf.ca * lx - g_bf.sa * lz, z = g_bf.z + g_bf.sa * lx + g_bf.ca * lz;
    return v3(g_ic.x + x, isl_h(x, z), g_ic.z + z);
}
static void bch_piece(Model *m, f32 lx, f32 lz, f32 dx, f32 dz, f32 half, f32 h, f32 r) { /* its local +x turned to (dx, dz) */
    if (!m || g_w->nbrk >= 1590 || g_w->ninst >= MAX_INST - 50) return;
    Vec3 p = bch_at(lx, lz);
    f32 wx = g_bf.ca * dx - g_bf.sa * dz, wz = g_bf.sa * dx + g_bf.ca * dz;
    Mat4 xf = {{wx, 0, wz, 0, 0, 1, 0, 0, -wz, 0, wx, 0, p.x, p.y, p.z, 1}};
    if (r > 0) brk_begin();
    add_inst(m, xf, v3_add(p, v3(0, 1.5f, 0)), 5.0f);
    if (half > 0) cbox(v3(p.x - half, p.y, p.z - half), v3(p.x + half, p.y + h, p.z + half));
    if (r > 0) brk_end(r);
}
static void bch_person(f32 lx, f32 lz, f32 up, f32 dx, f32 dz, int pose) { /* pose: 0 on a chair, 2 on the ground, 3 on the back */
    Vec3 p = bch_at(lx, lz);
    if (g_w->nposts >= MAX_POSTS - 4) return;
    add_post(v3(p.x, p.y + up, p.z), g_bf.ca * dx - g_bf.sa * dz, g_bf.sa * dx + g_bf.ca * dz, POST_SEAT, 1, 0);
    g_w->posts[g_w->nposts - 1].armed = (u8)pose; /* (a seat's: how he sits) */
    g_w->posts[g_w->nposts - 1].pad = 8; /* (a bather: peds.c) */
}
/* a small gun stall a little way along the beach from the ice cream: the seller has the street sellers' menu */
static Vec3 g_bch_gp[4];
static int g_nbch_g;
static void bch_gun_stall(const Site *s, int ns, int a0, int len, Vec3 ice) {
    for (int q = 0; q < len && g_nbch_g < 4; q++) {
        int i = (a0 + len / 2 + ((q & 1) ? 1 : -1) * ((q + 1) / 2) + BCH_N) % BCH_N;
        f32 a = i * 6.2831853f / BCH_N, r = g_brc[i] + (g_br1[i] - g_brc[i]) * 0.42f, x = cosf(a) * r, z = sinf(a) * r, h = isl_h(x, z);
        if (g_bw[i] < 0.75f || h < 0.6f || h > BCH_TOP + 0.4f || !site_free(s, ns, x, z, 12.0f) || road_dist(x, z) < ROAD_HW + 16.0f) continue;
        if (v3_dist2_xz(v3(g_ic.x + x, 0, g_ic.z + z), ice) < 34.0f * 34.0f) continue;
        g_bf.x = x, g_bf.z = z, g_bf.ca = cosf(a), g_bf.sa = sinf(a);
        bch_piece(g_bch_guns, 0, 0, 1, 0, 0, 0, 0);
        for (int c = -1; c <= 1; c++) { Vec3 p = bch_at(-0.2f, c * 3.4f); cbox(v3(p.x - 1.7f, p.y - 0.5f, p.z - 1.7f), v3(p.x + 1.7f, p.y + 3.3f, p.z + 1.7f)); }
        Vec3 p = bch_at(3.4f, 0);
        if (g_w->nposts < MAX_POSTS - 4) add_post(v3(p.x, p.y + 0.2f, p.z), -g_bf.ca, -g_bf.sa, POST_VENDOR, 1, 0);
        if (g_w->ncustom < MAX_CUSTOM) {
            __typeof__(g_w->custom[0]) *cu = &g_w->custom[g_w->ncustom++];
            cu->kind = CUST_GUN, cu->front = cu->door = bch_at(-9.0f, 0), cu->in = bch_at(-4.0f, 1.8f), cu->till = p;
        }
        g_bch_gp[g_nbch_g++] = bch_at(0, 0);
        if (plat_getenv("BRW_SITES")) LOG("beach gun stall %d: at %.1f %.1f %.1f, faces %.2f %.2f", g_nbch_g - 1, g_bch_gp[g_nbch_g - 1].x, g_bch_gp[g_nbch_g - 1].y, g_bch_gp[g_nbch_g - 1].z, -g_bf.ca, -g_bf.sa);
        return;
    }
}
/* an ice cream stand on every beach, nearest its middle where there is room: the counter towards the land (the walking lane), the seller behind it */
static void bch_stands(const Site *s, int ns) {
    g_w->nice = g_nbch_g = 0;
    int i0 = 0;
    while (i0 < BCH_N && g_bw[i0] >= 0.75f) i0++; /* (start between two beaches) */
    for (int k = 0; k < BCH_N; k++) {
        int len = 0, a0 = (i0 + k) % BCH_N, done = 0;
        while (len < BCH_N && g_bw[(a0 + len) % BCH_N] >= 0.75f && !(len && (a0 + len) % BCH_N == BCH_SPLIT)) len++;
        for (int q = 0; q < len && !done && len > 20 && g_w->nice < 4; q++) {
            int i = (a0 + len / 2 + ((q & 1) ? 1 : -1) * ((q + 1) / 2) + BCH_N) % BCH_N;
            f32 a = i * 6.2831853f / BCH_N, r = g_brc[i] + (g_br1[i] - g_brc[i]) * 0.42f, x = cosf(a) * r, z = sinf(a) * r, h = isl_h(x, z);
            if (g_bw[i] < 0.75f || h < 0.6f || h > BCH_TOP + 0.4f || !site_free(s, ns, x, z, 12.0f) || road_dist(x, z) < ROAD_HW + 16.0f) continue;
            g_bf.x = x, g_bf.z = z, g_bf.ca = cosf(a), g_bf.sa = sinf(a);
            bch_piece(g_bch_stand, 0, 0, 1, 0, 0, 0, 0);
            for (int c = -1; c <= 1; c++) { Vec3 p = bch_at(0, c * 2.7f); cbox(v3(p.x - 1.35f, p.y - 0.5f, p.z - 1.35f), v3(p.x + 1.35f, p.y + 3.0f, p.z + 1.35f)); }
            bch_piece(g_bch_para[3], 3.6f, -2.6f, 1, 0, 0.3f, 6.0f, 1.8f);
            Vec3 p = bch_at(3.2f, 0);
            if (g_w->nposts < MAX_POSTS - 4) add_post(v3(p.x, p.y + 0.2f, p.z), -g_bf.ca, -g_bf.sa, POST_CUSTOMER, 1, 0);
            g_w->ice_p[g_w->nice] = bch_at(-3.2f, 0);
            if (plat_getenv("BRW_SITES")) LOG("ice cream stand %d: buy at %.1f %.1f %.1f, faces %.2f %.2f", g_w->nice, g_w->ice_p[g_w->nice].x, g_w->ice_p[g_w->nice].y, g_w->ice_p[g_w->nice].z, -g_bf.ca, -g_bf.sa);
            if (g_w->ncustom < MAX_CUSTOM) {
                __typeof__(g_w->custom[0]) *cu = &g_w->custom[g_w->ncustom++];
                cu->kind = CUST_ICE, cu->front = cu->door = bch_at(-8.0f, 0), cu->in = bch_at(-3.4f, 1.6f), cu->till = p;
            }
            g_w->nice++, done = 1;
        }
        if (done) bch_gun_stall(s, ns, a0, len, g_w->ice_p[g_w->nice - 1]);
        k += (a0 + len) % BCH_N == BCH_SPLIT ? len - 1 : len; /* (no gap there) */
    }
}
static void bch_life(const Site *s, int ns) {
    bch_stands(s, ns);
    int groups = 0, np = g_w->nposts, ni = g_w->ninst, last = -1;
    f32 lx = 1e9f, lz = 1e9f;
    g_bhs = 0xbeac4u;
    const int nnew = (int)(BCH_END * BCH_N / 360.0f) - BCH_SPLIT;
    for (int n = 0; n < BCH_N; n++) { /* (the newer stretch last: the others' things stay as they are) */
        int i = n < BCH_SPLIT ? n : n < BCH_N - nnew ? n + nnew : n - (BCH_N - nnew) + BCH_SPLIT;
        if (g_bw[i] < 0.75f) continue;
        f32 a = i * 6.2831853f / BCH_N, t = 0.46f + 0.24f * bch_rnd(), r = g_brc[i] + (g_br1[i] - g_brc[i]) * t;
        f32 x = cosf(a) * r, z = sinf(a) * r, h = isl_h(x, z), gap = 19.0f + 12.0f * bch_rnd();
        if ((x - lx) * (x - lx) + (z - lz) * (z - lz) < gap * gap) continue;
        if (h < 0.2f || h > BCH_TOP + 0.4f || !site_free(s, ns, x, z, 9.0f) || road_dist(x, z) < ROAD_HW + 14.0f) continue;
        lx = x, lz = z;
        int stand = 0;
        for (int q = 0; q < g_w->nice; q++) stand |= v3_dist2_xz(g_w->ice_p[q], v3(g_ic.x + x, 0, g_ic.z + z)) < 15.0f * 15.0f;
        for (int q = 0; q < g_nbch_g; q++) stand |= v3_dist2_xz(g_bch_gp[q], v3(g_ic.x + x, 0, g_ic.z + z)) < 17.0f * 17.0f;
        if (stand) continue;
        g_bf.x = x, g_bf.z = z, g_bf.ca = cosf(a), g_bf.sa = sinf(a);
        int c = (int)(bch_rnd() * 4) & 3, k = (int)(bch_rnd() * 10);
        if (k == last) k = (k + 3) % 10;
        last = k;
        if (k <= 2) { /* one lying on a towel, feet towards the sea */
            bch_piece(g_bch_towel[c], 0, 0, 1, 0, 0, 0, 0);
            bch_person(1.6f, 0, 0.15f, 1, 0, 3);
        } else if (k <= 5) { /* a parasol, two towels: one lying, one sitting */
            bch_piece(g_bch_para[c], -1.0f, 0, 1, 0, 0.3f, 6.0f, 1.8f);
            bch_piece(g_bch_towel[(c + 1) & 3], 0, -2.6f, 1, 0, 0, 0, 0);
            bch_piece(g_bch_towel[(c + 2) & 3], 0, 2.6f, 1, 0, 0, 0, 0);
            bch_person(1.6f, -2.6f, 0.15f, 1, 0, 3);
            bch_person(-0.6f, 2.6f, 0.15f, 1, 0, 2);
        } else if (k <= 7) { /* a table with a parasol, chairs round it */
            bch_piece(g_cafe_table[c], 0, 0, 1, 0, 1.6f, 2.6f, 2.2f);
            for (int q = 0; q < 4; q++) {
                f32 dx = q == 0 ? -1 : q == 1 ? 1 : 0, dz = q == 2 ? -1 : q == 3 ? 1 : 0;
                bch_piece(g_cafe_chair, dx * 2.9f, dz * 2.9f, dx, dz, 0, 0, 1.4f);
                if (q != (c & 3)) bch_person(dx * 2.9f, dz * 2.9f, 1.8f, -dx, -dz, 0);
            }
        } else { /* a sand castle being built, a ball */
            bch_piece(g_bch_castle, 1.5f, 0, 1, 0, 0, 0, 2.2f);
            bch_person(-2.8f, 0.6f, 0.05f, 1, 0, 2);
            if (k == 9) bch_person(1.2f, 4.4f, 0.05f, 0, -1, 2);
            bch_piece(g_bch_ball, -1.0f, -4.5f, 1, 0, 0, 0, 1.4f);
        }
        groups++;
    }
    if (plat_getenv("BRW_SITES")) LOG("beach: %d groups, %d people, %d things (posts %d of %d, places to shop %d of %d)", groups, g_w->nposts - np, g_w->ninst - ni, g_w->nposts, MAX_POSTS, g_w->ncustom, MAX_CUSTOM);
}

/* the walking lane along the sand (nothing drawn), its ends joined to the nearest other lane */
static void bch_join(Vec3 p) {
    int best = -1, nw = g_w->nwalk;
    f32 bd = 110.0f * 110.0f;
    for (int j = 0; j < nw; j++) {
        f32 dx = g_w->walk[j].x - p.x, dz = g_w->walk[j].z - p.z, d = dx * dx + dz * dz;
        if (d < bd && bch_t(g_w->walk[j].x - g_ic.x, g_w->walk[j].z - g_ic.z) < -1.0f && fabsf(g_w->walk[j].y - p.y) < 12.0f) bd = d, best = j;
    }
    if (best < 0) return;
    Vec3 q = g_w->walk[best];
    int n = (int)(sqrtf(bd) / 5.0f) + 1;
    for (int k = 0; k <= n; k++) if (isl_h(p.x + (q.x - p.x) * k / n - g_ic.x, p.z + (q.z - p.z) * k / n - g_ic.z) < 0.3f) return; /* (not through the water) */
    if (g_w->nwalk + n + 2 >= MAX_WALK) return;
    for (int k = 0; k <= n; k++) {
        Vec3 v = v3_lerp(p, q, (f32)k / n);
        if (k < n) v.y = isl_h(v.x - g_ic.x, v.z - g_ic.z) + 0.3f;
        g_w->walk[g_w->nwalk] = v, g_w->walk_brk[g_w->nwalk++] = k == n;
    }
}
static void bch_lane(void) {
    if (!g_w->walk || !g_w->walk_brk) return;
    for (int i = 0; i < g_w->nwalk; i++) { /* the lanes laid over the old shore: up onto the sand */
        f32 x = g_w->walk[i].x - g_ic.x, z = g_w->walk[i].z - g_ic.z;
        if (bch_t(x, z) > -1.0f) g_w->walk[i].y = MAX(g_w->walk[i].y, isl_h(x, z) + 0.3f);
    }
    Vec3 end[8];
    int ne = 0, on = 0, n0 = g_w->nwalk;
    if (n0) g_w->walk_brk[n0 - 1] = 1;
    for (int i = 0; i <= BCH_N; i++) {
        int k = i % BCH_N;
        f32 a = k * 6.2831853f / BCH_N, r = g_brc[k] + (g_br1[k] - g_brc[k]) * BCH_WALK, x = cosf(a) * r, z = sinf(a) * r;
        int ok = i < BCH_N && g_bw[k] > 0.45f && isl_h(x, z) > 0.3f && g_w->nwalk + 2 < MAX_WALK;
        if (ok) {
            Vec3 p = v3(g_ic.x + x, isl_h(x, z) + 0.3f, g_ic.z + z);
            if (!on && ne < 8) end[ne++] = p;
            g_w->walk[g_w->nwalk] = p, g_w->walk_brk[g_w->nwalk++] = 0;
        } else if (on) {
            g_w->walk_brk[g_w->nwalk - 1] = 1;
            if (ne < 8) end[ne++] = g_w->walk[g_w->nwalk - 1];
        }
        on = ok;
    }
    int lane = g_w->nwalk - n0;
    int old = 0;
    memset(g_w->bch_on, 0, sizeof g_w->bch_on);
    for (int i = 0; i < g_w->nwalk; i++) /* the new lane, and the old lanes where they lie on the sand */
        if (i >= n0 || (g_w->walk[i].y > -5.0f && g_w->walk[i].y < 12.0f && bch_t(g_w->walk[i].x - g_ic.x, g_w->walk[i].z - g_ic.z) > 0.03f))
            g_w->bch_on[i >> 3] |= (u8)(1 << (i & 7)), old += i < n0;
    for (int k = 0; k < ne; k++) bch_join(end[k]);
    if (plat_getenv("BRW_SITES")) {
        LOG("beach: %d lane points, %d to join it (%d in all of %d), %d old ones on the sand", lane, g_w->nwalk - n0 - lane, g_w->nwalk, MAX_WALK, old);
        for (int k = 0; k < ne; k++) LOG("beach: lane end %d at %.0f %.0f", k, end[k].x, end[k].z);
    }
}
