/* Round 69: rope bridges between the high places - the volcano's perch, a tall town tower by the volcano, the
 * witch's tree, the pirates' lookout, Robin Hood's tree, the knights' keep and Basil's black tower. Included by worldgen.c.
 * bridge_plan() runs once the building sites are known (every railing asks bridge_gap() where to open), the perch, the town
 * tower and the bridges themselves are built at the end (build_bridges). */

#define HIGH_FLOOR 94.0f
/* 16-12: the town tower stands in the town house whose door is at this spot (Redbeard stood here) - the ladder
 * comes down on this side */
#define TOWN_AT_X -1893.0f
#define TOWN_AT_Z -1.0f
static f32 g_town_lad_x = 1e9f, g_town_lad_z = 1e9f;
#define PERCH_OUT 14.0f /* the perch's middle this far out past the volcano's top edge (stairs up from the top) */
#define PERCH_UP 6.0f /* the perch's floor over the volcano's top (bridges leaving it clear the edge), a ramp up from inland */ /* the floor of the tall places (= the pirates' lookout, ~93) */


static void ba_set(int k, Vec3 c, f32 hx, f32 hz, int round) {
    g_ba_c[k] = c, g_ba_hx[k] = hx, g_ba_hz[k] = hz, g_ba_round[k] = round, g_ba_ok[k] = 1;
}

/* the volcano: along the line from its middle towards the witch's tree, the outer edge of the flat top */
static Vec3 volc_dir(void) {
    f32 vx = VOL_X * KS, vz = VOL_Z * KS, dx = g_ba_c[BA_WITCH].x - g_ic.x - vx, dz = g_ba_c[BA_WITCH].z - g_ic.z - vz, l = sqrtf(dx * dx + dz * dz);
    return l > 1 ? v3(dx / l, 0, dz / l) : v3(1, 0, 0);
}

