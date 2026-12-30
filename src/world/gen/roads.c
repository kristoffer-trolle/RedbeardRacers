/* Part of worldgen.c - included there, one translation unit (it shares the generator's state and helpers).
 * Roads: Catmull-Rom paths, heights, junction clipping (JClip), carving the terrain, the terrain tiles with baked sun,
 * the road meshes with pavements, kerbs, bridges and tunnels, net fences and the sea. */

/* Catmull-Rom through hand-placed waypoints (island-local), sampled every ~4 units */
static void path_add(const f32 (*wp)[2], int n, int loop) {
    int segs = loop ? n : n - 1, pid = g_npaths < 16 ? g_npaths++ : 15;
    g_pfirst[pid] = g_npath;
    for (int i = 0; i < segs; i++) {
        const f32 *p0 = wp[(i - 1 + n) % n], *p1 = wp[i], *p2 = wp[(i + 1) % n], *p3 = wp[(i + 2) % n];
        if (!loop) {
            p0 = wp[i > 0 ? i - 1 : 0];
            p3 = wp[i + 2 < n ? i + 2 : n - 1];
        }
        f32 len = sqrtf((p2[0] - p1[0]) * (p2[0] - p1[0]) + (p2[1] - p1[1]) * (p2[1] - p1[1]));
        int k = MAX(2, (int)(len / 4.0f));
        k = MAX(2, (int)(len * KS / 4.0f));
        for (int j = 0; j < k && g_npath < MAX_PATH; j++) {
            f32 t = (f32)j / k, t2 = t * t, t3 = t2 * t;
            f32 x = 0.5f * ((2 * p1[0]) + (-p0[0] + p2[0]) * t + (2 * p0[0] - 5 * p1[0] + 4 * p2[0] - p3[0]) * t2 +
                            (-p0[0] + 3 * p1[0] - 3 * p2[0] + p3[0]) * t3);
            f32 z = 0.5f * ((2 * p1[1]) + (-p0[1] + p2[1]) * t + (2 * p0[1] - 5 * p1[1] + 4 * p2[1] - p3[1]) * t2 +
                            (-p0[1] + 3 * p1[1] - 3 * p2[1] + p3[1]) * t3);
            g_path[g_npath].x = x * KS; /* design space -> island */
            g_path[g_npath].z = z * KS;
            g_path[g_npath].tunnel = g_path[g_npath].board = 0;
            g_path[g_npath].pid = pid;
            g_npath++;
        }
    }
    g_pcount[pid] = g_npath - g_pfirst[pid];
}

/* 1 if a sample of ANOTHER road (or a far-away part of the same one) is within rad of (x,z):
 * used at junctions (no kerb / fence across the mouth of a side road) */
static int other_road(f32 x, f32 z, int self, f32 rad) {
    int pid = g_path[self].pid, n = g_pcount[pid];
    for (int i = 0; i < g_npath; i++) {
        if (g_path[i].pid == pid) {
            int d = abs(i - self);
            if (d < 25 || d > n - 25) continue;
        }
        f32 dx = g_path[i].x - x, dz = g_path[i].z - z;
        if (dx * dx + dz * dz < rad * rad) return 1;
    }
    return 0;
}

/* like other_road, but only roads with a lower id (the main road of a junction / crossing): of two
 * crossing streets one draws the crossing, the other leaves it out (no grass hole in X-junctions) */
static int other_road_below(f32 x, f32 z, int self, f32 rad) {
    int pid = g_path[self].pid;
    for (int i = 0; i < g_npath; i++) {
        if (g_path[i].pid >= pid) continue;
        f32 dx = g_path[i].x - x, dz = g_path[i].z - z;
        if (dx * dx + dz * dz < rad * rad) return 1;
    }
    return 0;
}

static int g_junc[16], g_jin[16], g_njunc; /* g_jin: a sample a little way into the side road */ /* road samples where a side road joins (T-junctions: a plate fills the corners) */
/* side roads end ON the road they join: bring their end heights to that road's height */
static int g_snap_start_only; /* a short spur (the paint shop's road): only its start joins a road, its end is a dead end */
static void snap_ends(int first, int count) {
    for (int e = 0; e < (g_snap_start_only ? 1 : 2); e++) {
        int end = e ? first + count - 1 : first, dir = e ? -1 : 1, best = -1;
        f32 bd = (ROAD_HW * 2.5f) * (ROAD_HW * 2.5f);
        for (int i = 0; i < g_npath; i++) {
            if (g_path[i].pid == g_path[end].pid) continue;
            f32 dx = g_path[i].x - g_path[end].x, dz = g_path[i].z - g_path[end].z;
            if (dx * dx + dz * dz < bd) { bd = dx * dx + dz * dz; best = i; }
        }
        if (best < 0) continue;
        if (g_njunc < 16) { g_junc[g_njunc] = best; g_jin[g_njunc++] = end + dir * MIN(8, count - 1); }
        { /* the end reaches the main road's centre line (some stopped up to 30 short): bend the last samples in */
            f32 bx = g_path[best].x, bz = g_path[best].z, md = 1e9f;
            for (int i = best - 2; i <= best + 2; i++) { /* nearest point on the main road's centre line */
                if (i < 0 || i + 1 >= g_npath || g_path[i].pid != g_path[best].pid || g_path[i + 1].pid != g_path[best].pid) continue;
                f32 ax = g_path[i].x, az = g_path[i].z, dx = g_path[i + 1].x - ax, dz = g_path[i + 1].z - az;
                f32 t = CLAMP(((g_path[end].x - ax) * dx + (g_path[end].z - az) * dz) / (dx * dx + dz * dz + 1e-6f), 0.0f, 1.0f);
                f32 px = ax + dx * t, pz = az + dz * t, d = (px - g_path[end].x) * (px - g_path[end].x) + (pz - g_path[end].z) * (pz - g_path[end].z);
                if (d < md) { md = d; bx = px; bz = pz; }
            }
            f32 mx = bx - g_path[end].x, mz = bz - g_path[end].z;
            const int NB = 24;
            for (int k = 0; k < NB && k < count; k++) {
                f32 w = 1.0f - smooth01((f32)k / NB);
                g_path[end + dir * k].x += mx * w;
                g_path[end + dir * k].z += mz * w;
            }
        }
        f32 delta = g_path[best].h - g_path[end].h;
        const int N = 18;
        for (int k = 0; k < N && k < count; k++)
            g_path[end + dir * k].h += delta * (1.0f - smooth01((f32)k / N));
    }
}

/* road height profile: follow the land a few units below it (canyon), smoothed,
 * slopes limited so it stays drivable, never below the sea */
static void path_heights(int first, int count, int loop) {
    static f32 tmp[MAX_PATH];
    for (int i = 0; i < count; i++) {
        f32 px = g_path[first + i].x / KS, pz = g_path[first + i].z / KS; /* design space */
        /* cut in deep (LR canyons), but at street level in the towns so houses can line the road */
        f32 town = MAX(smooth01((150.0f - sqrtf((px + 230) * (px + 230) + (pz - 60) * (pz - 60))) / 60.0f),
                       smooth01((100.0f - sqrtf((px - 150) * (px - 150) + (pz - 140) * (pz - 140))) / 50.0f));
        g_path[first + i].h = MIN(natural_height(px * KS, pz * KS) - (9.0f - 8.0f * town), 30.0f);
        if (g_path[first + i].x > ISL_HALF - 40.0f) g_path[first + i].h = 0.0f;
    }
    for (int pass = 0; pass < 6; pass++) { /* box smooth */
        for (int i = 0; i < count; i++) {
            f32 s = 0;
            int c = 0;
            for (int k = -6; k <= 6; k++) {
                int j = i + k;
                if (loop) j = (j + count) % count;
                else if (j < 0 || j >= count) continue;
                s += g_path[first + j].h;
                c++;
            }
            tmp[i] = s / c;
        }
        for (int i = 0; i < count; i++) g_path[first + i].h = tmp[i];
    }
    for (int i = 0; i < count; i++) g_path[first + i].h = MAX(g_path[first + i].h, 3.0f);
    for (int dir = 0; dir < 2; dir++) /* slope limit: rise <= 0.16 per unit */
        for (int ii = 1; ii < count; ii++) {
            int i = dir ? count - 1 - ii : ii, p = dir ? i + 1 : i - 1;
            f32 lim = 0.16f * 4.0f;
            if (g_path[first + i].h > g_path[first + p].h + lim) g_path[first + i].h = g_path[first + p].h + lim;
            if (g_path[first + i].h < g_path[first + p].h - lim) g_path[first + i].h = g_path[first + p].h - lim;
        }
    for (int i = 0; i < count; i++) {
        f32 nat = natural_height(g_path[first + i].x, g_path[first + i].z);
        g_path[first + i].tunnel = nat - g_path[first + i].h > TUN_H + 4.0f;
        g_path[first + i].board = nat < 0.5f; /* over water: wooden boardwalk */
    }
    for (int i = 0; i < count;) { /* tunnels shorter than ~40 units look like stray rocks: drop them */
        int j = i;
        while (j < count && g_path[first + j].tunnel) j++;
        if (j - i < 10)
            for (int k = i; k < j; k++) g_path[first + k].tunnel = 0;
        i = j > i ? j : i + 1;
    }
}

static int hf_index(int ix, int iz) { return iz * ISL_N + ix; }

