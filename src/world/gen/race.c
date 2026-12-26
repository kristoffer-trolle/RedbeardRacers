/* 20-12: the island race's start (game: race.c) - a chequered flag on a pole by the south coast road at the player's
 * spot, and a winners' podium beside it (1st in the middle and highest, 2nd left, 3rd right; with collision: they stand on it). */
/* 20-12 (2: you didn't notice it): moved from (-2023, -328) out to the pavement (26 from the road's middle, the ring's
 * sample at (-2000, -300)), on a flat stone square; the game draws the start/finish gate over the road and a big arrow (race.c) */
#define RACE_RX (-2000.0f) /* (the ring road's middle there) */
#define RACE_RZ (-300.0f)
static void race_site(void) {
    Vec3 ar = v3(RACE_RX - -2023.0f, 0, RACE_RZ - -328.0f); /* (towards the ring road) */
    f32 l = sqrtf(ar.x * ar.x + ar.z * ar.z);
    ar = v3(ar.x / l, 0, ar.z / l);
    const f32 fx = RACE_RX - ar.x * 26.0f, fz = RACE_RZ - ar.z * 26.0f;
    Vec3 al = v3(-ar.z, 0, ar.x); /* (along the road; model z = away from the road (-ar), x = al keeps the winding: the numbers on the
                                   * -z face read from the road) */
    /* the square: x -4 .. 18 along the road, z -3 .. 5 (away from it); its top = the highest ground under it (flat; a wall down to
     * the slope on the sea side) */
    f32 gy = -1e9f, glo = 1e9f;
    for (int i = 0; i <= 4; i++)
        for (int j = 0; j <= 2; j++) {
            f32 x = -4.0f + i * 5.5f, z = -3.0f + j * 4.0f;
            f32 h = isl_h(fx + al.x * x - ar.x * z - g_ic.x, fz + al.z * x - ar.z * z - g_ic.z);
            gy = MAX(gy, h), glo = MIN(glo, h);
        }
    gy += 0.12f;
    Mat4 xf = {{al.x, 0, al.z, 0, 0, 1, 0, 0, -ar.x, 0, -ar.z, 0, fx, gy, fz, 1}};
    const Mat4 *sx = g_cxf;
    g_cxf = &xf;
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, 40.0f)) { g_cxf = sx; return; }
    mb_box(&mb, v3(-4.0f, glo - gy - 1.5f, -3.0f), v3(18.0f, 0.0f, 5.0f), 0xb4b0a8); /* (stone grey) */
    for (int i = 0; i < 44; i++) /* a chequered edge along the road */
        mb_box(&mb, v3(-4.0f + i * 0.5f, -0.02f, -3.02f), v3(-3.5f + i * 0.5f, 0.03f, -2.5f), (i & 1) ? 0x141414 : 0xF4F4F4);
    cbox(v3(-4.0f, glo - gy - 1.5f, -3.0f), v3(18.0f, 0.0f, 5.0f));
    /* the flag: a pole and a chequered cloth (both sides) */
    mb_box(&mb, v3(-0.25f, -1.0f, -0.25f), v3(0.25f, 10.0f, 0.25f), 0xd8d8d8);
    mb_box(&mb, v3(-0.4f, 10.0f, -0.4f), v3(0.4f, 10.5f, 0.4f), 0xF2CD37);
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 4; j++)
            mb_box(&mb, v3(0.25f + i * 0.8f, 6.4f + j * 0.85f, -0.08f), v3(1.05f + i * 0.8f, 7.25f + j * 0.85f, 0.08f), ((i + j) & 1) ? 0x141414 : 0xF4F4F4);
    cbox(v3(-0.3f, -1.0f, -0.3f), v3(0.3f, 10.0f, 0.3f));
    /* the podium: 1st in the middle (x 10.4), 2nd on its left seen from the road (x 13.8), 3rd right (x 7) */
    static const f32 px[3] = {10.4f, 13.8f, 7.0f}, ph[3] = {2.6f, 1.8f, 1.1f};
    static const u32 pc[3] = {0xF2CD37, 0xC8C8D0, 0xC07A3A};
    static const char *pn[3] = {"1", "2", "3"};
    for (int k = 0; k < 3; k++) {
        Vec3 w = m4_point(&xf, v3(px[k], 0, 0));
        (void)w;
        f32 lo = -0.2f, top = ph[k]; /* (on the flat square) */
        mb_box(&mb, v3(px[k] - 1.7f, lo, -1.7f), v3(px[k] + 1.7f, top, 1.7f), 0xF0F0EC);
        mb_box(&mb, v3(px[k] - 1.72f, top - 0.35f, -1.72f), v3(px[k] + 1.72f, top, 1.72f), pc[k]); /* (a coloured rim on top) */
        sign_letters(&mb, pn[k], px[k], top - 1.6f, -1.72f - 0.02f, 0.28f, pc[k]); /* (the number on the front, facing the road; read from -z: x mirrored) */
        cbox(v3(px[k] - 1.7f, lo, -1.7f), v3(px[k] + 1.7f, top, 1.7f));
        g_w->race_pod[k] = m4_point(&xf, v3(px[k], top, 0));
    }
    Model *m = mb_finish(&mb, "race start");
    if (m) add_inst(m, xf, m4_point(&xf, v3(7, 4, 1)), 20.0f);
    g_cxf = sx;
    g_w->race_flag = v3(fx, gy, fz);
    g_w->race_pod_yaw = atan2f(-ar.z, ar.x); /* (they face the road) */
    g_w->race_on = 1;
    g_rclear_x[20] = m4_point(&xf, v3(7, 0, 0)).x, g_rclear_z[20] = m4_point(&xf, v3(7, 0, 0)).z, g_rclear_r[20] = 16.0f; /* (no props on it) */
    if (plat_getenv("BRW_SITES")) LOG("race start at %.0f %.1f %.0f, podium 1st %.0f %.1f %.0f", fx, gy, fz, g_w->race_pod[0].x, g_w->race_pod[0].y, g_w->race_pod[0].z);
}