static void bridge_plan(const Site *sites, int ns, Vec3 c) {
    ba_set(BA_ROBIN, v3(-1198.0f, HIGH_FLOOR, 50.0f), 21.0f, 21.0f, 1);
    if (g_witch_lx < 1e8f) ba_set(BA_WITCH, v3(c.x + g_witch_lx, HIGH_FLOOR, c.z + g_witch_lz), 14.0f, 14.0f, 1);
    ba_set(BA_NEST, v3(-1366.7f, 92.6f, -57.9f), 9.0f, 9.0f, 0); /* (the real spot is set when the nest is built) */
    Vec3 M = v3(c.x + MINI_X * KS, 0, c.z);
    ba_set(BA_KEEP, v3(M.x, MINI_Y + 91.0f, M.z + 24.0f), 15.0f, 13.0f, 0);
    ba_set(BA_BASIL, v3(M.x + 72.0f, HIGH_FLOOR, M.z + 40.0f), 20.0f, 20.0f, 1);
    if (g_ba_ok[BA_WITCH]) { /* the perch on the volcano's top edge */
        Vec3 d = volc_dir();
        f32 vx = VOL_X * KS, vz = VOL_Z * KS, hmax = -1e9f, rpk = 60.0f, re = 70.0f;
        for (f32 r = 30.0f; r < 110.0f; r += 1.0f) {
            f32 h = isl_h(vx + d.x * r, vz + d.z * r);
            if (h > hmax) hmax = h, rpk = r;
        }
        for (f32 r = rpk; r < 160.0f; r += 0.5f) /* (outwards from the rim's top: the crater is inside it) */
            if (isl_h(vx + d.x * r, vz + d.z * r) < hmax - 2.5f) { re = r; break; }
        ba_set(BA_VOLC, v3(c.x + vx + d.x * (re + PERCH_OUT), hmax + PERCH_UP, c.z + vz + d.z * (re + PERCH_OUT)), 12.0f, 12.0f, 1);
        if (plat_getenv("BRW_SITES")) LOG("volcano perch: top %.1f (r %.0f), edge r %.0f, at %.0f %.0f", hmax, rpk, re, g_ba_c[BA_VOLC].x, g_ba_c[BA_VOLC].z);
    }
    { /* the town tower: the town house nearest the volcano's perch; as tall as its bridge needs to clear the ground (94-125) */
        int best = -1;
        f32 bd = 1e18f, bh = HIGH_FLOOR;
        for (int i = 0; i < ns && g_ba_ok[BA_VOLC]; i++) {
            if (sites[i].kind != 2) continue;
            f32 lx = sites[i].x, lz = sites[i].z;
            if ((fabsf(lx - g_witch_lx) < 1 && fabsf(lz - g_witch_lz) < 1) || (fabsf(lx - g_barr_lx) < 1 && fabsf(lz - g_barr_lz) < 1) ||
                (fabsf(lx - g_tail_lx) < 1 && fabsf(lz - g_tail_lz) < 1) || (fabsf(lx - g_gar_lx) < 1 && fabsf(lz - g_gar_lz) < 1) || (fabsf(lx - g_ramp_lx) < 1 && fabsf(lz - g_ramp_lz) < 1) ||
                (fabsf(lx - g_party_lx) < 1 && fabsf(lz - g_party_lz) < 1) || (fabsf(lx - g_clock_lx) < 1 && fabsf(lz - g_clock_lz) < 1) || (fabsf(lx - g_radio_lx) < 1 && fabsf(lz - g_radio_lz) < 1)) continue;
            Vec3 a = g_ba_c[BA_VOLC];
            f32 dx = c.x + lx - a.x, dz = c.z + lz - a.z, d2 = dx * dx + dz * dz, l = sqrtf(d2);
            f32 fx = c.x + lx - TOWN_AT_X, fz = c.z + lz - TOWN_AT_Z;
            int forced = fx * fx + fz * fz < 22.0f * 22.0f; /* (the player's house) */
            if (!forced && (l < 80.0f || l > 320.0f)) continue;
            f32 need = HIGH_FLOOR;
            for (int pass = 0; pass < 8; pass++) { /* raise the tower until the deck (with its sag) stays 6 over the ground */
                int clear = 1;
                for (int t = 1; t < 64 && clear; t++) {
                    f32 f = t / 64.0f, y = a.y + (need - a.y) * f - 0.035f * l * 4 * f * (1 - f);
                    if (f * l < 14.0f || (1 - f) * l < 12.0f) continue; /* (on the perch / at the tower) */
                    if (isl_h(a.x + dx * f - c.x, a.z + dz * f - c.z) > y - (f * l < 40.0f ? 2.5f : 5.0f)) {
                        clear = 0;
                        if (pass == 0 && plat_getenv("BRW_SITES")) LOG("  blocked at %.0f %.0f (%.0f along): ground %.1f deck %.1f", a.x + dx * f, a.z + dz * f, f * l, isl_h(a.x + dx * f - c.x, a.z + dz * f - c.z), y);
                    }
                }
                if (clear) break;
                need += 5.0f;
            }
            if (plat_getenv("BRW_SITES")) LOG("town tower candidate %.0f %.0f: %.0f away, floor %.0f", c.x + lx, c.z + lz, l, need);
            if (need > 125.0f && !forced) continue;
            f32 score = forced ? -1e9f : l + (need - HIGH_FLOOR) * 6.0f; /* (near, and not too tall) */
            if (score < bd) bd = score, best = i, bh = need;
        }
        if (best >= 0) {
            g_town_lx = sites[best].x, g_town_lz = sites[best].z;
            f32 tx = c.x + g_town_lx, tz = c.z + g_town_lz;
            f32 fx = tx - TOWN_AT_X, fz = tz - TOWN_AT_Z;
            if (fx * fx + fz * fz < 22.0f * 22.0f) g_town_lad_x = TOWN_AT_X, g_town_lad_z = TOWN_AT_Z;
            ba_set(BA_TOWN, v3(tx, bh, tz), 10.0f, 10.0f, 0);
            g_rclear_x[4] = tx, g_rclear_z[4] = tz, g_rclear_r[4] = 24.0f;
            if (plat_getenv("BRW_SITES")) LOG("town tower at %.0f %.0f, floor %.0f", g_ba_c[BA_TOWN].x, g_ba_c[BA_TOWN].z, bh);
        }
    }
}