static void junc_setup(void);
static f32 jc_main_h(int pid, f32 x, f32 z, f32 *h);
static void carve_roads(void) {
    static u16 nearest[ISL_N * ISL_N]; /* nearest road sample per cell */
    int n = ISL_N * ISL_N;
    for (int i = 0; i < n; i++) {
        g_rd[i] = 1e9f;
        g_rh[i] = 0;
    }
    const f32 R = ROAD_HW + 18.0f;
    memset(g_tcut, 0, sizeof g_tcut); /* here: 2 = nearest road sample is in a tunnel */
    for (int s = 0; s < g_npath; s++) {
        /* tunnel samples count for "nearest sample" (so the open road's flat strip stops where
         * the tunnel starts), but they do not cut the land: the rock above stays */

        f32 px = g_path[s].x, pz = g_path[s].z;
        int x0 = (int)((px - R + ISL_HALF) / ISL_CELL), x1 = (int)((px + R + ISL_HALF) / ISL_CELL) + 1;
        int z0 = (int)((pz - R + ISL_HALF) / ISL_CELL), z1 = (int)((pz + R + ISL_HALF) / ISL_CELL) + 1;
        for (int iz = MAX(0, z0); iz <= MIN(ISL_N - 1, z1); iz++)
            for (int ix = MAX(0, x0); ix <= MIN(ISL_N - 1, x1); ix++) {
                f32 vx = -ISL_HALF + ix * ISL_CELL, vz = -ISL_HALF + iz * ISL_CELL;
                f32 d = sqrtf((vx - px) * (vx - px) + (vz - pz) * (vz - pz));
                int k = hf_index(ix, iz);
                if (d < g_rd[k]) {
                    g_rd[k] = d;
                    g_rh[k] = g_path[s].h;
                    g_tcut[k] = g_path[s].tunnel ? 2 : g_path[s].board ? 3 : 0;
                    nearest[k] = (u16)s;
                }
            }
    }
    junc_setup(); /* side roads blend into the main road's height near a junction: the ground too */
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N; ix++) {
            int k = hf_index(ix, iz);
            if (g_rd[k] > 60.0f || g_tcut[k]) continue;
            f32 mh, bw = jc_main_h(g_path[nearest[k]].pid, -ISL_HALF + ix * ISL_CELL, -ISL_HALF + iz * ISL_CELL, &mh);
            if (bw > 0) g_rh[k] += (mh - g_rh[k]) * bw;
        }
    for (int i = 0; i < n; i++) {
        f32 nat = g_nat[i], d = g_rd[i], rh = g_rh[i], h = nat;
        if (g_tcut[i] == 2) { /* closest to a tunnel: the tunnel pass below decides */
            g_hd[i] = nat;
            continue;
        }
        if (g_tcut[i] == 3) { /* closest to a bridge: water stays below, the banks stay under the deck */
            g_hd[i] = d < ROAD_HW + 30.0f ? MIN(nat, rh - 2.5f) : nat;
            continue;
        }
        const f32 flat = ROAD_HW + ISL_CELL * 1.2f; /* whole cells flat under the road strip */
        if (d < flat) {
            h = rh;
        } else if (d < flat + 18.0f) {
            if (nat > rh) { /* canyon wall: rises steeply, rounded off at the top */
                f32 t = (d - flat) / 7.0f;
                h = rh + (nat - rh) * smooth01(t);
            } else { /* embankment down to the land/sea */
                f32 t = (d - flat) / 18.0f;
                h = rh + (nat - rh) * smooth01(t);
            }
        }
        g_hd[i] = h;
    }
    { /* round 40 (the player's review of the world check): under the roads the ground = the road that is DRAWN there, not
       * the nearest sample's. At junctions (and where two roads run close) the nearest sample can belong to the other
       * road - higher on a slope - and sand/earth stuck up through the road. Inside a road's lane (+0.5) that road wins
       * (the side road is clipped at the main road's lane); elsewhere under the strips the lowest road that covers it. */
        f32 *lane_d = (f32 *)malloc(sizeof(f32) * 3 * ISL_N * ISL_N), *lane_h = lane_d + ISL_N * ISL_N, *strip_h = lane_h + ISL_N * ISL_N;
        if (!lane_d) return; /* (round 68: heap - 530 KB of Wii MEM1 BSS before) */
        for (int i = 0; i < n; i++) lane_d[i] = 1e9f, strip_h[i] = 1e9f;
        for (int s = 0; s < g_npath; s++) {
            if (g_path[s].tunnel || g_path[s].board) continue;
            f32 px = g_path[s].x, pz = g_path[s].z, Rs = ROAD_HW + 0.5f;
            int x0 = (int)((px - Rs + ISL_HALF) / ISL_CELL), x1 = (int)((px + Rs + ISL_HALF) / ISL_CELL) + 1;
            int z0 = (int)((pz - Rs + ISL_HALF) / ISL_CELL), z1 = (int)((pz + Rs + ISL_HALF) / ISL_CELL) + 1;
            for (int iz = MAX(0, z0); iz <= MIN(ISL_N - 1, z1); iz++)
                for (int ix = MAX(0, x0); ix <= MIN(ISL_N - 1, x1); ix++) {
                    int k = hf_index(ix, iz);
                    if (g_tcut[k]) continue;
                    f32 vx = -ISL_HALF + ix * ISL_CELL, vz = -ISL_HALF + iz * ISL_CELL;
                    f32 d = sqrtf((vx - px) * (vx - px) + (vz - pz) * (vz - pz));
                    if (d > Rs) continue;
                    f32 hs = g_path[s].h, mh, bw = jc_main_h(g_path[s].pid, vx, vz, &mh);
                    if (bw > 0) hs += (mh - hs) * bw;
                    if (d < ROAD_LANE + 0.5f && d < lane_d[k]) lane_d[k] = d, lane_h[k] = hs;
                    strip_h[k] = MIN(strip_h[k], hs);
                }
        }
        int fixed = 0;
        for (int i = 0; i < n; i++) {
            f32 want = lane_d[i] < 1e8f ? lane_h[i] : strip_h[i];
            if (want > 1e8f || g_tcut[i] || fabsf(g_hd[i] - want) < 0.05f) continue;
            g_hd[i] = want;
            fixed++;
        }
        if (plat_getenv("BRW_SITES")) LOG("carve: %d cells set to the road drawn over them", fixed);
        free(lane_d);
    }
    /* tunnels: above the tunnel the rock stays (marked as roof: collision ignores it, the
     * tunnel has its own road/wall/ceiling triangles); anything lower than the roof inside
     * the tunnel corridor is cut down to the road, which leaves a clean opening in the rock */
    for (int i = 0; i < n; i++) g_tnear[i] = g_tcut[i] == 2;
    u8 *cut = g_tcut;
    for (int i = 0; i < n; i++) /* remember which cells belong to a tunnel, then reuse as "cut" flags */
        g_tcut[i] = g_tcut[i] == 2 ? 2 : 0;
    for (int s = 0; s < g_npath; s++) {
        if (!g_path[s].tunnel) continue;
        f32 px = g_path[s].x, pz = g_path[s].z, rh = g_path[s].h, R = ROAD_HW + ISL_CELL * 1.2f + 3.0f;
        int x0 = (int)((px - R + ISL_HALF) / ISL_CELL), x1 = (int)((px + R + ISL_HALF) / ISL_CELL) + 1;
        int z0 = (int)((pz - R + ISL_HALF) / ISL_CELL), z1 = (int)((pz + R + ISL_HALF) / ISL_CELL) + 1;
        for (int iz = MAX(0, z0); iz <= MIN(ISL_N - 1, z1); iz++)
            for (int ix = MAX(0, x0); ix <= MIN(ISL_N - 1, x1); ix++) {
                f32 vx = -ISL_HALF + ix * ISL_CELL, vz = -ISL_HALF + iz * ISL_CELL;
                if ((vx - px) * (vx - px) + (vz - pz) * (vz - pz) > R * R) continue;
                int k = hf_index(ix, iz);
                if (!g_tnear[k] && g_rd[k] < ROAD_HW + ISL_CELL * 1.2f) continue; /* the open road owns its flat strip */
                /* roof only where the rock is well above this sample AND the road nearest to the cell
                 * (a rising tunnel: a low sample must not mark rock that is just over a higher part) */
                if (g_nat[k] >= MAX(rh, g_rh[k]) + TUN_H + 1.5f && cut[k] != 1) {
                    g_hd[k] = g_nat[k];
                    g_roof[k] = 1;
                } else if (!g_roof[k]) {
                    /* below the tunnel floor (lowest road sample that reaches this cell), so the
                     * terrain never pokes up through the tunnel's own road triangles */
                    g_hd[k] = cut[k] == 1 ? MIN(g_hd[k], rh - 1.0f) : rh - 1.0f;
                    cut[k] = 1;
                }
            }
    }
}

/* flatten a rectangular footprint (island-local) to height h, with a soft rim */
static void flatten(f32 cx, f32 cz, f32 hx, f32 hz, f32 h) {
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N; ix++) {
            f32 vx = -ISL_HALF + ix * ISL_CELL - cx, vz = -ISL_HALF + iz * ISL_CELL - cz;
            f32 ox = fabsf(vx) - hx, oz = fabsf(vz) - hz, o = MAX(ox, oz);
            if (o > 10.0f) continue;
            int k = hf_index(ix, iz);
            if (g_rd[k] < ROAD_HW + ISL_CELL * 1.2f + 1.0f) continue; /* never touch roads */
            if (g_roof[k] || g_tcut[k]) continue;                      /* nor tunnels */
            f32 t = smooth01(o / 10.0f);
            g_hd[k] = h + (g_hd[k] - h) * t;
        }
}

/* round 74: flatten a rectangle turned along (fx, fz) (local z): x within +-hx, z from -zb to zf, blended over `blend` */
static void flatten_dir(f32 cx, f32 cz, f32 fx, f32 fz, f32 hx, f32 zb, f32 zf, f32 h, f32 blend) {
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N; ix++) {
            f32 vx = -ISL_HALF + ix * ISL_CELL - cx, vz = -ISL_HALF + iz * ISL_CELL - cz;
            f32 lz = vx * fx + vz * fz, lx = vx * fz - vz * fx;
            f32 ox = fabsf(lx) - hx, oz = lz < 0 ? -lz - zb : lz - zf, o = MAX(ox, oz);
            if (o > blend) continue;
            int k = hf_index(ix, iz);
            if (g_rd[k] < ROAD_HW + ISL_CELL * 1.2f + 1.0f) continue;
            if (g_roof[k] || g_tcut[k]) continue;
            f32 t = smooth01(MAX(o, 0.0f) / blend);
            g_hd[k] = h + (g_hd[k] - h) * t;
        }
}

/* a way up a bank: an even slope from a to b (island-local, their own heights), hw to each side, blended over `blend` */
static void grade(f32 ax, f32 az, f32 bx, f32 bz, f32 hw, f32 blend) {
    f32 dx = bx - ax, dz = bz - az, len = sqrtf(dx * dx + dz * dz) + 1e-3f, ha = isl_h(ax, az), hb = isl_h(bx, bz);
    dx /= len, dz /= len;
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N; ix++) {
            f32 vx = -ISL_HALF + ix * ISL_CELL - ax, vz = -ISL_HALF + iz * ISL_CELL - az, l = vx * dx + vz * dz, o = fabsf(vx * dz - vz * dx) - hw;
            int k = hf_index(ix, iz);
            if (l < 0 || l > len || o > blend || g_rd[k] < ROAD_HW + 0.5f || g_roof[k] || g_tcut[k]) continue;
            f32 h = ha + (hb - ha) * smooth01(l / len);
            g_hd[k] = h + (g_hd[k] - h) * smooth01(MAX(o, 0.0f) / blend);
        }
}

static f32 isl_h(f32 lx, f32 lz) {
    HeightField f = {-ISL_HALF, -ISL_HALF, ISL_CELL, ISL_N, ISL_N, g_bch_old && g_hold ? g_hold : g_hd, NULL};
    return hf_get(&f, lx, lz);
}

static f32 road_dist(f32 lx, f32 lz) {
    f32 best = 1e9f;
    for (int s = 0; s < g_npath; s += 2) {
        f32 dx = g_path[s].x - lx, dz = g_path[s].z - lz;
        best = MIN(best, dx * dx + dz * dz);
    }
    return sqrtf(best);
}
/* a world point on (or right beside) an island road or its pavement */
static int near_road_w(Vec3 p) { return g_npath && road_dist(p.x - g_ic.x, p.z - g_ic.z) < ROAD_HW + 2.0f; }

/* ---- terrain mesh: one tile per TILE_CELLS^2 cells, plus a coarse LOD ---- */
/* baked sunlight: warm direct light, cool blue-ish ambient in the shade. Same sun as the sky
 * dome (atmos.c). lit = 0 when hills or buildings stand between the vertex and the sun. */
