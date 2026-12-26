/* Part of worldgen.c - included there, one translation unit (it shares the generator's state and helpers).
 * The underground space base: the ramp cut into the ground (ug_cut), the cavern, its buildings and spaceships. */

/* ---- the underground space base ---- */
static int g_ug_end = -1; /* the road sample where the ramp starts */
#define UG_LANE_MAX 240 /* traffic samples down the ramp and once round the cavern (World.lane) */
/* the ramp: from the road's end E (island-local) straight towards the cavern, ending at its edge Q; floor height at
 * t (0..1) goes from the road's height down to UG_Y */
static void ug_ramp(f32 *ex, f32 *ez, f32 *h0, f32 *dx, f32 *dz, f32 *len) {
    int e = g_ug_end >= 0 ? g_ug_end : 0;
    *ex = g_path[e].x; *ez = g_path[e].z; *h0 = g_path[e].h;
    f32 cx = UG_CX * KS - *ex, cz = UG_CZ * KS - *ez, cl = sqrtf(cx * cx + cz * cz) + 1e-3f;
    *dx = cx / cl; *dz = cz / cl;
    *len = cl - UG_R + 2.0f;
}
static f32 ug_floor(f32 h0, f32 t) { return h0 + (UG_Y - h0) * t; }
static void ug_cut(void) { /* the ramp's corridor in the ground: open cutting / tunnel under the ground */
    memset(g_ugm, 0, sizeof g_ugm);
    f32 ex, ez, h0, dx, dz, len;
    if (g_ug_end < 0) return;
    ug_ramp(&ex, &ez, &h0, &dx, &dz, &len);
    /* open or covered is decided per cross-section (by the ground on the centre line), so a row is never half
     * cut and half roof - that left holes beside the tunnel mouth where you could look down into nothing */
    static u8 rowcut[512];
    int nrow = MIN(512, (int)len + 1);
    for (int a = 0; a < nrow; a++) {
        f32 x = ex + dx * a, z = ez + dz * a;
        int k = hf_index(CLAMP((int)((x + ISL_HALF) / ISL_CELL + 0.5f), 0, ISL_N - 1), CLAMP((int)((z + ISL_HALF) / ISL_CELL + 0.5f), 0, ISL_N - 1));
        rowcut[a] = g_hd[k] - ug_floor(h0, (f32)a / len) < 15.0f;
    }
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N; ix++) {
            f32 vx = -ISL_HALF + ix * ISL_CELL - ex, vz = -ISL_HALF + iz * ISL_CELL - ez;
            f32 along = vx * dx + vz * dz, across = fabsf(-vx * dz + vz * dx);
            if (along < 1.0f || along > len || across > UG_RW + 4.0f) continue; /* (not before the ramp: the road is there) */
            f32 fl = ug_floor(h0, MAX(0.0f, along) / len);
            int k = hf_index(ix, iz);
            /* open to the sky (the cutting): no ground drawn there; deeper: ground over the tunnel. Either way the
             * ground is only "roof" for collision (people and cars down in it use the ramp's own triangles) */
            if (rowcut[CLAMP((int)along, 0, nrow - 1)]) { /* the cutting: the ground goes down out of the way (not drawn) */
                g_ugm[k] = 2;
                g_hd[k] = MIN(g_hd[k], fl - 1.5f);
            } else {
                g_ugm[k] = 1;
                g_roof[k] = 1;
            }
        }
}
/* place a ripped model at island-local (x, z) on height y, scaled to the given height */
static void ug_prop(const char *rel, f32 x, f32 z, f32 y, f32 height, f32 yaw, int collide) {
    Model *m = model_load(g_a, g_root, rel);
    if (!m) return;
    f32 h = m->h->bmax[1] - m->h->bmin[1];
    f32 big = MAX(m->h->bmax[0] - m->h->bmin[0], m->h->bmax[2] - m->h->bmin[2]);
    h = MAX(h, big * 0.3f); /* a flat piece is scaled by its size, not by its (tiny) height */
    place_model(m, height / (h > 0.1f ? h : 1.0f), g_ic, x, z, y, yaw, 1.0f, collide);
}
/* the ground beside the ramp at distance a along it (the wall tops follow it) */
static f32 ug_ground(f32 ex, f32 ez, f32 dx, f32 dz, f32 a) {
    f32 sx = -dz, sz = dx;
    f32 g = MAX(isl_h(ex + dx * a + sx * (UG_RW + 6), ez + dz * a + sz * (UG_RW + 6)),
                isl_h(ex + dx * a - sx * (UG_RW + 6), ez + dz * a - sz * (UG_RW + 6)));
    return MAX(g, g_nat[hf_index(CLAMP((int)((ex + dx * a + ISL_HALF) / ISL_CELL + 0.5f), 0, ISL_N - 1),
                                 CLAMP((int)((ez + dz * a + ISL_HALF) / ISL_CELL + 0.5f), 0, ISL_N - 1))]);
}
static void space_base(Vec3 c) {
    f32 ex, ez, h0, dx, dz, len;
    if (g_ug_end < 0) return;
    ug_ramp(&ex, &ez, &h0, &dx, &dz, &len);
    Vec3 C = v3(c.x + UG_CX * KS, UG_Y, c.z + UG_CZ * KS);
    g_w->ug_c = C;
    g_w->ug_r = UG_R;
    g_w->ug_road_r = UG_R - 19.0f;
    g_w->ug_ra = v3(c.x + ex, h0, c.z + ez);
    g_w->ug_rb = v3(c.x + ex + dx * len, UG_Y, c.z + ez + dz * len);
    u32 t_conc = texcache_get("gamedata/racec2r0/ktbrick.brt");
    MeshBuilder mb;
    /* the ramp and tunnel: concrete walls, a road floor, a ceiling with lights where it is under the ground */
    if (mb_begin(&mb, g_a, len + 40.0f)) {
        Vec3 o = v3(c.x + ex, 0, c.z + ez);
        f32 sx = -dz, sz = dx; /* across */
        int nseg = (int)(len / 6.0f) + 1, portal = 0;
        for (int k = 0; k < nseg; k++) {
            f32 t0 = (f32)k / nseg, t1 = (f32)(k + 1) / nseg;
            f32 a0 = t0 * len, a1 = t1 * len, y0 = ug_floor(h0, t0), y1 = ug_floor(h0, t1);
            Vec3 p0 = v3(dx * a0, y0, dz * a0), p1 = v3(dx * a1, y1, dz * a1);
            f32 ground = ug_ground(ex, ez, dx, dz, a0), ground1 = ug_ground(ex, ez, dx, dz, a1);
            int cix = CLAMP((int)((ex + dx * (a0 + 3.0f) + ISL_HALF) / ISL_CELL + 0.5f), 0, ISL_N - 1);
            int ciz = CLAMP((int)((ez + dz * (a0 + 3.0f) + ISL_HALF) / ISL_CELL + 0.5f), 0, ISL_N - 1);
            int covered = g_ugm[hf_index(cix, ciz)] == 1 || (a0 > 30.0f && !g_ugm[hf_index(cix, ciz)]); /* as the ground was cut */
            /* (the wall stands at least 3 over the road - but not out at the start, where the road is still on the ground: there
             * the lip and its apron hung 3.8 in the air beside the road) */
            const f32 mw0 = 3.0f * MIN(1.0f, a0 / 18.0f), mw1 = 3.0f * MIN(1.0f, a1 / 18.0f);
            f32 top = covered ? y0 + UG_TOP : MAX(ground, y0 + mw0) + 0.8f;
            f32 top1 = covered ? y1 + UG_TOP : MAX(ground1, y1 + mw1) + 0.8f; /* (per end: no steps between the pieces) */
            /* floor: the road */
            const f32 RW = UG_RW + 0.6f; /* (out under the walls at UG_RW + 0.5: no slit to look through at the foot of the wall) */
            Vec3 f4[4] = {v3(p0.x - sx * RW, y0 + 0.45f, p0.z - sz * RW), v3(p1.x - sx * RW, y1 + 0.45f, p1.z - sz * RW),
                          v3(p1.x + sx * RW, y1 + 0.45f, p1.z + sz * RW), v3(p0.x + sx * RW, y0 + 0.45f, p0.z + sz * RW)};
            f32 uv[8] = {0, a0 / 20, 0, a1 / 20, 1, a1 / 20, 1, a0 / 20};
            u32 cc[4] = {0xd0d0d0, 0xd0d0d0, 0xe8e8e8, 0xe8e8e8};
            mb_texture(&mb, t_road);
            mb_quad4(&mb, f4, uv, cc);
            cquad(v3_add(o, v3(f4[0].x, y0, f4[0].z)), v3_add(o, v3(f4[1].x, y1, f4[1].z)), v3_add(o, v3(f4[2].x, y1, f4[2].z)),
                  v3_add(o, v3(f4[3].x, y0, f4[3].z)), S_ROAD);
            if ((k >> 1) & 1) /* the dashed line */
                mb_quad(&mb, v3(p0.x - sx * 0.35f, y0 + 0.5f, p0.z - sz * 0.35f), v3(p1.x - sx * 0.35f, y1 + 0.5f, p1.z - sz * 0.35f),
                        v3(p1.x + sx * 0.35f, y1 + 0.5f, p1.z + sz * 0.35f), v3(p0.x + sx * 0.35f, y0 + 0.5f, p0.z + sz * 0.35f), 0xE8DCB0, 1.0f);
            for (int sd = -1; sd <= 1; sd += 2) { /* the walls (both faces), black and yellow hazard stripes at the foot */
                Vec3 w0 = v3(p0.x + sx * sd * (UG_RW + 0.5f), y0 - 1.0f, p0.z + sz * sd * (UG_RW + 0.5f));
                Vec3 w1 = v3(p1.x + sx * sd * (UG_RW + 0.5f), y1 - 1.0f, p1.z + sz * sd * (UG_RW + 0.5f));
                Vec3 q[4] = {w0, v3(w0.x, top, w0.z), v3(w1.x, top1, w1.z), w1};
                f32 wu[8] = {a0 / 8, 0, a0 / 8, (top - y0) / 8, a1 / 8, (top1 - y1) / 8, a1 / 8, 0};
                u32 wc[4] = {0xa8aab0, 0xc8cad0, 0xc8cad0, 0xa8aab0};
                mb_texture(&mb, t_conc);
                mb_quad4(&mb, q, wu, wc);
                Vec3 qb[4] = {q[3], q[2], q[1], q[0]};
                f32 wb[8] = {wu[6], wu[7], wu[4], wu[5], wu[2], wu[3], wu[0], wu[1]};
                mb_quad4(&mb, qb, wb, wc);
                mb_quad(&mb, v3(w0.x - sx * sd * 0.05f, y0 + 0.4f, w0.z - sz * sd * 0.05f), v3(w0.x - sx * sd * 0.05f, y0 + 1.6f, w0.z - sz * sd * 0.05f),
                        v3(w1.x - sx * sd * 0.05f, y1 + 1.6f, w1.z - sz * sd * 0.05f), v3(w1.x - sx * sd * 0.05f, y1 + 0.4f, w1.z - sz * sd * 0.05f),
                        (k & 1) ? 0x1b1b1b : 0xF2CD37, 1.0f);
                /* collision only as high as the wall you see (round 37: 12 over the road everywhere stood up out of the grass
                 * beside the open cutting - an invisible wall; now you can drive over the grass and drop in) */
                cquad(v3_add(o, w0), v3_add(o, v3(w0.x, top, w0.z)), v3_add(o, v3(w1.x, top1, w1.z)), v3_add(o, w1), S_WALL);
                if (!covered || !portal) { /* a grassy lip on top of the wall over the gap in the ground beside the cutting: out to where
                                 * the ground is whole again, sloping to its height there (it tucks in under the grass) */
                    const f32 LW = 18.0f;
                    f32 lt0 = MAX(ground, y0 + mw0) + 0.8f, lt1 = MAX(ground1, y1 + mw1) + 0.8f; /* (= top, also over the mouth) */
                    Vec3 l0 = v3(w0.x, lt0, w0.z), l1 = v3(w1.x, lt1, w1.z);
                    f32 o0 = isl_h(ex + w0.x + sx * sd * LW, ez + w0.z + sz * sd * LW) - 0.25f;
                    f32 o1 = isl_h(ex + w1.x + sx * sd * LW, ez + w1.z + sz * sd * LW) - 0.25f;
                    Vec3 l2 = v3(w1.x + sx * sd * LW, o1, w1.z + sz * sd * LW), l3 = v3(w0.x + sx * sd * LW, o0, w0.z + sz * sd * LW);
                    Vec3 lq[4] = {l0, l1, l2, l3};
                    if (sd < 0) { Vec3 t = lq[1]; lq[1] = lq[3]; lq[3] = t; }
                    f32 lu[8];
                    for (int m2 = 0; m2 < 4; m2++) { lu[m2 * 2] = lq[m2].x / 16.0f; lu[m2 * 2 + 1] = lq[m2].z / 16.0f; }
                    u32 lc[4] = {0x8ab05a, 0x8ab05a, 0x8ab05a, 0x8ab05a};
                    mb_texture(&mb, t_grass);
                    mb_quad4(&mb, lq, lu, lc);
                    if (!covered) mb_quad(&mb, v3(w0.x, top - 0.2f, w0.z), v3(w0.x, top + 0.4f, w0.z), v3(w1.x, top1 + 0.4f, w1.z), v3(w1.x, top1 - 0.2f, w1.z), 0x9a968c, 1.0f); /* coping */
                    cquad(v3_add(o, lq[0]), v3_add(o, lq[1]), v3_add(o, lq[2]), v3_add(o, lq[3]), S_GRASS);
                    if (k == 0) { /* where the ramp starts: the lip's front edge stands over the cut ground - close it down to below
                                   * the road (from the road / pavement you looked in under it, down into nothing) */
                        f32 bot = MIN(y0, o0) - 6.0f;
                        Vec3 sk[4] = {v3(w0.x, bot, w0.z), v3(w0.x, lt0, w0.z), v3(l3.x, o0 + 0.25f, l3.z), v3(l3.x, bot, l3.z)};
                        Vec3 skb[4] = {sk[3], sk[2], sk[1], sk[0]};
                        f32 su[8] = {0, 0, 0, 1, 2, 1, 2, 0};
                        u32 scol[4] = {0x5a4a32, 0x7a9a4a, 0x7a9a4a, 0x5a4a32};
                        mb_quad4(&mb, sk, su, scol);
                        mb_quad4(&mb, skb, su, scol);
                        /* and a grass apron back over the first cell before the ramp (its ground quads are left out too) */
                        f32 ab = MIN(lt0, isl_h(ex + l0.x - dx * 7.0f, ez + l0.z - dz * 7.0f) - 0.25f); /* (its back edge down on the ground) */
                        Vec3 ap[4] = {v3(l0.x, lt0, l0.z), v3(l3.x, o0, l3.z), v3(l3.x - dx * 7.0f, o0, l3.z - dz * 7.0f), v3(l0.x - dx * 7.0f, ab, l0.z - dz * 7.0f)};
                        if (sd < 0) { Vec3 t = ap[1]; ap[1] = ap[3]; ap[3] = t; }
                        f32 au[8];
                        for (int m2 = 0; m2 < 4; m2++) { au[m2 * 2] = ap[m2].x / 16.0f; au[m2 * 2 + 1] = ap[m2].z / 16.0f; }
                        mb_quad4(&mb, ap, au, lc);
                        cquad(v3_add(o, ap[0]), v3_add(o, ap[1]), v3_add(o, ap[2]), v3_add(o, ap[3]), S_GRASS); /* (you stood in it) */
                        Vec3 apb[4] = {ap[3], ap[2], ap[1], ap[0]};
                        f32 aub[8] = {au[6], au[7], au[4], au[5], au[2], au[3], au[0], au[1]};
                        mb_quad4(&mb, apb, aub, lc);
                    }
                }
            }
            if (covered) { /* the ceiling, with a light every few metres */
                Vec3 q[4] = {v3(p0.x - sx * (UG_RW + 0.5f), top, p0.z - sz * (UG_RW + 0.5f)), v3(p0.x + sx * (UG_RW + 0.5f), top, p0.z + sz * (UG_RW + 0.5f)),
                             v3(p1.x + sx * (UG_RW + 0.5f), top1, p1.z + sz * (UG_RW + 0.5f)), v3(p1.x - sx * (UG_RW + 0.5f), top1, p1.z - sz * (UG_RW + 0.5f))};
                f32 cu[8] = {0, 0, 2, 0, 2, 1, 0, 1};
                u32 c4[4] = {0x707078, 0x707078, 0x707078, 0x707078};
                mb_texture(&mb, t_conc);
                mb_quad4(&mb, q, cu, c4);
                if (k % 3 == 0)
                    mb_box(&mb, v3(p0.x - sx * 2.5f - 0.6f, top - 0.4f, p0.z - sz * 2.5f - 0.6f), v3(p0.x + sx * 2.5f + 0.6f, top, p0.z + sz * 2.5f + 0.6f), 0xfff8d8);
                if (!portal) { /* the tunnel mouth: concrete over the opening up to the ground */
                    portal = 1;
                    g_w->ug_cov = t0;
                    if (plat_getenv("BRW_SITES")) LOG("space base ramp: %.0f %.0f %.0f to %.0f %.0f %.0f, a tunnel from %.2f", g_w->ug_ra.x, g_w->ug_ra.y, g_w->ug_ra.z, g_w->ug_rb.x, g_w->ug_rb.y, g_w->ug_rb.z, t0);
                    f32 up = ground + 1.0f;
                    for (int fc = 0; fc < 2; fc++) {
                        Vec3 m4[4] = {v3(p0.x - sx * (UG_RW + 1.5f), top - 0.5f, p0.z - sz * (UG_RW + 1.5f)), v3(p0.x - sx * (UG_RW + 1.5f), up, p0.z - sz * (UG_RW + 1.5f)),
                                      v3(p0.x + sx * (UG_RW + 1.5f), up, p0.z + sz * (UG_RW + 1.5f)), v3(p0.x + sx * (UG_RW + 1.5f), top - 0.5f, p0.z + sz * (UG_RW + 1.5f))};
                        if (fc) { Vec3 t = m4[1]; m4[1] = m4[3]; m4[3] = t; t = m4[0]; m4[0] = m4[2]; m4[2] = t; }
                        f32 mu[8] = {0, 0, 0, 1, 3, 1, 3, 0};
                        u32 mc[4] = {0xb0b2b8, 0xb0b2b8, 0xb0b2b8, 0xb0b2b8};
                        mb_quad4(&mb, m4, mu, mc);
                    }
                    for (int s2 = 0; s2 < 6; s2++) /* hazard stripes over the opening */
                        mb_box(&mb, v3(p0.x - sx * (UG_RW - s2 * 3.7f) - 0.3f, top - 0.5f, p0.z - sz * (UG_RW - s2 * 3.7f) - 0.3f),
                               v3(p0.x - sx * (UG_RW - s2 * 3.7f - 1.8f) + 0.3f, top + 1.2f, p0.z - sz * (UG_RW - s2 * 3.7f - 1.8f) + 0.3f), (s2 & 1) ? 0x1b1b1b : 0xF2CD37);
                }
            }
        }
        Model *m = mb_finish(&mb, "space base ramp");
        if (m) add_inst(m, m4_translate(o), v3_add(o, v3(dx * len * 0.5f, 0, dz * len * 0.5f)), len * 0.6f + 20.0f);
    }
    /* the cavern: floor, the round road, a rock wall with the tunnel's opening, a ceiling with lights */
    if (mb_begin(&mb, g_a, UG_R + UG_H + 10.0f)) {
        const int N = 48;
        f32 tang = atan2f(-dz, -dx); /* the angle (round C) where the tunnel comes in */
        f32 half = (UG_RW + 1.0f) / UG_R;
        f32 rr0 = UG_R - 29.0f, rr1 = UG_R - 9.0f;
        for (int k = 0; k < N; k++) {
            f32 a0 = 6.2831853f * k / N, a1 = 6.2831853f * (k + 1) / N;
            Vec3 e0 = v3(cosf(a0), 0, sinf(a0)), e1 = v3(cosf(a1), 0, sinf(a1));
            { /* floor: grey moon dust */
                Vec3 q[4] = {v3(0, 0, 0), v3_scale(e1, UG_R), v3_scale(e0, UG_R), v3_scale(e0, UG_R)};
                u32 fc4[4] = {0x5e5e6c, 0x4a4a58, 0x4a4a58, 0x4a4a58};
                f32 fu[8] = {0, 0, q[1].x / 20, q[1].z / 20, q[2].x / 20, q[2].z / 20, q[2].x / 20, q[2].z / 20};
                mb_texture(&mb, t_stone);
                mb_quad4(&mb, q, fu, fc4);
                ctri(v3_add(C, q[0]), v3_add(C, q[1]), v3_add(C, q[2]), S_ROAD);
            }
            { /* the round road */
                Vec3 q[4] = {v3_add(v3_scale(e0, rr0), v3(0, 0.08f, 0)), v3_add(v3_scale(e1, rr0), v3(0, 0.08f, 0)),
                             v3_add(v3_scale(e1, rr1), v3(0, 0.08f, 0)), v3_add(v3_scale(e0, rr1), v3(0, 0.08f, 0))};
                f32 ru[8] = {0, k * 0.6f, 0, (k + 1) * 0.6f, 1, (k + 1) * 0.6f, 1, k * 0.6f};
                u32 rc[4] = {0xc8c8d0, 0xc8c8d0, 0xc8c8d0, 0xc8c8d0};
                mb_texture(&mb, t_road);
                mb_quad4(&mb, q, ru, rc);
                if (k & 1) {
                    f32 rm = (rr0 + rr1) * 0.5f;
                    mb_quad(&mb, v3_add(v3_scale(e0, rm - 0.35f), v3(0, 0.12f, 0)), v3_add(v3_scale(e1, rm - 0.35f), v3(0, 0.12f, 0)),
                            v3_add(v3_scale(e1, rm + 0.35f), v3(0, 0.12f, 0)), v3_add(v3_scale(e0, rm + 0.35f), v3(0, 0.12f, 0)), 0xE8DCB0, 1.0f);
                }
            }
            { /* round 58: a pavement on the inside of the round road (raised 0.25, kerb, walkable; pedestrians walk it -
               * worldgen adds the lane, UG_WALK_R) */
                const f32 PW0 = rr0 - UG_WALK_W, PY = 0.33f;
                Vec3 q[4] = {v3_add(v3_scale(e0, PW0), v3(0, PY, 0)), v3_add(v3_scale(e1, PW0), v3(0, PY, 0)),
                             v3_add(v3_scale(e1, rr0), v3(0, PY, 0)), v3_add(v3_scale(e0, rr0), v3(0, PY, 0))};
                f32 pu[8];
                for (int m2 = 0; m2 < 4; m2++) { pu[m2 * 2] = q[m2].x / 6.0f; pu[m2 * 2 + 1] = q[m2].z / 6.0f; }
                u32 pc[4] = {0xb8bcc8, 0xb8bcc8, 0xb8bcc8, 0xb8bcc8};
                mb_texture(&mb, t_cobble);
                mb_quad4(&mb, q, pu, pc);
                cquad(v3_add(C, v3(q[0].x, 0.25f, q[0].z)), v3_add(C, v3(q[1].x, 0.25f, q[1].z)), v3_add(C, v3(q[2].x, 0.25f, q[2].z)),
                      v3_add(C, v3(q[3].x, 0.25f, q[3].z)), S_ROAD);
                for (int kb = 0; kb < 2; kb++) { /* the kerbs (road side yellow/black like the tunnel, inner side grey) */
                    f32 r = kb ? rr0 : PW0;
                    Vec3 b0 = v3_scale(e0, r), b1 = v3_scale(e1, r);
                    Vec3 kq[4] = {b0, v3_add(b0, v3(0, PY, 0)), v3_add(b1, v3(0, PY, 0)), b1};
                    if (!kb) { Vec3 t = kq[0]; kq[0] = kq[3]; kq[3] = t; t = kq[1]; kq[1] = kq[2]; kq[2] = t; }
                    mb_quad(&mb, kq[0], kq[1], kq[2], kq[3], kb ? ((k & 1) ? 0x1b1b1b : 0xF2CD37) : 0x8a8c94, 1.0f);
                }
            }
            f32 am = (a0 + a1) * 0.5f, da = fabsf(remainderf(am - tang, 6.2831853f));
            int gap = da < half + 3.1415927f / N; /* the tunnel's opening */
            { /* the rock wall (inside face), with the opening below the tunnel's ceiling */
                f32 ybot = gap ? 12.0f : 0.0f;
                Vec3 q[4] = {v3(e0.x * UG_R, ybot, e0.z * UG_R), v3(e0.x * UG_R, UG_H, e0.z * UG_R), v3(e1.x * UG_R, UG_H, e1.z * UG_R), v3(e1.x * UG_R, ybot, e1.z * UG_R)};
                f32 wu[8] = {a0 * 8, ybot / 10, a0 * 8, UG_H / 10, a1 * 8, UG_H / 10, a1 * 8, ybot / 10};
                u32 wc[4] = {0x5a5068, 0x3a3448, 0x3a3448, 0x5a5068};
                mb_texture(&mb, t_rock);
                Vec3 qi[4] = {q[3], q[2], q[1], q[0]};
                f32 wi[8] = {wu[6], wu[7], wu[4], wu[5], wu[2], wu[3], wu[0], wu[1]};
                mb_quad4(&mb, qi, wi, wc);
                mb_quad4(&mb, q, wu, wc);
                if (!gap) cquad(v3_add(C, q[0]), v3_add(C, v3(q[1].x, 14.0f, q[1].z)), v3_add(C, v3(q[2].x, 14.0f, q[2].z)), v3_add(C, q[3]), S_WALL);
                if (gap) { /* the opening's segments are wider than the tunnel: the wall below 12 beside it (looking back up
                            * the tunnel there were holes out into nothing on both sides) */
                    f32 aw = asinf(MIN(0.99f, (UG_RW + 0.5f) / UG_R)), r0 = remainderf(a0 - tang, 6.2831853f), r1 = r0 + (a1 - a0);
                    f32 pc[2][2] = {{r0, MIN(r1, -aw)}, {MAX(r0, aw), r1}};
                    for (int pp = 0; pp < 2; pp++) {
                        if (pc[pp][1] <= pc[pp][0] + 1e-4f) continue;
                        f32 b0 = tang + pc[pp][0], b1 = tang + pc[pp][1];
                        Vec3 j[4] = {v3(cosf(b0) * UG_R, 0, sinf(b0) * UG_R), v3(cosf(b0) * UG_R, ybot + 0.2f, sinf(b0) * UG_R),
                                     v3(cosf(b1) * UG_R, ybot + 0.2f, sinf(b1) * UG_R), v3(cosf(b1) * UG_R, 0, sinf(b1) * UG_R)};
                        f32 ju[8] = {b0 * 8, 0, b0 * 8, ybot / 10, b1 * 8, ybot / 10, b1 * 8, 0};
                        Vec3 ji[4] = {j[3], j[2], j[1], j[0]};
                        f32 jiu[8] = {ju[6], ju[7], ju[4], ju[5], ju[2], ju[3], ju[0], ju[1]};
                        mb_quad4(&mb, ji, jiu, wc);
                        mb_quad4(&mb, j, ju, wc);
                        cquad(v3_add(C, j[0]), v3_add(C, v3(j[1].x, 14.0f, j[1].z)), v3_add(C, v3(j[2].x, 14.0f, j[2].z)), v3_add(C, j[3]), S_WALL);
                    }
                }
            }
            { /* the ceiling */
                Vec3 q[4] = {v3(0, UG_H, 0), v3_scale(e0, UG_R), v3_scale(e1, UG_R), v3_scale(e1, UG_R)};
                q[1].y = q[2].y = q[3].y = UG_H;
                f32 cu[8] = {0, 0, q[1].x / 25, q[1].z / 25, q[2].x / 25, q[2].z / 25, q[2].x / 25, q[2].z / 25};
                u32 c4[4] = {0x2a2636, 0x3a3448, 0x3a3448, 0x3a3448};
                mb_texture(&mb, t_rock);
                mb_quad4(&mb, q, cu, c4);
            }
            if (k % 3 == 0) { /* floodlights round the ceiling */
                Vec3 lp = v3_scale(e0, UG_R - 20.0f);
                mb_box(&mb, v3(lp.x - 2.0f, UG_H - 0.6f, lp.z - 2.0f), v3(lp.x + 2.0f, UG_H, lp.z + 2.0f), 0xfff8d8);
                mb_box(&mb, v3(lp.x - 0.2f, UG_H - 3.0f, lp.z - 0.2f), v3(lp.x + 0.2f, UG_H - 0.6f, lp.z + 0.2f), 0x3a3a3a);
            }
        }
        /* ---- the space base (classic LEGO Space: light grey, blue, trans-yellow/black, trans-blue windows) ---- */
        const u32 GR = 0xA0A5A9, BL = 0x0055BF, DG = 0x6C6E68, TY = 0xF2CD37;
        octa(&mb, 64.0f, 0.0f, 0.3f, 0x8a8f93, 0); /* base plate */
        /* command centre (round 56: moved from the middle to (CC_X, CC_Z); built round the origin, then shifted) */
        const f32 CC_X = 1.0f, CC_Z = 38.0f;
        int cc_v0 = mb.nv;
        octa(&mb, 15.0f, 0.3f, 7.0f, GR, 0);
        octa(&mb, 15.4f, 3.0f, 4.2f, BL, 0);
        octa(&mb, 11.0f, 7.0f, 12.0f, BL, 0);
        octa(&mb, 8.0f, 12.0f, 13.0f, GR, 0);
        cbox(v3_add(C, v3(CC_X - 13, 0, CC_Z - 13)), v3_add(C, v3(CC_X + 13, 13, CC_Z + 13)));
        mb_box(&mb, v3(-0.4f, 13.0f, -0.4f), v3(0.4f, 27.0f, 0.4f), DG); /* antenna mast */
        mb_box(&mb, v3(-3.5f, 22.0f, -0.2f), v3(3.5f, 26.0f, 0.2f), 0xd0d4dc); /* radar dish */
        mb_box(&mb, v3(-0.6f, 26.8f, -0.6f), v3(0.6f, 28.0f, 0.6f), 0xff3020);
        for (int k = 0; k < 8; k++) { /* windows round the blue tier */
            f32 an = k * 0.785398f + 0.39f, wx = cosf(an) * 11.05f, wz = sinf(an) * 11.05f;
            mb_box(&mb, v3(wx - 1.6f, 8.5f, wz - 1.6f), v3(wx + 1.6f, 10.8f, wz + 1.6f), 0x7ac0f0);
        }
        mb_box(&mb, v3(-3.0f, 0.3f, -15.6f), v3(3.0f, 6.5f, -15.2f), 0x3a3a3a); /* door */
        for (int vi = cc_v0; vi < mb.nv; vi++) {
            mb.v[vi].pos[0] = (s16)(mb.v[vi].pos[0] + (int)(CC_X * mb.scale));
            mb.v[vi].pos[2] = (s16)(mb.v[vi].pos[2] + (int)(CC_Z * mb.scale));
        }
        /* a hangar with a striped door facing the middle (round 55h: the east one is gone) */
        /* (round 57: the one left moved to C+(HG_X, HG_Z), its door turned to face the middle: built round the origin with the door
         * at +x, then turned (+x -> +z) and shifted) */
        const f32 HG_X = 2.0f, HG_Z = -32.0f;
        for (int hgr = 0; hgr < 1; hgr++) {
            int hg_v0 = mb.nv;
            f32 hx = 0.0f, hz = 0.0f, fx = 1.0f;
            tbox(&mb, 0, v3(hx - 10, 0.3f, hz - 13), v3(hx + 10, 14.0f, hz + 13), GR, 1);
            cbox(v3_add(C, v3(HG_X - 13, 0, HG_Z - 10)), v3_add(C, v3(HG_X + 13, 14, HG_Z + 10)));
            mb_box(&mb, v3(hx - 10.3f, 11.0f, hz - 13.3f), v3(hx + 10.3f, 12.6f, hz + 13.3f), BL); /* blue band */
            f32 df = hx + fx * 10.05f;
            mb_box(&mb, v3(MIN(df, df + fx * 0.3f), 0.3f, hz - 8), v3(MAX(df, df + fx * 0.3f), 9.5f, hz + 8), 0x2a2a30); /* door */
            for (int s2 = 0; s2 < 8; s2++) /* hazard stripes round it */
                mb_box(&mb, v3(MIN(df, df + fx * 0.5f), 9.5f, hz - 8 + s2 * 2), v3(MAX(df, df + fx * 0.5f), 10.5f, hz - 6 + s2 * 2), (s2 & 1) ? 0x1b1b1b : TY);
            mb_box(&mb, v3(hx - 3, 14.0f, hz - 3), v3(hx + 3, 15.5f, hz + 3), DG); /* roof unit */
            for (int vi = hg_v0; vi < mb.nv; vi++) { /* turn (x, z) -> (-z, x), then shift */
                s16 x = mb.v[vi].pos[0], z = mb.v[vi].pos[2];
                mb.v[vi].pos[0] = (s16)(-z + (int)(HG_X * mb.scale));
                mb.v[vi].pos[2] = (s16)(x + (int)(HG_Z * mb.scale));
            }
        }
        /* (round 55h: the radar tower is gone) */
        /* round 57: the portal (built after the cavern: portal_build) - round 58 at the player's spot west of the middle */
        /* (round 56: the UFO's landing pad is gone too) */
        Model *m = mb_finish(&mb, "space base cavern");
        if (m) add_inst(m, m4_translate(C), v3_add(C, v3(0, UG_H * 0.5f, 0)), UG_R + 20.0f);
        /* 21-12: LR's computer brick (SVv0003) either side of the command centre's door and the hangar's door */
        for (int sg = -1; sg <= 1; sg += 2) {
            bpl_prop("SVv0003", "ltgray", v3(C.x + CC_X + sg * 7.0f, C.y + 0.3f, C.z + CC_Z - 18.0f), v3(0, 0, -1), 1.6f, 1);
            bpl_prop("SVv0003", "ltgray", v3(C.x + HG_X + sg * 11.0f, C.y + 0.3f, C.z + HG_Z + 13.0f), v3(0, 0, 1), 1.6f, 1);
        }
        { /* round 58: the player's spot (-1722, -260) = C+(-40,-8), facing the tunnel's mouth in the cavern wall */
            Vec3 pp = v3(C.x - 40.0f, UG_Y + 0.3f, C.z - 8.0f);
            portal_build(0, pp, v3(g_w->ug_rb.x - pp.x, 0, g_w->ug_rb.z - pp.z));
        }
    }
    /* LEGO Space pieces from the race tracks: the glass command dome, support legs (the Ice Planet rock spires and ship
     * are on the Ice Planet now - iceplanet.c) */
    f32 lx = UG_CX * KS, lz = UG_CZ * KS;
    ug_prop("menudata/circuit6/dome1.brm", lx + 1.0f, lz + 38.0f, UG_Y + 12.5f, 12.0f, 0.0f, 0);
    ug_prop("gamedata/racec1r3/bigsup01.brm", lx - 17.0f, lz + 38.0f, /* (round 58: moved, the player's spot (-1699, -214)) */ UG_Y + 0.3f, 14.0f, 0.9f, 1);
    ug_prop("gamedata/racec1r3/sup01.brm", lx + 21.0f, lz - 31.0f, /* (round 58: moved, the player's spot (-1661, -283)) */ UG_Y + 0.3f, 12.0f, 2.1f, 1);
    /* (round 55g: the hovering spaceship dp_def moved up to the Ice Planet - iceplanet.c) */
    /* the space people of LEGO Racers live here (neutral; group 15) */
    static const f32 pp[][2] = {{-6, -20}, {6, -20}, {-30, 12}, {30, -12}, {20, 26}, {-22, -30}, {12, 18}, {-14, 16}, {44, 20}, {-44, -20}};
    for (int k = 0; k < (int)(sizeof pp / sizeof pp[0]); k++)
        add_post(v3(C.x + pp[k][0], UG_Y + 0.4f, C.z + pp[k][1]), -pp[k][0], -pp[k][1], POST_CUSTOMER, 15, 1); /* laser guns */
    if (plat_getenv("BRW_SITES")) LOG("space base: cavern %.0f %.0f %.0f, ramp from %.0f %.1f %.0f, %.0f long", C.x, C.y, C.z, c.x + ex, h0, c.z + ez, len);
}