static void high_railing(MeshBuilder *mb, Vec3 P, int anchor, f32 skip_a, f32 skip_w) {
    f32 y = g_ba_c[anchor].y;
    int round = g_ba_round[anchor];
    f32 hx = g_ba_hx[anchor], hz = g_ba_hz[anchor];
    int n = round ? 24 : 4 * 6;
    for (int k = 0; k < n; k++) {
        Vec3 p0, p1;
        if (round) {
            f32 a0 = 6.2831853f * k / n, a1 = 6.2831853f * (k + 1) / n, r = hx - 0.5f;
            p0 = v3(cosf(a0) * r, 0, sinf(a0) * r), p1 = v3(cosf(a1) * r, 0, sinf(a1) * r);
        } else { /* 6 pieces per side */
            int sd = k / 6, j = k % 6;
            f32 x0 = -hx + 0.4f, x1 = hx - 0.4f, z0 = -hz + 0.4f, z1 = hz - 0.4f;
            f32 cx[5] = {x0, x1, x1, x0, x0}, cz[5] = {z0, z0, z1, z1, z0};
            p0 = v3(cx[sd] + (cx[sd + 1] - cx[sd]) * j / 6.0f, 0, cz[sd] + (cz[sd + 1] - cz[sd]) * j / 6.0f);
            p1 = v3(cx[sd] + (cx[sd + 1] - cx[sd]) * (j + 1) / 6.0f, 0, cz[sd] + (cz[sd + 1] - cz[sd]) * (j + 1) / 6.0f);
        }
        Vec3 mid = v3_scale(v3_add(p0, p1), 0.5f);
        if (bridge_gap(anchor, P.x + mid.x, P.z + mid.z)) continue;
        if (skip_w > 0 && fabsf(remainderf(atan2f(mid.z, mid.x) - skip_a, 6.2831853f)) < skip_w) continue;
        f32 ly = y - P.y;
        mb_box(mb, v3(p0.x - 0.3f, ly, p0.z - 0.3f), v3(p0.x + 0.3f, ly + 3.2f, p0.z + 0.3f), 0x5e3c1c);
        for (int r2 = 0; r2 < 2; r2++) {
            f32 yy = ly + 1.4f + r2 * 1.6f;
            mb_quad(mb, v3(p0.x, yy, p0.z), v3(p0.x, yy + 0.45f, p0.z), v3(p1.x, yy + 0.45f, p1.z), v3(p1.x, yy, p1.z), 0x8a5a2c, 0.9f);
        }
        cquad(v3(P.x + p0.x, y, P.z + p0.z), v3(P.x + p0.x, y + 3.4f, P.z + p0.z), v3(P.x + p1.x, y + 3.4f, P.z + p1.z), v3(P.x + p1.x, y, P.z + p1.z), S_WALL);
    }
}