static u8 *g_sunlit; /* per heightfield vertex: 0..255 */
static u32 shade_rgb(Vec3 n, f32 h, f32 lit) {
    Vec3 L = v3_norm(v3(0.5f, 0.62f, 0.45f));
    f32 d = MAX(0.0f, v3_dot(n, L)) * lit, amb = 0.46f;
    f32 r = amb * 0.86f + d * 0.70f, g = amb * 0.93f + d * 0.64f, b = amb * 1.10f + d * 0.50f;
    if (h < 0.5f) { r *= 0.85f; g *= 0.85f; b *= 0.85f; } /* wet sand */
    u32 R = (u32)MIN(255.0f, 240.0f * r), G = (u32)MIN(255.0f, 240.0f * g), B = (u32)MIN(255.0f, 240.0f * b);
    return (R << 16) | (G << 8) | B;
}
static u32 mul_rgb(u32 c, u32 r, u32 g, u32 b) { /* per channel, factors /255 */
    return ((((c >> 16) & 255) * r / 255) << 16) | ((((c >> 8) & 255) * g / 255) << 8) | ((c & 255) * b / 255);
}
typedef struct { f32 x, z, hx, hz; int kind; } Site;
/* march from every vertex towards the sun over the heightfield (and building blocks) */
/* Sand round the bases (an organic blob, not a square) and trodden footpaths wandering off the roads
 * through the countryside: marked in g_sandm (the terrain shows sand there), the paths also become
 * pedestrian lanes later (g_trail). */
static int site_free(const Site *s, int n, f32 x, f32 z, f32 r);
static void sand_mark(f32 x, f32 z, f32 r) {
    int ix0 = (int)((x - r + ISL_HALF) / ISL_CELL), ix1 = (int)((x + r + ISL_HALF) / ISL_CELL) + 1;
    int iz0 = (int)((z - r + ISL_HALF) / ISL_CELL), iz1 = (int)((z + r + ISL_HALF) / ISL_CELL) + 1;
    for (int iz = MAX(iz0, 0); iz <= MIN(iz1, ISL_N - 1); iz++)
        for (int ix = MAX(ix0, 0); ix <= MIN(ix1, ISL_N - 1); ix++) {
            f32 cx = -ISL_HALF + (ix + 0.5f) * ISL_CELL, cz = -ISL_HALF + (iz + 0.5f) * ISL_CELL;
            if ((cx - x) * (cx - x) + (cz - z) * (cz - z) < r * r) g_sandm[iz * ISL_N + ix] = 1;
        }
}

static void sand_and_trails(const Site *sites, int ns) {
    memset(g_sandm, 0, sizeof g_sandm);
    g_ntrail = 0;
    for (int i = 0; i < ns; i++) { /* the bases: a sandy yard with a wobbly edge */
        int k = sites[i].kind;
        if (k != 0 && k != 11 && k != 9 && k != 3 && k != 4 && k != 1 && k != 12 && k != 7) continue;
        f32 R = MAX(sites[i].hx, sites[i].hz) + (k == 0 ? 22.0f : k == 9 ? 84.0f : 12.0f), ph = frnd(0, 6.28f); /* (the pirates' base: a big
                                                                         * sandy yard, out past its palisade - round 32) */
        for (int a = 0, na = R > 60.0f ? 90 : 40; a < na; a++) { /* (a big yard: more spokes, finer steps - no grass chequers) */
            f32 an = a * 6.2831853f / na, rr = k == 9 ? R * (1.0f + 0.1f * sinf(an * 3 + ph)) /* (all of the pirates' yard) */
                                                    : R * (0.8f + 0.18f * sinf(an * 3 + ph) + 0.1f * sinf(an * 5 + ph * 2));
            for (f32 t = 0; t < 1.0f; t += MIN(0.2f, 8.0f / MAX(rr, 1.0f))) sand_mark(sites[i].x + cosf(an) * rr * t, sites[i].z + sinf(an) * rr * t, 7.0f);
        }
    }
    { /* the desert town: sand all round it, a wobbly edge out into the grass */
        f32 cx = DES_X * KS, cz = DES_Z * KS, R = MINI_R + 34.0f, ph = 1.3f;
        for (int a = 0; a < 90; a++) {
            f32 an = a * 6.2831853f / 90, rr = R * (1.0f + 0.12f * sinf(an * 3 + ph) + 0.06f * sinf(an * 7));
            for (f32 t = 0; t < 1.0f; t += MIN(0.2f, 8.0f / rr)) sand_mark(cx + cosf(an) * rr * t, cz + sinf(an) * rr * t, 7.0f);
        }
    }
    for (int n = 0, tries = 0; n < 22 && tries < 300 && g_npath > 10; tries++) { /* footpaths off the roads */
        int s = (int)(rnd() % (u32)g_npath);
        if (g_path[s].tunnel || g_path[s].board) continue;
        int s1 = MIN(s + 1, g_npath - 1), s0 = MAX(s - 1, 0);
        f32 dx = g_path[s1].x - g_path[s0].x, dz = g_path[s1].z - g_path[s0].z, dl = sqrtf(dx * dx + dz * dz) + 1e-4f;
        f32 side = (rnd() & 1) ? 1.0f : -1.0f, hx = -dz / dl * side, hz = dx / dl * side;
        f32 x = g_path[s].x + hx * (ROAD_HW + 1.0f), z = g_path[s].z + hz * (ROAD_HW + 1.0f), head = atan2f(hz, hx);
        int start = g_ntrail, len = 0;
        if (g_ntrail + 60 >= 1400) break;
        f32 h = isl_h(x, z);
        g_trail[g_ntrail++] = v3(x, h, z);
        for (int st = 0; st < 45; st++) {
            int ok = 0;
            for (int turn = 0; turn < 5 && !ok; turn++) {
                f32 hd = head + (turn == 0 ? frnd(-0.3f, 0.3f) : (turn & 1 ? 1 : -1) * 0.45f * ((turn + 1) / 2));
                f32 nx = x + cosf(hd) * 5.0f, nz = z + sinf(hd) * 5.0f, nh = isl_h(nx, nz);
                if (nh < 1.2f || nh > 45.0f || fabsf(nh - h) > 2.2f || fabsf(nx) > ISL_HALF - 20 || fabsf(nz) > ISL_HALF - 20) continue;
                if (st > 2 && road_dist(nx, nz) < ROAD_HW + 3.0f) { st = 999; break; } /* reached another road */
                if (!site_free(sites, ns, nx, nz, 4)) continue;
                x = nx, z = nz, h = nh, head = hd, ok = 1;
            }
            if (!ok) break;
            g_trail[g_ntrail++] = v3(x, h, z);
            len++;
        }
        if (len < 8) { g_ntrail = start; continue; }
        for (int k = start; k < g_ntrail; k++) sand_mark(g_trail[k].x, g_trail[k].z, 3.2f);
        g_trail[g_ntrail++] = v3(0, -1000.0f, 0); /* break */
        n++;
    }
}

static void bake_sun(const Site *sites, int ns) {
    if (!g_sunlit) g_sunlit = (u8 *)malloc(ISL_N * ISL_N); /* (both only while the island is built) */
    if (!g_sunlit) return;
    /* blockers: terrain height, raised to the roof line where a building stands */
    f32 *blk = (f32 *)malloc(sizeof(f32) * ISL_N * ISL_N);
    if (!blk) { free(g_sunlit), g_sunlit = NULL; return; }
    memcpy(blk, g_hd, sizeof(f32) * ISL_N * ISL_N);
    for (int s = 0; s < ns; s++) {
        f32 bh = sites[s].kind == 0 ? 22.0f : (sites[s].kind == 2 || sites[s].kind == 10) ? 24.0f : sites[s].kind == 1 ? 21.0f :
                 sites[s].kind == 7 ? 22.0f : 0.0f;
        if (bh <= 0) continue;
        f32 top = isl_h(sites[s].x, sites[s].z) + bh;
        for (int iz = 0; iz < ISL_N; iz++)
            for (int ix = 0; ix < ISL_N; ix++) {
                f32 x = -ISL_HALF + ix * ISL_CELL, z = -ISL_HALF + iz * ISL_CELL;
                if (fabsf(x - sites[s].x) < sites[s].hx * 0.75f && fabsf(z - sites[s].z) < sites[s].hz * 0.75f)
                    blk[hf_index(ix, iz)] = MAX(blk[hf_index(ix, iz)], top);
            }
    }
    Vec3 L = v3_norm(v3(0.5f, 0.62f, 0.45f));
    f32 lh = sqrtf(L.x * L.x + L.z * L.z), dx = L.x / lh, dz = L.z / lh, rise = L.y / lh, stp = ISL_CELL * 0.7f;
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N; ix++) {
            int k = hf_index(ix, iz);
            f32 x = -ISL_HALF + ix * ISL_CELL, z = -ISL_HALF + iz * ISL_CELL, y0 = g_hd[k] + 0.6f;
            f32 lit = 1.0f;
            for (f32 t = stp; t < 260.0f && lit > 0; t += stp) {
                f32 px = x + dx * t, pz = z + dz * t, ry = y0 + rise * t;
                if (ry > 190.0f || fabsf(px) > ISL_HALF || fabsf(pz) > ISL_HALF) break;
                int cx = (int)((px + ISL_HALF) / ISL_CELL + 0.5f), cz = (int)((pz + ISL_HALF) / ISL_CELL + 0.5f);
                if (cx < 0 || cz < 0 || cx >= ISL_N || cz >= ISL_N) break;
                f32 over = blk[hf_index(cx, cz)] - ry;
                if (over > 0) lit = MAX(0.0f, lit - over * 0.5f); /* soft edge */
            }
            g_sunlit[k] = (u8)(lit * 255.0f);
        }
    free(blk);
}

static Vec3 hf_normal(int ix, int iz) {
    int x0 = MAX(ix - 1, 0), x1 = MIN(ix + 1, ISL_N - 1), z0 = MAX(iz - 1, 0), z1 = MIN(iz + 1, ISL_N - 1);
    f32 dx = g_hd[hf_index(x1, iz)] - g_hd[hf_index(x0, iz)], dz = g_hd[hf_index(ix, z1)] - g_hd[hf_index(ix, z0)];
    return v3_norm(v3(-dx, ISL_CELL * (x1 - x0 + z1 - z0) * 0.5f, -dz));
}