/* the perch on the volcano: a round plank floor half on the top's edge, half out over the slope on posts; open inland */
static void volcano_perch(void) {
    if (!g_ba_ok[BA_VOLC]) return;
    Vec3 C = g_ba_c[BA_VOLC], d = volc_dir();
    f32 R = g_ba_hx[BA_VOLC], fy = C.y;
    Vec3 P = v3(C.x, fy - 30.0f, C.z);
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, 62.0f)) return;
    for (int k = 0; k < 16; k++) {
        f32 a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16;
        Vec3 p0 = v3(cosf(a0) * R, 30.0f, sinf(a0) * R), p1 = v3(cosf(a1) * R, 30.0f, sinf(a1) * R), cc = v3(0, 30.0f, 0);
        mb_quad(&mb, cc, p1, p0, cc, k & 1 ? 0x8a5a2c : 0x7e5226, 1.0f);
        Vec3 q0 = p0, q1 = p1;
        q0.y = q1.y = 28.8f;
        mb_quad(&mb, q0, p0, p1, q1, 0x5e3c1c, 0.8f);
        mb_quad(&mb, v3(0, 28.8f, 0), q0, q1, v3(0, 28.8f, 0), 0x4a2e17, 0.5f);
        ctri(v3(C.x, fy, C.z), v3(C.x + p1.x, fy, C.z + p1.z), v3(C.x + p0.x, fy, C.z + p0.z), S_ROAD);
    }
    for (int k = 0; k < 6; k++) { /* posts down to the slope under the outer half */
        f32 a = atan2f(d.z, d.x) + (k - 2.5f) * 0.45f, r = R - 1.5f - (k & 1) * 4.0f;
        f32 px = cosf(a) * r, pz = sinf(a) * r, gy = isl_h(C.x + px - g_ic.x, C.z + pz - g_ic.z) - 1.0f - P.y;
        if (gy > 28.5f) continue;
        mb_box(&mb, v3(px - 0.7f, MAX(gy, -55.0f), pz - 0.7f), v3(px + 0.7f, 28.8f, pz + 0.7f), 0x4a2e17);
    }
    high_railing(&mb, P, BA_VOLC, atan2f(-d.z, -d.x), 0.26f); /* (open inland: the ramp) */
    { /* the stairs up from the volcano's top (inland): steps with a sloped floor for walking, railings both sides */
        Vec3 in = v3(-d.x, 0, -d.z), sd = v3(-in.z, 0, in.x);
        const f32 W = 2.6f;
        f32 r0 = R - 0.6f, r1 = PERCH_OUT + 4.0f; /* (from the perch's edge to 4 inside the volcano's top edge) */
        f32 y0 = 30.0f, y1 = isl_h(C.x + in.x * r1 - g_ic.x, C.z + in.z * r1 - g_ic.z) + 0.05f - P.y;
        int n = MAX(4, (int)ceilf((y0 - y1) / 0.5f));
        for (int i = 0; i < n; i++) { /* step i: its top at y0 - (i+1)*dy, from r0 + i*dr to r0 + (i+1)*dr */
            f32 dr = (r1 - r0) / n, dy = (y0 - y1) / n, ra = r0 + i * dr, rb = ra + dr, yt = y0 - (i + 1) * dy;
            f32 gy = isl_h(C.x + in.x * ra - g_ic.x, C.z + in.z * ra - g_ic.z) - 1.0f - P.y;
            Vec3 a0 = v3_add(v3_scale(in, ra), v3_scale(sd, -W)), a1 = v3_add(v3_scale(in, rb), v3_scale(sd, W));
            mb_box(&mb, v3(MIN(a0.x, a1.x), MIN(gy, yt - 0.5f), MIN(a0.z, a1.z)), v3(MAX(a0.x, a1.x), yt, MAX(a0.z, a1.z)), (i & 1) ? 0x8a6038 : 0x7a5228);
        }
        for (int s2 = -1; s2 <= 1; s2 += 2) { /* railings + walls */
            Vec3 e0 = v3_add(v3_scale(in, r0), v3_scale(sd, s2 * (W + 0.2f))), e1 = v3_add(v3_scale(in, r1), v3_scale(sd, s2 * (W + 0.2f)));
            e0.y = y0, e1.y = y1;
            for (int k = 0; k <= 3; k++) {
                Vec3 q = v3_lerp(e0, e1, k / 3.0f);
                mb_box(&mb, v3(q.x - 0.22f, q.y - 0.5f, q.z - 0.22f), v3(q.x + 0.22f, q.y + 3.0f, q.z + 0.22f), 0x5e3c1c);
            }
            mb_quad(&mb, v3_add(e0, v3(0, 2.6f, 0)), v3_add(e0, v3(0, 3.0f, 0)), v3_add(e1, v3(0, 3.0f, 0)), v3_add(e1, v3(0, 2.6f, 0)), 0x8a5a2c, 0.9f);
            cquad(v3_add(P, e0), v3_add(P, v3_add(e0, v3(0, 3.0f, 0))), v3_add(P, v3_add(e1, v3(0, 3.0f, 0))), v3_add(P, e1), S_WALL);
        }
        Vec3 f0 = v3_add(v3_scale(in, r0 - 0.6f), v3_scale(sd, W)), f1 = v3_add(v3_scale(in, r1), v3_scale(sd, W));
        Vec3 g0 = v3_add(v3_scale(in, r0 - 0.6f), v3_scale(sd, -W)), g1 = v3_add(v3_scale(in, r1), v3_scale(sd, -W));
        f0.y = g0.y = y0, f1.y = g1.y = y1;
        cquad(v3_add(P, f0), v3_add(P, f1), v3_add(P, g1), v3_add(P, g0), S_ROAD); /* (a smooth slope to walk on) */
    }
    /* a skull flag */
    mb_box(&mb, v3(-0.3f, 30.0f, -0.3f), v3(0.3f, 42.0f, 0.3f), 0x5e3c1c); /* (in the middle - at the edge it stood in the bridges' way) */
    mb_box(&mb, v3(0.3f, 38.5f, -0.06f), v3(4.5f, 41.5f, 0.06f), 0x1b1b1b);
    cbox(v3(C.x - 0.3f, fy, C.z - 0.3f), v3(C.x + 0.3f, fy + 12.0f, C.z + 0.3f));
    Model *m = mb_finish(&mb, "volcano perch");
    if (m) add_inst(m, m4_translate(P), v3_add(C, v3(0, -5, 0)), 30.0f);
}

/* the town tower: a tall stone tower where a town house stood, a flat roof with a railing, a ladder towards the road */
static void town_tower(void) {
    if (!g_ba_ok[BA_TOWN]) return;
    Vec3 C = g_ba_c[BA_TOWN];
    f32 lx = C.x - g_ic.x, lz = C.z - g_ic.z, gy = 1e9f;
    for (int k = 0; k < 4; k++) gy = MIN(gy, isl_h(lx + ((k & 1) ? 10.0f : -10.0f), lz + ((k & 2) ? 10.0f : -10.0f)));
    gy = MIN(gy, isl_h(lx, lz)) - 1.0f;
    const f32 hx = g_ba_hx[BA_TOWN], top = C.y - gy;
    Vec3 P = v3(C.x, gy, C.z);
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, top + 12.0f)) return;
    tbox(&mb, t_stone, v3(-hx, 0, -hx), v3(hx, top - 1.2f, hx), 0xE8E2D4, 9.6f); /* light stone (up to the roof slab - no two faces at the same height: they flicker) */
    tbox(&mb, t_stone, v3(-hx - 0.6f, top - 1.2f, -hx - 0.6f), v3(hx + 0.6f, top, hx + 0.6f), 0x9a968c, 9.6f); /* the roof edge */
    for (int s = 0; s < 4; s++) /* windows all the way up, green shutters */
        for (f32 y = 8.0f; y < top - 6.0f; y += 11.0f)
            for (int j = -1; j <= 1; j += 2) {
                f32 u = j * 4.5f;
                Vec3 a0, a1;
                if (s == 0) a0 = v3(u - 1.6f, y, -hx - 0.12f), a1 = v3(u + 1.6f, y + 4.5f, -hx - 0.05f);
                else if (s == 1) a0 = v3(u - 1.6f, y, hx + 0.05f), a1 = v3(u + 1.6f, y + 4.5f, hx + 0.12f);
                else if (s == 2) a0 = v3(-hx - 0.12f, y, u - 1.6f), a1 = v3(-hx - 0.05f, y + 4.5f, u + 1.6f);
                else a0 = v3(hx + 0.05f, y, u - 1.6f), a1 = v3(hx + 0.12f, y + 4.5f, u + 1.6f);
                mb_box(&mb, a0, a1, 0x2a2a3a);
            }
    cbox(v3(P.x - hx, P.y, P.z - hx), v3(P.x + hx, P.y + top, P.z + hx));
    /* the ladder towards the nearest road (ladders face the road) */
    f32 la = 0, bestd = 1e18f;
    for (int k = 0; k < g_npath; k++) {
        f32 dx = g_path[k].x - lx, dz = g_path[k].z - lz;
        if (dx * dx + dz * dz < bestd) bestd = dx * dx + dz * dz, la = atan2f(dz, dx);
    }
    if (g_town_lad_x < 1e8f) la = atan2f(g_town_lad_z - C.z, g_town_lad_x - C.x); /* 16-12: towards where the house's door was */
    f32 q = roundf(la / 1.5707963f) * 1.5707963f; /* (a square tower: straight out of one face) */
    Vec3 out = v3(cosf(q), 0, sinf(q));
    high_railing(&mb, P, BA_TOWN, q, 0.22f);
    mb_box(&mb, v3(-0.25f, top, -0.25f), v3(0.25f, top + 12.0f, 0.25f), 0x5e3c1c); /* the Jolly Roger on top */
    mb_box(&mb, v3(0.25f, top + 8.5f, -0.06f), v3(5.0f, top + 11.5f, 0.06f), 0x1b1b1b);
    Model *m = mb_finish(&mb, "town tower");
    if (m) add_inst(m, m4_translate(P), v3_add(P, v3(0, top * 0.5f, 0)), top * 0.6f);
    stack_ladder(v3(P.x + out.x * (hx + 0.45f), P.y, P.z + out.z * (hx + 0.45f)), out, top + 0.2f);
    if (plat_getenv("BRW_SITES")) LOG("town tower: ground %.1f, top %.1f, ladder out %.2f %.2f", gy, C.y, out.x, out.z);
}