static Model *terrain_tile(int tx, int tz, int step) {
    MeshBuilder mb;
    f32 ox = -ISL_HALF + tx * TILE_CELLS * ISL_CELL, oz = -ISL_HALF + tz * TILE_CELLS * ISL_CELL;
    mb_begin(&mb, g_a, TILE_CELLS * ISL_CELL + 60.0f);
    for (int cz = 0; cz < TILE_CELLS; cz += step)
        for (int cx = 0; cx < TILE_CELLS; cx += step) {
            int ix = tx * TILE_CELLS + cx, iz = tz * TILE_CELLS + cz;
            if (ix + step >= ISL_N || iz + step >= ISL_N) continue;
            int id[4][2] = {{ix, iz}, {ix, iz + step}, {ix + step, iz + step}, {ix + step, iz}};
            Vec3 p[4];
            u32 col[4];
            f32 uv[8], hmax = -1e9f, rd = 1e9f;
            Vec3 nsum = v3(0, 0, 0);
            for (int k = 0; k < 4; k++) {
                int i = hf_index(id[k][0], id[k][1]);
                f32 h = g_hd[i];
                p[k] = v3((id[k][0] - tx * TILE_CELLS) * ISL_CELL, h, (id[k][1] - tz * TILE_CELLS) * ISL_CELL);
                Vec3 n = hf_normal(id[k][0], id[k][1]);
                nsum = v3_add(nsum, n);
                col[k] = shade_rgb(n, h, g_sunlit ? g_sunlit[i] / 255.0f : 1.0f);
                hmax = MAX(hmax, h);
                rd = MIN(rd, g_rd[i]);
            }
            if (hmax < -2.0f) continue; /* deep sea floor: hidden by water anyway */
            if (g_ugm[hf_index(id[0][0], id[0][1])] == 2 || g_ugm[hf_index(id[1][0], id[1][1])] == 2 ||
                g_ugm[hf_index(id[2][0], id[2][1])] == 2 || g_ugm[hf_index(id[3][0], id[3][1])] == 2)
                continue; /* the open cutting down to the space base: no ground over it */
            {
                int anyroof = 0, anycut = 0, anytun = 0, cave = 0, cave_open = 0, cave_roof2 = 0;
                f32 hmin = 1e9f, arch = 1e9f;
                for (int k = 0; k < 4; k++) {
                    int i = hf_index(id[k][0], id[k][1]);
                    if (g_cavem[i]) { /* round 68: the treasure cave decides its own quads (below) */
                        cave = 1;
                        if (g_roof[i]) cave_roof2 += g_cavem[i] == 2;
                        else if (g_cavem[i] == 2) cave_open++;
                        continue;
                    }
                    anyroof |= g_roof[i] && !g_ugm[i]; /* (the space base tunnel's "roof" is just ground over it) */
                    anytun |= g_roof[i] && !g_ugm[i]; /* round 68: every roof but the cave's is the volcano tunnel's (before: only
                                                       * where the nearest road sample was a tunnel one - near the mouths that
                                                       * left out the mountainside over the tunnel: holes into nothing) */
                    anycut |= g_tcut[i] == 1;
                    hmin = MIN(hmin, g_hd[i]);
                    if (g_roof[i]) arch = MIN(arch, g_rh[i] + TUN_H + 2.5f);
                }
                /* only over the road itself (in front of / inside the arch): beside the tunnel the ground stays, else there
                 * were big holes into nothing next to the volcano tunnel's mouths (since the arch is 42 high) */
                int over_road = rd < ROAD_HW + 3.0f;
                { static const char *sd = (const char *)-1; static f32 sx, sz; /* test BRW_SKIPDBG=x,z: the quads left out near a point */
                  if (sd == (const char *)-1) { sd = plat_getenv("BRW_SKIPDBG"); if (sd) sscanf(sd, "%f,%f", &sx, &sz); }
                  f32 wx = g_ic.x + ox + p[0].x, wz = g_ic.z + oz + p[0].z;
                  if (sd && (wx - sx) * (wx - sx) + (wz - sz) * (wz - sz) < 60.0f * 60.0f && anyroof && (anycut || hmin < arch))
                      LOG("skipdbg %.0f %.0f rd %.1f roof %d cut %d hmin %.1f arch %.1f hmax %.1f -> %s", wx, wz, rd, anyroof, anycut, hmin, arch, hmax, over_road ? "SKIP" : "draw"); }
                if (cave && !anyroof) { /* the cave: rock over it is drawn; only the mouth's curtain (rock + open floor corners) goes */
                    if (cave_roof2 && cave_open) continue; /* (the curtain over the entrance itself; the trench's sides are drawn -
                                                            * skipping them left holes beside the mouth. cave_build closes the gap) */
                } else if (anyroof && anytun && over_road && arch < 1e8f) { /* (also where the flattened volcano is thin over the tunnel: holes) */
                    /* the mountainside over the tunnel near a mouth: some corners are tunnel-corridor cells (sunk to the floor) -
                     * lift those to just over the arch instead of leaving the quad out (that left holes into nothing beside
                     * and above the volcano tunnel's mouths) */
                    int lifted = 0;
                    for (int k = 0; k < 4; k++) if (p[k].y < arch) p[k].y = arch, lifted = 1;
                    if (lifted && step == 1) /* round 68: and it is ground too (the heightfield there is the sunk tunnel corridor:
                                              * walking over the mountain above a mouth you fell through the drawn rock) */
                        cquad(v3(g_ic.x + ox + p[0].x, p[0].y, g_ic.z + oz + p[0].z), v3(g_ic.x + ox + p[1].x, p[1].y, g_ic.z + oz + p[1].z),
                              v3(g_ic.x + ox + p[2].x, p[2].y, g_ic.z + oz + p[2].z), v3(g_ic.x + ox + p[3].x, p[3].y, g_ic.z + oz + p[3].z), S_ROAD);
                } else {
                    int skip = over_road || !anytun; /* (other roofs - the cave by the volcano - as before: its mouth stays open) */
                    if (anyroof && anycut && skip) continue; /* tunnel mouth: the portal frame and the arch show here */
                    if (anyroof && hmin < arch && skip) continue; /* rock curtain hanging down into the arch opening */
                }
            }
            Vec3 n = v3_norm(nsum);
            u32 tex;
            int steep = n.y < 0.62f;
            f32 vdx = (ox + p[0].x) / KS - VOL_X, vdz = (oz + p[0].z) / KS - VOL_Z;
            int volc = vdx * vdx + vdz * vdz < (VOL_R * 0.8f) * (VOL_R * 0.8f) && hmax > 25.0f; /* bare volcanic rock */
            if (volc) steep = 1;
            if (steep)
                tex = t_rock;
            else if (hmax < 2.5f || g_sandm[hf_index(id[0][0], id[0][1])])
                tex = t_sand;
            else if (n.y < 0.86f)
                tex = t_edge;
            else
                tex = t_ground;
            if (tex == t_sand && bch_t(ox + p[0].x + 0.5f * step * ISL_CELL, oz + p[0].z + 0.5f * step * ISL_CELL) > -1.0f) {
                tex = art_tex(ART_SAND); /* the beach: light sand (gen/beach.c), darker where the water reaches it */
                if (!tex) tex = t_sand;
                else for (int k = 0; k < 4; k++) if (p[k].y >= 0.5f) col[k] = mul_rgb(col[k], 255, 246, 226);
            }
            mb_texture(&mb, tex);
            for (int k = 0; k < 4; k++) {
                f32 wx = ox + p[k].x, wz = oz + p[k].z;
                if (steep) { /* wrap cliffs around: horizontal along the slope, vertical = height */
                    uv[k * 2] = (wx + wz) / 20.0f;
                    uv[k * 2 + 1] = -p[k].y / 14.0f;
                } else {
                    uv[k * 2] = wx / 20.0f;
                    uv[k * 2 + 1] = wz / 20.0f;
                }
            }
            if (tex == t_ground) /* the ripped grass is very saturated: calm it down a little */
                for (int k = 0; k < 4; k++) {
                    col[k] = mul_rgb(col[k], 175, 200, 125);
                }
            if (volc)
                for (int k = 0; k < 4; k++) {
                    col[k] = mul_rgb(col[k], 150, 130, 120); /* dark ash */
                }
            if (!tex) /* no textures ripped: plain colours */
                for (int k = 0; k < 4; k++) col[k] = steep ? 0x7a5a3a : hmax < 2.5f ? 0xd8c890 : GRASS_RGB;
            mb_quad4(&mb, p, uv, col);
        }
    return mb_finish(&mb, "terrain");
}

/* unit side vector at path sample s (perpendicular to the path, averaged over the
 * neighbours so consecutive pieces share their edges, even in tight curves) */
static void side_at(int first, int count, int loop, int s, f32 *ux, f32 *uz) {
    int p = s - 1, n = s + 1;
    if (loop) {
        p = (p + count) % count;
        n = n % count;
    } else {
        p = MAX(p, 0);
        n = MIN(n, count - 1);
    }
    f32 dx = g_path[first + n].x - g_path[first + p].x, dz = g_path[first + n].z - g_path[first + p].z;
    f32 l = sqrtf(dx * dx + dz * dz) + 1e-4f;
    *ux = -dz / l;
    *uz = dx / l;
}

/* road strip along the path, chopped into models of ~30 samples (culling units).
 * Sandy road on land, plank boardwalk over water, rock arch + collision in tunnels. */
/* T-junctions, cut exactly: the side road's lanes stop at the main road's lane edge, its pavements at the main
 * road's outer pavement edge, and the main road's pavement opens exactly as wide as the side road's lanes.
 * C = where the side road's centre line meets the main road's, n = main road normal pointing into the side road,
 * s = the side road's lateral axis. */
typedef struct { f32 cx, cz, nx, nz, sx, sz; int spid, mpid, m0, m1, e, edir, mn, mi[49]; } JClip;
static JClip g_jc[16];
static int g_njc = -1;
static void junc_setup(void) {
    g_njc = 0;
    for (int j = 0; j < g_njunc; j++) {
        int s = g_junc[j], e = g_jin[j];
        if (g_path[s].tunnel || g_path[s].board) continue;
        int pid = g_path[s].pid, f = g_pfirst[pid], n = g_pcount[pid];
        int ring = pid == 0; /* the ring road is a loop: its samples wrap round at the seam */
        int s0 = ring ? f + (s - f - 1 + n) % n : (s - 1 < f ? s : s - 1), s1 = ring ? f + (s - f + 1) % n : (s + 1 >= f + n ? s : s + 1);
        f32 tx = g_path[s1].x - g_path[s0].x, tz = g_path[s1].z - g_path[s0].z, tl = sqrtf(tx * tx + tz * tz) + 1e-6f;
        tx /= tl; tz /= tl;
        /* the side road's end sample (8 samples from g_jin towards the junction) */
        int epid = g_path[e].pid, ef = g_pfirst[epid], en = g_pcount[epid];
        int end = (e - ef < en / 2) ? ef : ef + en - 1;
        f32 dx = g_path[e].x - g_path[end].x, dz = g_path[e].z - g_path[end].z, dl = sqrtf(dx * dx + dz * dz) + 1e-6f;
        dx /= dl; dz /= dl;
        /* intersection of the side line (end + D u) with the main line (s + T v) */
        f32 den = dx * tz - dz * tx, cx = g_path[s].x, cz = g_path[s].z;
        if (fabsf(den) > 0.2f) {
            f32 rx = g_path[s].x - g_path[end].x, rz = g_path[s].z - g_path[end].z;
            f32 u = (rx * tz - rz * tx) / den;
            cx = g_path[end].x + dx * u;
            cz = g_path[end].z + dz * u;
        }
        f32 nx = -tz, nz = tx;
        if (nx * dx + nz * dz < 0) { nx = -nx; nz = -nz; }
        JClip *c = &g_jc[g_njc++];
        c->cx = cx; c->cz = cz; c->nx = nx; c->nz = nz; c->sx = -dz; c->sz = dx;
        c->spid = epid; c->mpid = pid;
        c->m0 = MAX(f, s - 16); c->m1 = MIN(f + n - 1, s + 16); /* the main road's samples round the junction */
        c->mn = 0;
        for (int k = -24; k <= 24; k++) { /* (wrapping round the ring's seam) */
            int i = s + k;
            if (ring) i = f + (s - f + k + n) % n;
            else if (i < f || i >= f + n) continue;
            c->mi[c->mn++] = i;
        }
        c->e = end; c->edir = end == ef ? 1 : -1;               /* the side road from its end inwards */
        if (plat_getenv("BRW_SITES")) LOG("  main %d..%d (%.0f %.0f)-(%.0f %.0f), side end %d (%.0f %.0f) +12 (%.0f %.0f)", c->m0, c->m1,
            g_ic.x + g_path[c->m0].x, g_ic.z + g_path[c->m0].z, g_ic.x + g_path[c->m1].x, g_ic.z + g_path[c->m1].z, c->e,
            g_ic.x + g_path[c->e].x, g_ic.z + g_path[c->e].z, g_ic.x + g_path[c->e + 12 * c->edir].x, g_ic.z + g_path[c->e + 12 * c->edir].z);
        if (plat_getenv("BRW_SITES")) LOG("junction %d: C %.0f %.0f n %.2f %.2f side pid %d (end %d, d %.1f) main pid %d", g_njc - 1, g_ic.x + cx, g_ic.z + cz, nx, nz, epid, end, (g_path[end].x - cx) * nx + (g_path[end].z - cz) * nz, pid);
    }
}
#define JC_NONE 1e9f
static int g_jc_anyside; /* the shoulders: cut on both sides of the main road */
static f32 jc_side_dn(int pid, f32 x, f32 z, JClip **out);
static f32 seg_dist(f32 px, f32 pz, f32 ax, f32 az, f32 bx, f32 bz) {
    f32 dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz + 1e-6f;
    f32 t = CLAMP(((px - ax) * dx + (pz - az) * dz) / l2, 0.0f, 1.0f);
    f32 ex = ax + dx * t - px, ez = az + dz * t - pz;
    return sqrtf(ex * ex + ez * ez);
}
/* side road: distance of (x,z) from the main road's centre line (JC_NONE away from junctions) */
static f32 jc_side_d(int pid, f32 x, f32 z) { return jc_side_dn(pid, x, z, NULL); }
static f32 jc_side_dn(int pid, f32 x, f32 z, JClip **out) {
    f32 best = JC_NONE;
    for (int j = 0; j < g_njc; j++) {
        JClip *c = &g_jc[j];
        if (c->spid != pid) continue;
        f32 rx = x - c->cx, rz = z - c->cz;
        if (rx * rx + rz * rz > 75.0f * 75.0f) continue;
        f32 d = JC_NONE;
        for (int q = 0; q + 1 < c->mn; q++) {
            int i = c->mi[q], i1 = c->mi[q + 1];
            d = MIN(d, seg_dist(x, z, g_path[i].x, g_path[i].z, g_path[i1].x, g_path[i1].z));
        }
        if (d < best) {
            best = d;
            if (out) *out = c;
        }
    }
    return best;
}
/* main road: distance of (x,z) from the side road's centre line, on the side road's side only */
static f32 jc_main_lat(int pid, f32 x, f32 z) {
    f32 best = JC_NONE;
    for (int j = 0; j < g_njc; j++) {
        JClip *c = &g_jc[j];
        if (c->mpid != pid) continue;
        f32 rx = x - c->cx, rz = z - c->cz;
        if (rx * rx + rz * rz > 75.0f * 75.0f || (!g_jc_anyside && rx * c->nx + rz * c->nz < -1.0f)) continue;
        /* the side road's centre line from its end inwards, and on past its end (it may stop short) */
        int e = c->e, e2 = e + c->edir;
        f32 ex = g_path[e].x - g_path[e2].x, ez = g_path[e].z - g_path[e2].z, el = sqrtf(ex * ex + ez * ez) + 1e-6f;
        f32 l = seg_dist(x, z, g_path[e].x, g_path[e].z, g_path[e].x + ex / el * 40.0f, g_path[e].z + ez / el * 40.0f);
        for (int k = 0; k < 24; k++, e += c->edir) {
            int en = e + c->edir;
            if (g_path[en].pid != c->spid) break;
            l = MIN(l, seg_dist(x, z, g_path[e].x, g_path[e].z, g_path[en].x, g_path[en].z));
        }
        if (l < best) best = l;
    }
    return best;
}

/* a piece of road strip (samples a..b) to cut at a junction: each edge (width w) is cut on its own along the
 * other road's edge line, so oblique junctions fit too */
typedef struct { int pid, a, b, main; Vec3 pa, pb; f32 uxa, uza, uxb, uzb, ox, oz; } JStrip;
static int jc_near(int pid, f32 x, f32 z) {
    for (int j = 0; j < g_njc; j++) {
        JClip *c = &g_jc[j];
        if (c->spid != pid && c->mpid != pid) continue;
        f32 rx = x - c->cx, rz = z - c->cz;
        if (rx * rx + rz * rz < 80.0f * 80.0f) return 1;
    }
    return 0;
}
/* the main road's height at the nearest point of its centre line (side roads near a junction): the side road's
 * surface blends into it, so it meets a sloping main road across its whole width. Returns the blend weight. */
static f32 jc_main_h(int pid, f32 x, f32 z, f32 *h) {
    f32 bw = 0;
    for (int j = 0; j < g_njc; j++) {
        JClip *c = &g_jc[j];
        if (c->spid != pid) continue;
        f32 rx = x - c->cx, rz = z - c->cz;
        if (rx * rx + rz * rz > 75.0f * 75.0f) continue;
        f32 bd = 1e9f, bh = 0;
        for (int q = 0; q + 1 < c->mn; q++) {
            int i = c->mi[q], i1 = c->mi[q + 1];
            f32 ax = g_path[i].x, az = g_path[i].z, dx = g_path[i1].x - ax, dz = g_path[i1].z - az;
            f32 t = CLAMP(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz + 1e-6f), 0.0f, 1.0f);
            f32 ex = ax + dx * t - x, ez = az + dz * t - z, d = ex * ex + ez * ez;
            if (d < bd) { bd = d; bh = g_path[i].h + (g_path[i1].h - g_path[i].h) * t; }
        }
        f32 w = 1.0f - smooth01(CLAMP((sqrtf(bd) - ROAD_LANE) / 26.0f, 0.0f, 1.0f));
        if (w > bw) { bw = w; *h = bh; }
    }
    return bw;
}
static Vec3 jc_pt(const JStrip *js, f32 w, f32 t, f32 dy) {
    Vec3 p = v3_lerp(js->pa, js->pb, t);
    f32 ux = js->uxa + (js->uxb - js->uxa) * t, uz = js->uza + (js->uzb - js->uza) * t;
    Vec3 q = v3(p.x + ux * w, p.y + dy, p.z + uz * w);
    f32 mh, bw = jc_main_h(js->pid, q.x + js->ox, q.z + js->oz, &mh);
    if (bw > 0) q.y += (mh + 0.45f + dy - q.y) * bw;
    return q;
}
/* a vertex of a clipped strip piece, in strip parameters: t along (0 = sample a, 1 = sample b), w across */
typedef struct { f32 t, w; } JV;
/* Clip the strip piece (a..b, widths w0..w1) against the junction: returns the vertex count (0 = nothing left,
 * 3..6), *cut = 1 if anything was cut. side_thr: a side road keeps distance >= side_thr from the main road's
 * centre line; main_thr (<0 = off): the main road keeps distance >= main_thr from the side road's centre line
 * (on the side road's side). The distances are linear in position, so clipping the polygon (Sutherland-Hodgman)
 * gives exact edges for oblique junctions too. Vertex order = (a,w0) (b,w0) (b,w1) (a,w1). */
static int jc_poly(JStrip *js, f32 w0, f32 w1, f32 side_thr, f32 main_thr, JV out[8], int *cut) {
    JV v[4] = {{0, w0}, {1, w0}, {1, w1}, {0, w1}};
    *cut = 0;
    for (int k = 0; k < 4; k++) out[k] = v[k];
    if (g_njc <= 0) return 4;
    f32 ax = g_path[js->a].x, az = g_path[js->a].z, bx = g_path[js->b].x, bz = g_path[js->b].z;
    f32 wm = (w0 + w1) * 0.5f;
    int side = jc_side_d(js->pid, ax + js->uxa * wm, az + js->uza * wm) < JC_NONE ||
               jc_side_d(js->pid, bx + js->uxb * wm, bz + js->uzb * wm) < JC_NONE;
    if (!side && main_thr < 0) return 4;
    js->main = !side;
    f32 f[4], thr = side ? side_thr : main_thr;
    int any = 0;
    for (int k = 0; k < 4; k++) {
        f32 x = v[k].t ? bx + js->uxb * v[k].w : ax + js->uxa * v[k].w;
        f32 z = v[k].t ? bz + js->uzb * v[k].w : az + js->uza * v[k].w;
        f[k] = side ? jc_side_d(js->pid, x, z) : jc_main_lat(js->pid, x, z);
        if (f[k] < JC_NONE) any = 1;
        else f[k] = 1e4f;
    }
    if (!any) return 4;
    int n = 0;
    for (int k = 0; k < 4; k++) {
        int k2 = (k + 1) & 3;
        int in1 = f[k] >= thr, in2 = f[k2] >= thr;
        if (in1) out[n++] = v[k];
        if (in1 != in2) {
            f32 u = (thr - f[k]) / (f[k2] - f[k]);
            out[n++] = (JV){v[k].t + (v[k2].t - v[k].t) * u, v[k].w + (v[k2].w - v[k].w) * u};
        }
        if (!in1 || !in2) *cut = 1;
    }
    return n >= 3 ? n : 0;
}
/* emit a clipped polygon as a fan (quads; a lone triangle repeats its last vertex) */
static void jc_emit(MeshBuilder *mb, const JStrip *js, const JV *v, int n, f32 dy, int flip, const f32 *uv_t0w,
                    f32 vbase, f32 vlen_l, f32 uvw, f32 planar, u32 col) {
    Vec3 p[8];
    f32 uv[16];
    for (int k = 0; k < n; k++) {
        int q = flip ? n - 1 - k : k;
        p[k] = jc_pt(js, v[q].w, v[q].t, dy);
        if (planar > 0) {
            uv[k * 2] = p[k].x / planar;
            uv[k * 2 + 1] = p[k].z / planar;
        } else {
            uv[k * 2] = (v[q].w - uv_t0w[0]) / uvw;
            uv[k * 2 + 1] = vbase + v[q].t * vlen_l;
        }
    }
    u32 c[4] = {col, col, col, col};
    for (int k = 1; k + 1 < n; k += 2) {
        int k3 = k + 2 < n ? k + 2 : k + 1;
        Vec3 qp[4] = {p[0], p[k], p[k + 1], p[k3]};
        f32 qu[8] = {uv[0], uv[1], uv[k * 2], uv[k * 2 + 1], uv[(k + 1) * 2], uv[(k + 1) * 2 + 1], uv[k3 * 2], uv[k3 * 2 + 1]};
        mb_quad4(mb, qp, qu, c);
    }
}