/* one rope bridge from a to b (floor heights): a plank deck sagging in the middle, posts and two ropes along each side */
static void rope_bridge(Vec3 a, Vec3 b) {
    Vec3 mid = v3_scale(v3_add(a, b), 0.5f), d = v3_sub(b, a);
    f32 L = sqrtf(d.x * d.x + d.z * d.z), sag = 0.035f * L;
    if (L < 4) return;
    Vec3 f = v3(d.x / L, 0, d.z / L), sd = v3(-f.z, 0, f.x);
    int n = (int)(L / 2.4f) + 1;
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, L * 0.5f + sag + 12.0f)) return;
    Vec3 pp = v3(0, 0, 0), pl = pp, pr = pp;
    for (int i = 0; i <= n; i++) {
        f32 t = (f32)i / n;
        Vec3 p = v3(a.x + d.x * t, a.y + d.y * t - sag * 4 * t * (1 - t), a.z + d.z * t); /* (world) */
        Vec3 l = v3_add(p, v3_scale(sd, BRIDGE_HW)), r = v3_sub(p, v3_scale(sd, BRIDGE_HW));
        Vec3 lo = v3_sub(l, mid), ro = v3_sub(r, mid);
        if (i > 0) {
            Vec3 plo = v3_sub(pl, mid), pro = v3_sub(pr, mid);
            /* a plank: most of the step, a dark gap after it */
            Vec3 e0 = v3_lerp(plo, lo, 0.82f), e1 = v3_lerp(pro, ro, 0.82f);
            mb_quad(&mb, plo, e0, e1, pro, (i & 1) ? 0x8a6038 : 0x7a5228, 1.0f);
            mb_quad(&mb, e0, lo, ro, e1, 0x3a2614, 1.0f);
            cquad(pl, l, r, pr, S_ROAD);
            /* the ropes (hand rope + middle rope) and side walls (collision) */
            for (int s = 0; s < 2; s++) {
                Vec3 q0 = s ? pro : plo, q1 = s ? ro : lo;
                for (int h = 0; h < 2; h++) {
                    f32 y = h ? 2.6f : 1.3f;
                    mb_quad(&mb, v3_add(q0, v3(0, y, 0)), v3_add(q0, v3(0, y + 0.22f, 0)), v3_add(q1, v3(0, y + 0.22f, 0)), v3_add(q1, v3(0, y, 0)), 0xC8B27A, 0.85f);
                }
                Vec3 w0 = s ? pr : pl, w1 = s ? r : l;
                cquad(w0, v3_add(w0, v3(0, 2.9f, 0)), v3_add(w1, v3(0, 2.9f, 0)), w1, S_WALL);
            }
        }
        if (i % 3 == 0) /* posts */
            for (int s = 0; s < 2; s++) {
                Vec3 q = s ? ro : lo;
                mb_box(&mb, v3(q.x - 0.22f, q.y - 0.3f, q.z - 0.22f), v3(q.x + 0.22f, q.y + 2.9f, q.z + 0.22f), 0x5e3c1c);
            }
        pl = l, pr = r;
    }
    Model *m = mb_finish(&mb, "rope bridge");
    if (m) add_inst(m, m4_translate(mid), mid, L * 0.5f + 4.0f);
}

static Vec3 ba_edge(int k, Vec3 dir) { /* where a bridge leaves anchor k's floor, heading along dir */
    f32 e;
    if (g_ba_round[k]) e = g_ba_hx[k] - 0.2f;
    else e = MIN(fabsf(dir.x) > 1e-3f ? g_ba_hx[k] / fabsf(dir.x) : 1e9f, fabsf(dir.z) > 1e-3f ? g_ba_hz[k] / fabsf(dir.z) : 1e9f) - 0.2f;
    return v3(g_ba_c[k].x + dir.x * e, g_ba_c[k].y, g_ba_c[k].z + dir.z * e);
}