/* distance from the main road's / the side road's centre line of one junction (curved roads: polylines) */
static f32 jg_main(const JClip *c, f32 x, f32 z, f32 *h) {
    f32 bd = 1e9f;
    for (int q = 0; q + 1 < c->mn; q++) {
        int i = c->mi[q], i1 = c->mi[q + 1];
        f32 ax = g_path[i].x, az = g_path[i].z, dx = g_path[i1].x - ax, dz = g_path[i1].z - az;
        f32 t = CLAMP(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz + 1e-6f), 0.0f, 1.0f);
        f32 ex = ax + dx * t - x, ez = az + dz * t - z, d = sqrtf(ex * ex + ez * ez);
        if (d < bd) { bd = d; if (h) *h = g_path[i].h + (g_path[i1].h - g_path[i].h) * t; }
    }
    return bd;
}
static f32 jg_side_h(const JClip *c, f32 x, f32 z, f32 *h) {
    f32 l = 1e9f;
    int e = c->e;
    for (int k = 0; k < 24; k++, e += c->edir) {
        int en = e + c->edir;
        if (en < 0 || en >= g_npath || g_path[en].pid != c->spid) break;
        f32 ax = g_path[e].x, az = g_path[e].z, dx = g_path[en].x - ax, dz = g_path[en].z - az;
        f32 t = CLAMP(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz + 1e-6f), 0.0f, 1.0f);
        f32 ex = ax + dx * t - x, ez = az + dz * t - z, d = sqrtf(ex * ex + ez * ez);
        if (d < l) { l = d; if (h) *h = g_path[e].h + (g_path[en].h - g_path[e].h) * t; }
    }
    return l;
}
static f32 jg_side(const JClip *c, f32 x, f32 z) { return jg_side_h(c, x, z, NULL);
}
/* The gore of a junction (the wedge between the two roads at a fork, the outside corners of a T): no sand strip
 * between the pavements - a cobbled island at kerb height, cut exactly along both pavements' outer edges. */
static void junction_gores(void) {
    MeshBuilder mb;
    if (g_njc <= 0 || !mb_begin(&mb, g_a, ISL_HALF + 40.0f)) return;
    if (t_cobble) mb_texture(&mb, t_cobble);
    const f32 CELL = 3.0f, R = 70.0f, EDGE = ROAD_HW, SUM = 2.0f * ROAD_HW + 16.0f;
    for (int j = 0; j < g_njc; j++) {
        const JClip *c = &g_jc[j];
        for (f32 gz = -R; gz < R; gz += CELL)
            for (f32 gx = -R; gx < R; gx += CELL) {
                f32 x0 = c->cx + gx, z0 = c->cz + gz;
                f32 px[12], pz[12], qx[12], qz[12];
                int n = 4;
                px[0] = x0; pz[0] = z0; px[1] = x0; pz[1] = z0 + CELL; px[2] = x0 + CELL; pz[2] = z0 + CELL; px[3] = x0 + CELL; pz[3] = z0;
                { /* quick reject: the cell's centre far from the gore */
                    f32 mx = x0 + CELL * 0.5f, mz = z0 + CELL * 0.5f, dm = jg_main(c, mx, mz, NULL), ds = jg_side(c, mx, mz);
                    if (dm < EDGE - 3.0f || ds < EDGE - 3.0f || dm + ds > SUM + 5.0f) continue;
                }
                for (int cl = 0; cl < 3 && n >= 3; cl++) { /* outside the main road, outside the side road, inside the gore */
                    f32 f[12];
                    for (int k = 0; k < n; k++) {
                        f32 dm = jg_main(c, px[k], pz[k], NULL), ds = jg_side(c, px[k], pz[k]);
                        f[k] = cl == 0 ? dm - EDGE : cl == 1 ? ds - EDGE : SUM - (dm + ds);
                    }
                    int m = 0;
                    for (int k = 0; k < n && m < 10; k++) {
                        int k2 = (k + 1) % n;
                        if (f[k] >= 0) { qx[m] = px[k]; qz[m] = pz[k]; m++; }
                        if ((f[k] >= 0) != (f[k2] >= 0)) {
                            f32 u = f[k] / (f[k] - f[k2]);
                            qx[m] = px[k] + (px[k2] - px[k]) * u;
                            qz[m] = pz[k] + (pz[k2] - pz[k]) * u;
                            m++;
                        }
                    }
                    n = m;
                    for (int k = 0; k < n; k++) { px[k] = qx[k]; pz[k] = qz[k]; }
                }
                if (n < 3) continue;
                Vec3 v[12];
                for (int k = 0; k < n; k++) {
                    /* the main road's pavement height at its edge, the side road's at its edge (the side road only comes up / down to
                     * the main road's height near it: jc_pt) - in between a blend. All at the main road's height, the gore of a
                     * narrow fork on a slope hung over the side road's pavement (or sank into it) */
                    f32 hm = 0, hs = 0;
                    f32 dm = jg_main(c, px[k], pz[k], &hm), ds = jg_side_h(c, px[k], pz[k], &hs);
                    f32 w = 1.0f - smooth01(CLAMP((dm - ROAD_LANE) / 26.0f, 0.0f, 1.0f));
                    f32 hsd = hs + (hm - hs) * w; /* (what jc_pt gives the side road there) */
                    f32 em = MAX(0.0f, dm - EDGE), es = MAX(0.0f, ds - EDGE), u = em + es > 1e-3f ? em / (em + es) : 0.0f;
                    f32 h = hm + (hsd - hm) * u;
                    v[k] = v3(px[k], h + 0.45f + CURB_H + 0.01f, pz[k]);
                }
                u32 col[4] = {0xe8e4dc, 0xe8e4dc, 0xe8e4dc, 0xe8e4dc};
                for (int k = 1; k + 1 < n; k += 2) { /* a fan of quads (a lone triangle repeats its last corner) */
                    int k3 = k + 2 < n ? k + 2 : k + 1;
                    Vec3 q[4] = {v[0], v[k], v[k + 1], v[k3]};
                    f32 uv[8];
                    for (int t = 0; t < 4; t++) {
                        uv[t * 2] = (q[t].x - c->cx) / 5.0f;
                        uv[t * 2 + 1] = (q[t].z - c->cz) / 5.0f;
                    }
                    mb_quad4(&mb, q, uv, col);
                    /* walkable (it sits a kerb over the ground under it: with no collision of its own you stood in it) */
                    Vec3 o = v3(g_ic.x, 0, g_ic.z);
                    if (k3 == k + 1) ctri(v3_add(o, q[0]), v3_add(o, q[1]), v3_add(o, q[2]), S_ROAD);
                    else cquad(v3_add(o, q[0]), v3_add(o, q[1]), v3_add(o, q[2]), v3_add(o, q[3]), S_ROAD);
                }
            }
    }
    if (plat_getenv("BRW_SITES")) LOG("junction gores: %d verts", mb.nv);
    Model *m = mb_finish(&mb, "junction gores");
    if (m) add_inst(m, m4_translate(v3(g_ic.x, 0, g_ic.z)), g_ic, ISL_HALF * 1.5f);
}

static void road_meshes(int first, int count, int loop) {
    const int CH = 60; /* 18-12 (speed): 30 -> 60 samples a piece - half the road models (4-5 draw calls each) */
    if (g_njc < 0) junc_setup();
    for (int s0 = 0; s0 < count; s0 += CH) {
        MeshBuilder mb;
        Vec3 o = v3(g_ic.x + g_path[first + s0].x, 0, g_ic.z + g_path[first + s0].z);
        mb_begin(&mb, g_a, 4.6f * CH + 60.0f); /* (the piece's reach from its first sample: ~4 a sample + the arches) */
        f32 vlen = 0;
        for (int s = s0; s < MIN(s0 + CH, count); s++) {
            if (!loop && s + 1 >= count) break;
            int sa = s, sb = (s + 1) % count, a = first + sa, b = first + sb;
            f32 dx = g_path[b].x - g_path[a].x, dz = g_path[b].z - g_path[a].z, l = sqrtf(dx * dx + dz * dz) + 1e-4f;
            f32 uxa, uza, uxb, uzb;
            side_at(first, count, loop, sa, &uxa, &uza);
            side_at(first, count, loop, sb, &uxb, &uzb);
            /* +0.45: terrain under the road takes the height of the nearest 4-unit sample,
             * which can differ a little from the interpolated strip on slopes */
            Vec3 pa = v3(g_ic.x + g_path[a].x - o.x, g_path[a].h + 0.45f, g_ic.z + g_path[a].z - o.z);
            Vec3 pb = v3(g_ic.x + g_path[b].x - o.x, g_path[b].h + 0.45f, g_ic.z + g_path[b].z - o.z);
#define EDGE(P, UX, UZ, W, DY) v3((P).x + (UX) * (W), (P).y + (DY), (P).z + (UZ) * (W))
            int board = g_path[a].board || g_path[b].board;
            int pid = g_path[a].pid;
            JStrip js;
            js.pid = pid; js.a = a; js.b = b; js.pa = pa; js.pb = pb;
            js.uxa = uxa; js.uza = uza; js.uxb = uxb; js.uzb = uzb; js.main = 0;
            js.ox = o.x - g_ic.x; js.oz = o.z - g_ic.z; /* chunk-local -> island coordinates */
            int jnear = jc_near(pid, g_path[a].x, g_path[a].z);
            f32 LW = board ? ROAD_HW : ROAD_LANE; /* bridges: planks right across */
            JV lv[8];
            int lcut, ln = jc_poly(&js, -LW, LW, ROAD_LANE, -1.0f, lv, &lcut); /* side road: lanes end exactly on the main road's */
            if (!ln) {
                vlen += l / 20.0f;
                continue;
            }
            if (!lcut && !loop && !jc_near(pid, g_path[a].x, g_path[a].z) &&
                other_road_below(g_path[a].x, g_path[a].z, a, ROAD_LANE - 4.0f)) { /* inside the road we cross */
                vlen += l / 20.0f;
                continue;
            }
            u32 tex = board ? t_planks : t_road;
            if (!board) { /* sandy shoulder: a wider strip just under the road; two halves, each cut at junctions */
                f32 W = ROAD_HW + 4.0f;
                for (int hs = -1; hs <= 1; hs += 2) {
                    JV sv[8];
                    g_jc_anyside = 1;
                    int scut, sn = jc_poly(&js, hs < 0 ? -W : 0, hs < 0 ? 0 : W, ROAD_HW, ROAD_HW, sv, &scut);
                    g_jc_anyside = 0;
                    if (!sn) continue;
                    mb_texture(&mb, t_sand);
                    jc_emit(&mb, &js, sv, sn, -0.06f, 0, NULL, 0, 0, 0, 16.0f, hs > 0 ? 0xc0b8a0 : 0xb8b098);
                    for (int k = 0; k < sn && !g_path[a].tunnel; k++) { /* the outer edge: a sloping skirt down into the ground
                                                                           (no road floating over lower grass) */
                        JV e0 = sv[k], e1 = sv[(k + 1) % sn];
                        if (fabsf(fabsf(e0.w) - W) > 1e-3f || fabsf(fabsf(e1.w) - W) > 1e-3f || fabsf(e1.t - e0.t) < 1e-4f) continue;
                        f32 out = hs * 3.5f;
                        Vec3 q[4] = {jc_pt(&js, e0.w, e0.t, -0.06f), jc_pt(&js, e0.w + out, e0.t, -4.0f), jc_pt(&js, e1.w + out, e1.t, -4.0f),
                                     jc_pt(&js, e1.w, e1.t, -0.06f)};
                        if ((e1.t > e0.t) != (hs > 0)) { Vec3 tq = q[1]; q[1] = q[3]; q[3] = tq; tq = q[0]; q[0] = q[2]; q[2] = tq; }
                        f32 qu[8];
                        for (int m = 0; m < 4; m++) { qu[m * 2] = q[m].x / 16.0f; qu[m * 2 + 1] = q[m].z / 16.0f + q[m].y / 16.0f; }
                        u32 qc[4] = {0xb0a890, 0x8a8270, 0x8a8270, 0xb0a890};
                        mb_quad4(&mb, q, qu, qc);
                        { Vec3 b[4] = {q[3], q[2], q[1], q[0]}; f32 bu[8] = {qu[6], qu[7], qu[4], qu[5], qu[2], qu[3], qu[0], qu[1]}; mb_quad4(&mb, b, bu, qc); }
                    }
                }
            }
            mb_texture(&mb, tex);
            {
                f32 w0[1] = {-LW};
                u32 col = tex ? 0xe4e4e4 : (board ? 0x8a6038 : 0xc8a870);
                jc_emit(&mb, &js, lv, ln, 0, 0, w0, vlen, l / 20.0f, 2 * LW, 0, col);
            }
            u32 c[4] = {0xe4e4e4, 0xe4e4e4, 0xe4e4e4, 0xe4e4e4};
            if (!loop && !board && (s == 0 || s + 2 == count)) { /* the side road ends short of the main road's lanes: reach them */
                int st = s == 0, e = st ? a : b;
                JClip *jc = NULL;
                f32 de = jc_side_dn(pid, g_path[e].x, g_path[e].z, &jc);
                if (jc && de < JC_NONE && de > ROAD_LANE + 0.05f) {
                    Vec3 pe = st ? pa : pb;
                    f32 ux = st ? uxa : uxb, uz = st ? uza : uzb, k = de - ROAD_LANE;
                    Vec3 pf = v3(pe.x - jc->nx * k, pe.y, pe.z - jc->nz * k);
                    Vec3 x4[4];
                    if (st) {
                        x4[0] = EDGE(pf, ux, uz, -LW, 0); x4[1] = EDGE(pe, ux, uz, -LW, 0);
                        x4[2] = EDGE(pe, ux, uz, LW, 0); x4[3] = EDGE(pf, ux, uz, LW, 0);
                    } else {
                        x4[0] = EDGE(pe, ux, uz, -LW, 0); x4[1] = EDGE(pf, ux, uz, -LW, 0);
                        x4[2] = EDGE(pf, ux, uz, LW, 0); x4[3] = EDGE(pe, ux, uz, LW, 0);
                    }
                    f32 xuv[8] = {0, 0, 0, k / 20.0f, 1, k / 20.0f, 1, 0};
                    mb_quad4(&mb, x4, xuv, c);
                }
            }
            if (!board) {
                /* dashed centre line between the two lanes */
                if ((s >> 1) & 1) {
                    JV dv[8];
                    int dcut, dn = jc_poly(&js, -0.35f, 0.35f, ROAD_LANE, -1.0f, dv, &dcut);
                    mb_texture(&mb, 0);
                    if (dn) jc_emit(&mb, &js, dv, dn, 0.04f, 0, NULL, 0, 0, 0, 100.0f, 0xE8DCB0);
                }
                /* pavements: low stone kerb, grey cobbles, walkable (collision on top) */
                for (int sd = -1; sd <= 1; sd += 2) {
                    f32 w0 = sd * ROAD_LANE, w1 = sd * ROAD_HW, wm = (w0 + w1) * 0.5f;
                    JV pv[8];
                    int pcut, pn = jc_poly(&js, w0, w1, ROAD_HW, ROAD_LANE, pv, &pcut);
                    if (!pn) continue;
                    if (!pcut && !jc_near(pid, g_path[a].x, g_path[a].z)) { /* mouth of a side road (crossings): leave it open */
                        f32 mx = g_path[a].x + uxa * wm, mz = g_path[a].z + uza * wm;
                        if (other_road(mx, mz, a, ROAD_LANE + 2.0f)) continue;
                    }
                    mb_texture(&mb, t_cobble);
                    jc_emit(&mb, &js, pv, pn, CURB_H, sd < 0, NULL, 0, 0, 0, 5.0f, 0xe8e4dc); /* sd<0: keep facing up */
                    /* kerb faces along the polygon's edges: inner (w0) towards the road, outer (w1) down to the shoulder,
                     * and an end face where the main road's pavement is cut open */
                    for (int k = 0; k < pn; k++) {
                        JV e0 = pv[k], e1 = pv[(k + 1) % pn];
                        if (e0.t > e1.t) { JV t = e0; e0 = e1; e1 = t; }
                        int inner = fabsf(e0.w - w0) < 1e-3f && fabsf(e1.w - w0) < 1e-3f;
                        int outer = fabsf(e0.w - w1) < 1e-3f && fabsf(e1.w - w1) < 1e-3f;
                        if (inner || outer) {
                            f32 lo = inner ? 0 : -0.3f;
                            if (e1.t - e0.t < 1e-4f) continue;
                            mb_quad(&mb, jc_pt(&js, e0.w, e0.t, lo), jc_pt(&js, e0.w, e0.t, CURB_H), jc_pt(&js, e1.w, e1.t, CURB_H),
                                    jc_pt(&js, e1.w, e1.t, lo), inner ? 0x9a968c : 0x8a867c, 1.0f);
                        } else if (pcut && js.main && (e0.t > 1e-3f || e1.t > 1e-3f) && (e0.t < 0.999f || e1.t < 0.999f) &&
                                   !(e0.t < 1e-3f && e1.t < 1e-3f) && !(e0.t > 0.999f && e1.t > 0.999f)) {
                            Vec3 g0 = jc_pt(&js, e0.w, e0.t, 0), g1 = jc_pt(&js, e1.w, e1.t, 0);
                            Vec3 h0 = jc_pt(&js, e0.w, e0.t, CURB_H), h1 = jc_pt(&js, e1.w, e1.t, CURB_H);
                            mb_quad(&mb, g0, h0, h1, g1, 0x9a968c, 1.0f);
                            mb_quad(&mb, g1, h1, h0, g0, 0x9a968c, 1.0f);
                        }
                    }
                    if ((s & 1) == 0 && !g_path[a].tunnel && !pcut && !jnear) { /* walkable top (every 2 samples) */
                        int s2 = (s + 2) % count;
                        if (!loop && s + 2 >= count) s2 = sb;
                        int c2 = first + s2;
                        f32 ux2, uz2;
                        side_at(first, count, loop, s2, &ux2, &uz2);
                        Vec3 A = v3_add(o, pa), C = v3(g_ic.x + g_path[c2].x, g_path[c2].h + 0.45f, g_ic.z + g_path[c2].z);
                        cquad(EDGE(A, uxa, uza, w0, CURB_H), EDGE(C, ux2, uz2, w0, CURB_H), EDGE(C, ux2, uz2, w1, CURB_H),
                              EDGE(A, uxa, uza, w1, CURB_H), S_ROAD);
                    } else if (pcut || jnear) { /* at junctions: each piece its own walkable top (a fan of triangles) */
                        for (int k = 1; k + 1 < pn; k++)
                            ctri(v3_add(o, jc_pt(&js, pv[0].w, pv[0].t, CURB_H)), v3_add(o, jc_pt(&js, pv[k].w, pv[k].t, CURB_H)),
                                 v3_add(o, jc_pt(&js, pv[k + 1].w, pv[k + 1].t, CURB_H)), S_ROAD);
                    }
                }
            }
            if (board) { /* the bridge deck is solid (the terrain below is water) */
                Vec3 A = v3_add(o, pa), B = v3_add(o, pb);
                cquad(EDGE(A, uxa, uza, -ROAD_HW, -0.45f), EDGE(B, uxb, uzb, -ROAD_HW, -0.45f),
                      EDGE(B, uxb, uzb, ROAD_HW, -0.45f), EDGE(A, uxa, uza, ROAD_HW, -0.45f), S_ROAD);
                /* rope-and-plank railings */
                for (int sd = -1; sd <= 1; sd += 2) {
                    Vec3 r0 = EDGE(pa, uxa, uza, sd * ROAD_HW, 0), r1 = EDGE(pb, uxb, uzb, sd * ROAD_HW, 0);
                    /* open where another road joins (the desert island's bridge leaves the ring road's bridge) */
                    f32 lx = o.x - g_ic.x, lz = o.z - g_ic.z; /* (pa/pb are local to this piece of road: back to island coordinates) */
                    if (other_road(r0.x + lx, r0.z + lz, a, ROAD_LANE + 2.5f) || other_road(r1.x + lx, r1.z + lz, a, ROAD_LANE + 2.5f)) continue;
                    mb_box(&mb, v3(MIN(r0.x, r1.x) - 0.3f, r0.y + 2.6f, MIN(r0.z, r1.z) - 0.3f),
                           v3(MAX(r0.x, r1.x) + 0.3f, r0.y + 3.0f, MAX(r0.z, r1.z) + 0.3f), 0x6a4a28);
                    Vec3 wa = v3_add(o, r0), wb = v3_add(o, r1);
                    cquad(wa, v3(wa.x, wa.y + 3, wa.z), v3(wb.x, wb.y + 3, wb.z), wb, S_WALL);
                }
            }
            if (board && (s & 3) == 0) { /* posts down into the water */
                for (int side = -1; side <= 1; side += 2) {
                    Vec3 e = EDGE(pa, uxa, uza, side * ROAD_HW * 1.05f, 0);
                    if (other_road(e.x + o.x - g_ic.x, e.z + o.z - g_ic.z, a, ROAD_LANE + 2.5f)) continue;
                    mb_box(&mb, v3(e.x - 0.6f, -6, e.z - 0.6f), v3(e.x + 0.6f, e.y + 2.5f, e.z + 0.6f), 0x5a3a20);
                }
            }
            int near_tunnel = 0;
            for (int k = -4; k <= 5; k++) {
                int j = loop ? first + (sa + k + count) % count : first + CLAMP(sa + k, 0, count - 1);
                near_tunnel |= g_path[j].tunnel;
            }
            if (near_tunnel && !(g_path[a].tunnel && g_path[b].tunnel)) { /* floor out past the tunnel mouth */
                Vec3 A = v3_add(o, pa), B = v3_add(o, pb);
                cquad(EDGE(A, uxa, uza, -ROAD_HW, -0.45f), EDGE(B, uxb, uzb, -ROAD_HW, -0.45f),
                      EDGE(B, uxb, uzb, ROAD_HW, -0.45f), EDGE(A, uxa, uza, ROAD_HW, -0.45f), S_ROAD);
            }
            if (g_path[a].tunnel) { /* portal: a rock frame round the arch where the tunnel starts or ends */
                int pv = loop ? first + (sa - 1 + count) % count : first + MAX(sa - 1, 0);
                if (!g_path[pv].tunnel || !g_path[b].tunnel) {
                    const int SEG = 7;
                    f32 R = ROAD_HW + 1.0f, top = TUN_H, Ro = R + 28.0f, topo = top + 32.0f; /* (wide: covers the seams beside the mouth) */
                    for (int k = 0; k < SEG; k++) {
                        f32 a0 = 3.14159265f * k / SEG, a1 = 3.14159265f * (k + 1) / SEG;
                        Vec3 r[4] = {
                            v3(pa.x + uxa * R * cosf(a0), pa.y - 0.45f + top * sinf(a0), pa.z + uza * R * cosf(a0)),
                            v3(pa.x + uxa * Ro * cosf(a0), pa.y - 0.45f + topo * sinf(a0), pa.z + uza * Ro * cosf(a0)),
                            v3(pa.x + uxa * Ro * cosf(a1), pa.y - 0.45f + topo * sinf(a1), pa.z + uza * Ro * cosf(a1)),
                            v3(pa.x + uxa * R * cosf(a1), pa.y - 0.45f + top * sinf(a1), pa.z + uza * R * cosf(a1)),
                        };
                        f32 ruv[8] = {k / 2.0f, 0, k / 2.0f, 1.5f, (k + 1) / 2.0f, 1.5f, (k + 1) / 2.0f, 0};
                        u32 rc[4] = {0x8a8070, 0xb0a890, 0xb0a890, 0x8a8070};
                        mb_texture(&mb, t_rock);
                        mb_quad4(&mb, r, ruv, rc);
                    }
                }
            }
            if (g_path[a].tunnel && g_path[b].tunnel) { /* rock arch over the road: a cave */
                const int SEG = 7;
                f32 R = ROAD_HW + 1.0f, top = TUN_H;
                Vec3 A = v3_add(o, pa), B = v3_add(o, pb);
                Vec3 al = EDGE(A, uxa, uza, -R, -0.45f), ar = EDGE(A, uxa, uza, R, -0.45f);
                Vec3 bl = EDGE(B, uxb, uzb, -R, -0.45f), br = EDGE(B, uxb, uzb, R, -0.45f);
                /* the terrain does not exist here for the car: road, walls and roof as triangles */
                cquad(al, bl, br, ar, S_ROAD);
                cquad(al, v3(al.x, al.y + top, al.z), v3(bl.x, bl.y + top, bl.z), bl, S_WALL);
                cquad(br, v3(br.x, br.y + top, br.z), v3(ar.x, ar.y + top, ar.z), ar, S_WALL);
                cquad(v3(al.x, al.y + top, al.z), v3(ar.x, ar.y + top, ar.z), v3(br.x, br.y + top, br.z),
                      v3(bl.x, bl.y + top, bl.z), S_WALL);
                for (int k = 0; k < SEG; k++) {
                    f32 a0 = 3.14159265f * k / SEG, a1 = 3.14159265f * (k + 1) / SEG;
                    f32 c0 = cosf(a0), s0_ = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
                    Vec3 r[4] = {
                        v3(pa.x + uxa * R * c0, pa.y + top * s0_, pa.z + uza * R * c0),
                        v3(pb.x + uxb * R * c0, pb.y + top * s0_, pb.z + uzb * R * c0),
                        v3(pb.x + uxb * R * c1, pb.y + top * s1, pb.z + uzb * R * c1),
                        v3(pa.x + uxa * R * c1, pa.y + top * s1, pa.z + uza * R * c1),
                    };
                    f32 ruv[8] = {k / 3.0f, vlen * 0.5f, k / 3.0f, vlen * 0.5f + 0.5f, (k + 1) / 3.0f, vlen * 0.5f + 0.5f,
                                  (k + 1) / 3.0f, vlen * 0.5f};
                    u32 rc[4] = {0x9a9080, 0x9a9080, 0x9a9080, 0x9a9080}; /* a little darker inside the cave */
                    mb_texture(&mb, t_rock);
                    mb_quad4(&mb, r, ruv, rc);
                }
            }
#undef EDGE
            vlen += l / 14.0f;
        }
        Model *m = mb_finish(&mb, "road");
        if (m) add_inst(m, m4_translate(o), v3_add(o, v3(0, 10, 0)), 4.0f * CH + 30.0f);
    }
}