/* the admirals' lookout: a tall pole on the guard house's roof, a round platform on top, the ladder on its own post at the edge */
#define FORT_PR 8.5f
static void fort_pole(void) {
    if (!g_fpole_ok) return;
    Vec3 F = g_fpole, ox = g_fpole_x;
    ox.y = 0, ox = v3_norm(ox);
    const f32 top = HIGH_FLOOR - F.y;
    if (top < 10.0f) return;
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, top + 14.0f)) return;
    for (int k = 0; k < 8; k++) { /* the pole: white with blue bands (the admirals' colours) */
        f32 y0 = top * k / 8, y1 = top * (k + 1) / 8;
        pbox(&mb, ART_SURF_PLASTER, v3(-1.1f, y0, -1.1f), v3(1.1f, y1, 1.1f), (k & 1) ? 0x0055BF : 0xF4F4F0); /* (19-12: a plaster surface) */
    }
    for (int k = 0; k < 4; k++) { /* braces under the platform */
        f32 a = k * 1.5707963f + 0.785f;
        Vec3 o = v3(cosf(a) * (FORT_PR - 1.5f), top - 0.8f, sinf(a) * (FORT_PR - 1.5f));
        mb_box(&mb, v3(o.x * 0.5f - 0.4f, top - 7.0f, o.z * 0.5f - 0.4f), v3(o.x * 0.5f + 0.4f, top - 0.6f, o.z * 0.5f + 0.4f), 0x5e3c1c);
    }
    Vec3 P = v3(F.x, F.y, F.z);
    for (int k = 0; k < 16; k++) { /* the floor */
        f32 a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16;
        Vec3 p0 = v3(cosf(a0) * FORT_PR, top, sinf(a0) * FORT_PR), p1 = v3(cosf(a1) * FORT_PR, top, sinf(a1) * FORT_PR), cc = v3(0, top, 0);
        mb_quad(&mb, cc, p1, p0, cc, k & 1 ? 0x8a5a2c : 0x7e5226, 1.0f);
        Vec3 q0 = p0, q1 = p1;
        q0.y = q1.y = top - 1.0f;
        mb_quad(&mb, q0, p0, p1, q1, 0x5e3c1c, 0.8f);
        mb_quad(&mb, v3(0, top - 1.0f, 0), q0, q1, v3(0, top - 1.0f, 0), 0x4a2e17, 0.5f);
        ctri(v3_add(P, cc), v3_add(P, p1), v3_add(P, p0), S_ROAD);
    }
    cbox(v3(P.x - 1.1f, P.y, P.z - 1.1f), v3(P.x + 1.1f, P.y + top - 1.0f, P.z + 1.1f));
    f32 la = atan2f(ox.z, ox.x);
    high_railing(&mb, P, BA_FORT, la, 0.24f); /* (open at the ladder) */
    mb_box(&mb, v3(-0.2f, top, -0.2f), v3(0.2f, top + 10.0f, 0.2f), 0x5e3c1c); /* the admirals' flag on top of the pole */
    mb_box(&mb, v3(0.2f, top + 7.0f, -0.06f), v3(4.2f, top + 9.6f, 0.06f), 0x0055BF);
    Model *m = mb_finish(&mb, "admiral pole");
    if (m) add_inst(m, m4_translate(P), v3_add(P, v3(0, top * 0.5f, 0)), top * 0.6f + 6.0f);
    Vec3 lf = v3_add(F, v3_scale(ox, FORT_PR + 0.5f));
    stack_ladder(lf, ox, top + 0.2f);
    if (plat_getenv("BRW_SITES")) LOG("admiral pole: roof %.1f %.1f %.1f, ladder foot %.1f %.1f, out %.2f %.2f", F.x, F.y, F.z, lf.x, lf.z, ox.x, ox.z);
}

/* round 69: a railing round the nest's top platform (18 x 18 in the nest's own frame) - open where the rope bridges come in
 * and over the two short ladders up from the rope ladders */