/* LEGO Racers-style net fences on posts along the road where the ground drops away
 * (embankments, cliff edges, beaches) - decoration only, the road edge stays open */
/* net fence along the roads where the land drops away: one smashable piece per 4 samples (a model 10 long along
 * x, stretched to fit), a wall you bump into - and a car going fast enough knocks it over */
static Model *g_netfence;
static void road_fences(int first, int count, int loop) {
    if (!g_netfence) {
        u32 t_net = texcache_get("gamedata/racec0r1/mesh.brt");
        MeshBuilder mb;
        const f32 H = 3.2f;
        mb_begin(&mb, g_a, 12.0f);
        if (t_net) {
            mb_texture(&mb, t_net);
            Vec3 p[4] = {v3(0, 0, 0), v3(0, H, 0), v3(10, H, 0), v3(10, 0, 0)};
            Vec3 q[4] = {v3(10, 0, 0), v3(10, H, 0), v3(0, H, 0), v3(0, 0, 0)};
            f32 uv[8] = {0, 1, 0, 0, 10.0f / 6.0f, 0, 10.0f / 6.0f, 1}, uq[8] = {10.0f / 6.0f, 1, 10.0f / 6.0f, 0, 0, 0, 0, 1};
            u32 c[4] = {0xffffff, 0xffffff, 0xffffff, 0xffffff};
            mb_quad4(&mb, p, uv, c);
            mb_quad4(&mb, q, uq, c);
        }
        mb_texture(&mb, 0);
        mb_box(&mb, v3(-0.4f, -0.5f, -0.4f), v3(0.4f, H + 0.6f, 0.4f), 0x3a2414);
        g_netfence = mb_finish(&mb, "net fence");
        if (!g_netfence) return;
    }
    for (int side = -1; side <= 1; side += 2)
        for (int s = 0; s < count; s += 4) {
            if (!loop && s + 4 >= count) break;
            int a = first + s, b = first + (s + 4) % count;
            if (g_path[a].tunnel || g_path[b].tunnel || g_path[a].board || g_path[b].board) continue;
            if (g_w->nbrk >= 1590 || g_w->ninst >= MAX_INST - 50) return;
            f32 uxa, uza, uxb, uzb;
            side_at(first, count, loop, s, &uxa, &uza);
            side_at(first, count, loop, (s + 4) % count, &uxb, &uzb);
            f32 W = ROAD_HW + 1.5f;
            f32 ax = g_path[a].x + uxa * W * side, az = g_path[a].z + uza * W * side;
            f32 bx = g_path[b].x + uxb * W * side, bz = g_path[b].z + uzb * W * side;
            /* only where the land outside the road is clearly lower than the road */
            if (other_road(ax, az, a, ROAD_HW + 6.0f) || other_road(bx, bz, b, ROAD_HW + 6.0f)) continue; /* junction: keep it open */
            f32 outside = isl_h(g_path[a].x + uxa * (W + 16) * side, g_path[a].z + uza * (W + 16) * side);
            if (outside > g_path[a].h - 1.5f) continue;
            Vec3 p0 = v3(g_ic.x + ax, g_path[a].h + 0.4f, g_ic.z + az), p1 = v3(g_ic.x + bx, g_path[b].h + 0.4f, g_ic.z + bz);
            f32 dx = p1.x - p0.x, dy = p1.y - p0.y, dz = p1.z - p0.z, len = sqrtf(dx * dx + dz * dz);
            if (len < 1.0f) continue;
            f32 k = len / 10.0f, cx = dx / len, cz = dz / len;
            /* model x -> along the piece (stretched, following the slope), y up, z across */
            Mat4 xf = {{dx / 10.0f, dy / 10.0f, dz / 10.0f, 0, 0, 1, 0, 0, -cz, 0, cx, 0, p0.x, p0.y, p0.z, 1}};
            (void)k;
            brk_begin();
            add_inst(g_netfence, xf, v3_scale(v3_add(p0, p1), 0.5f), len * 0.6f + 2.0f);
            cquad(p0, v3(p0.x, p0.y + 3.2f, p0.z), v3(p1.x, p1.y + 3.2f, p1.z), p1, 1);
            brk_end(MAX(3.0f, len * 0.45f));
            g_w->brk[g_w->nbrk - 1].p = v3_scale(v3_add(p0, p1), 0.5f);
        }
}

#define SEA_MARGIN 450.0f
static f32 g_dun_x, g_dun_z; /* (tentative: defined in gen/dungeon.c, set by dun_hole() before water()) */
#define SHAFT_X (g_ic.x + g_dun_x) /* the dungeon's shaft, its half size + its walls */
#define SHAFT_Z (g_ic.z + g_dun_z)
#define SHAFT_R 7.5f
/* is the sea here (island-local)? outside the island, or low ground - but never the space base's cutting */
static int sea_at(f32 x, f32 z) {
    if (fabsf(x) > ISL_HALF || fabsf(z) > ISL_HALF) return 1;
    int ix = CLAMP((int)((x + ISL_HALF) / ISL_CELL + 0.5f), 0, ISL_N - 1), iz = CLAMP((int)((z + ISL_HALF) / ISL_CELL + 0.5f), 0, ISL_N - 1);
    if (g_ugm[hf_index(ix, iz)]) return 0;
    return isl_h(x, z) < 0.3f;
}
static void water(void) {
    /* tiles of 150, each made of 25-unit pieces where there is sea (no water plane lying under the land: it showed
     * in the tunnel down to the space base, which goes below the sea's level) */
    const f32 T = 150.0f, P = 25.0f;
    for (f32 z = -ISL_HALF - SEA_MARGIN; z < ISL_HALF + SEA_MARGIN; z += T)
        for (f32 x = -ISL_HALF - SEA_MARGIN; x < ISL_HALF + SEA_MARGIN; x += T) {
            MeshBuilder mb;
            int any = 0;
            mb_begin(&mb, g_a, T + 10.0f);
            if (t_water) mb_texture(&mb, t_water);
            for (f32 pz = 0; pz < T; pz += P)
                for (f32 px = 0; px < T; px += P) {
                    int wet = 0;
                    for (int k = 0; k < 9 && !wet; k++) wet = sea_at(x + px + (k % 3) * P * 0.5f, z + pz + (k / 3) * P * 0.5f);
                    if (!wet) continue;
                    /* 16-12: the dungeon's shaft (gen/dungeon.c) goes down through the sea's level: no water inside it (the piece
                     * round it in 5 x 5 bits, the ones in the shaft left out) */
                    f32 sx = g_ic.x + x + px - SHAFT_X, sz = g_ic.z + z + pz - SHAFT_Z;
                    int near_shaft = sx < SHAFT_R && sx + P > -SHAFT_R && sz < SHAFT_R && sz + P > -SHAFT_R;
                    f32 Q = near_shaft ? 5.0f : P;
                    for (f32 qz = 0; qz < P; qz += Q)
                        for (f32 qx = 0; qx < P; qx += Q) {
                            if (near_shaft && fabsf(sx + qx + Q * 0.5f) < SHAFT_R && fabsf(sz + qz + Q * 0.5f) < SHAFT_R) continue;
                            f32 ax = px + qx, az = pz + qz;
                            mb_quad_uv(&mb, v3(ax, -0.6f, az), v3(ax, -0.6f, az + Q), v3(ax + Q, -0.6f, az + Q), v3(ax + Q, -0.6f, az),
                                       (g_ic.x + x + ax) / 40.0f - (f32)(int)((g_ic.x + x) / 40.0f), (g_ic.z + z + az) / 40.0f - (f32)(int)((g_ic.z + z) / 40.0f),
                                       (g_ic.x + x + ax + Q) / 40.0f - (f32)(int)((g_ic.x + x) / 40.0f), (g_ic.z + z + az + Q) / 40.0f - (f32)(int)((g_ic.z + z) / 40.0f),
                                       t_water ? 0x4a90e0 : 0x2060c0, 1.0f);
                        }
                    any = 1;
                }
            Model *m = any ? mb_finish(&mb, "sea") : NULL;
            Vec3 o = v3(g_ic.x + x, 0, g_ic.z + z);
            if (m) add_inst(m, m4_translate(o), v3_add(o, v3(T * 0.5f, 0, T * 0.5f)), T * 0.75f);
        }
}