static void nest_railing(void) {
    if (!g_nest_ok) return;
    Vec3 C = g_ba_c[BA_NEST], A = g_nest_a, B = g_nest_b;
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, 16.0f)) return;
    const f32 h = 8.6f;
    f32 ca[5] = {-h, h, h, -h, -h}, cb[5] = {-h, -h, h, h, -h};
    for (int sd = 0; sd < 4; sd++)
        for (int j = 0; j < 6; j++) {
            f32 a0 = ca[sd] + (ca[sd + 1] - ca[sd]) * j / 6.0f, b0 = cb[sd] + (cb[sd + 1] - cb[sd]) * j / 6.0f;
            f32 a1 = ca[sd] + (ca[sd + 1] - ca[sd]) * (j + 1) / 6.0f, b1 = cb[sd] + (cb[sd + 1] - cb[sd]) * (j + 1) / 6.0f;
            Vec3 p0 = v3_add(v3_scale(A, a0), v3_scale(B, b0)), p1 = v3_add(v3_scale(A, a1), v3_scale(B, b1)), mid = v3_scale(v3_add(p0, p1), 0.5f);
            if (bridge_gap(BA_NEST, C.x + mid.x, C.z + mid.z)) continue;
            int lad = 0;
            for (int L = g_nest_lad0; L < g_nest_lad0 + 2 && L < g_w->nlad; L++) {
                Vec3 t = g_w->lad_top[L];
                lad |= (t.x - C.x - mid.x) * (t.x - C.x - mid.x) + (t.z - C.z - mid.z) * (t.z - C.z - mid.z) < 3.4f * 3.4f;
            }
            if (lad) continue;
            mb_box(&mb, v3(p0.x - 0.3f, 0, p0.z - 0.3f), v3(p0.x + 0.3f, 3.2f, p0.z + 0.3f), 0x5e3c1c);
            for (int r = 0; r < 2; r++) {
                f32 yy = 1.4f + r * 1.6f;
                mb_quad(&mb, v3(p0.x, yy, p0.z), v3(p0.x, yy + 0.45f, p0.z), v3(p1.x, yy + 0.45f, p1.z), v3(p1.x, yy, p1.z), 0x8a5a2c, 0.9f);
            }
            cquad(v3(C.x + p0.x, C.y, C.z + p0.z), v3(C.x + p0.x, C.y + 3.4f, C.z + p0.z), v3(C.x + p1.x, C.y + 3.4f, C.z + p1.z), v3(C.x + p1.x, C.y, C.z + p1.z), S_WALL);
        }
    Mat4 xf = m4_translate(C);
    add_inst(mb_finish(&mb, "nest_rail"), xf, C, 14.0f);
}

static void build_bridges(void) {
    nest_railing();
    if (g_fpole_ok) ba_set(BA_FORT, v3(g_fpole.x, HIGH_FLOOR, g_fpole.z), FORT_PR, FORT_PR, 1);
    fort_pole();
    volcano_perch();
    if (g_ba_ok[BA_FORT]) add_wspot(v3_add(g_ba_c[BA_FORT], v3(-3.5f, 0.3f, 2.5f)), WSPOT_PISTOL5); /* round 69: a pistol up top (5 min) */
    if (g_ba_ok[BA_VOLC]) {
        Vec3 d = volc_dir();
        add_wspot(v3_add(g_ba_c[BA_VOLC], v3(-d.z * 5.0f, 0.3f, d.x * 5.0f)), WSPOT_PISTOL5);
        /* round 69e: Skuddi on the other side from the pistol, facing the
         * stairs up from inland, with his QR sign (peds.c: pad bit 128) */
        const Mat4 *cx = g_cxf;
        g_cxf = NULL;
        add_post(v3_add(g_ba_c[BA_VOLC], v3(d.z * 4.0f - d.x * 5.5f, 0.05f, -d.x * 4.0f - d.z * 5.5f)), -d.x, -d.z, POST_GANG, 12 /* GROUP_PIRATES */, 0);
        post_fixed();
        g_w->posts[g_w->nposts - 1].pad |= 128;
        g_cxf = cx;
        if (plat_getenv("BRW_SITES")) LOG("skuddi: %.1f %.1f %.1f", g_w->posts[g_w->nposts - 1].pos.x, g_w->posts[g_w->nposts - 1].pos.y, g_w->posts[g_w->nposts - 1].pos.z);
    }
    town_tower();
    for (int k = 0; k < (int)(sizeof k_bridges / sizeof *k_bridges); k++) {
        int i = k_bridges[k][0], j = k_bridges[k][1];
        if (!g_ba_ok[i] || !g_ba_ok[j]) continue;
        Vec3 d = v3_sub(g_ba_c[j], g_ba_c[i]);
        d.y = 0;
        d = v3_norm(d);
        Vec3 a = ba_edge(i, d), b = ba_edge(j, v3_scale(d, -1.0f));
        rope_bridge(a, b);
        if (plat_getenv("BRW_SITES")) LOG("rope bridge %d: %.0f %.1f %.0f -> %.0f %.1f %.0f (%.0f long)", k, a.x, a.y, a.z, b.x, b.y, b.z, v3_len(v3_sub(b, a)));
    }
}
