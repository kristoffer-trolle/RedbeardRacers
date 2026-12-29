/* 18-12: the painted sign over the street in Pirate Harbour - two steel posts on the grass beside the road (not on
 * the pavement), lattice beams across high up, the big board between them (World.psign_*: the picture on it is the game's,
 * game/paintsign.c, drawn on both faces), and at the foot of one post a computer: {X} there opens the painting.
 * Local space: x across the road (s), z along it (u), y up; origin = the road's middle on the ground. World coordinates in. */
#define PS_AT_X (-1744.0f) /* (the spot in the player's screenshot) */
#define PS_AT_Z (-83.0f)
#define PS_DIR_X (-1.0f) /* the way he looked (west, the houses on his left) */
#define PS_DIR_Z 0.0f
#define PS_PC_SIDE (-1.0f) /* the computer: the post on his right (the grass side; local x = s, his right is -s) */
#define PS_AHEAD 30.0f     /* the gantry this far on along the road from that spot (in the direction he looked) */
#define PS_POST 24.5f      /* the posts: this far out from the road's middle (ROAD_HW 20 = lanes + pavement) */
#define PS_BOTTOM 17.0f    /* the board's bottom over the road */
#define PS_W 16.0f         /* the board: half width 16 (64 cells of 0.5), 16 high (32 cells) */
#define PS_H 16.0f
static void paint_sign_gen(void) {
    if (!g_w->lane || g_w->nlroad < 1) return;
    int best = -1;
    f32 bd = 1e30f;
    for (int i = 0; i < g_w->nlane; i++) {
        f32 dx = g_w->lane[i].x - PS_AT_X, dz = g_w->lane[i].z - PS_AT_Z, d = dx * dx + dz * dz;
        if (d < bd) bd = d, best = i;
    }
    if (best < 0 || bd > 40.0f * 40.0f) { LOG("paint sign: no road near %.0f %.0f", PS_AT_X, PS_AT_Z); return; }
    int r = 0; /* (the road the sample is on: its neighbours) */
    for (int k = 0; k < g_w->nlroad; k++)
        if (best >= g_w->lroad[k].first && best < g_w->lroad[k].first + g_w->lroad[k].n) r = k;
    int f0 = g_w->lroad[r].first, n = g_w->lroad[r].n;
    int ia = f0 + MAX(0, best - f0 - 2), ib = f0 + MIN(n - 1, best - f0 + 2);
    Vec3 u = v3_norm(v3(g_w->lane[ib].x - g_w->lane[ia].x, 0, g_w->lane[ib].z - g_w->lane[ia].z));
    if (plat_getenv("BRW_PSIGN_FLIP")) u = v3_scale(u, -1.0f);
    if (u.x * PS_DIR_X + u.z * PS_DIR_Z < 0) u = v3_scale(u, -1.0f); /* (the way he looked in the screenshot) */
    /* on along the road to the gantry's spot */
    int step = (int)(PS_AHEAD / 4.0f), at = best - f0;
    at = v3_dot(v3_sub(g_w->lane[ib], g_w->lane[ia]), u) > 0 ? MIN(n - 1, at + step) : MAX(0, at - step);
    Vec3 c = g_w->lane[f0 + at];
    ia = f0 + MAX(0, at - 2), ib = f0 + MIN(n - 1, at + 2);
    Vec3 u2 = v3_norm(v3(g_w->lane[ib].x - g_w->lane[ia].x, 0, g_w->lane[ib].z - g_w->lane[ia].z));
    if (v3_dot(u2, u) < 0) u2 = v3_scale(u2, -1.0f);
    u = u2;
    Vec3 s = v3(u.z, 0, -u.x); /* (x = s, y up, z = u: a proper rotation) */
    Mat4 xf = {{s.x, 0, s.z, 0, 0, 1, 0, 0, u.x, 0, u.z, 0, c.x, c.y, c.z, 1}};
    const Mat4 *old = g_cxf;
    g_cxf = &xf;
    MeshBuilder mb;
    mb_begin(&mb, g_a, 60.0f);
    const u32 STEEL = 0x5c6470, DARK = 0x3a3e46;
    const f32 b0 = PS_BOTTOM, b1 = PS_BOTTOM + PS_H, top = b1 + 2.2f;
    for (int sd = -1; sd <= 1; sd += 2) { /* the posts (from under the ground: it may fall away from the road) and a foot plate */
        f32 x = sd * PS_POST;
        Vec3 wp = m4_point(&xf, v3(x, 0, 0));
        f32 gy = isl_h(wp.x - g_ic.x, wp.z - g_ic.z) - c.y;
        mb_box(&mb, v3(x - 0.8f, gy - 4.0f, -0.8f), v3(x + 0.8f, top, 0.8f), STEEL);
        mb_box(&mb, v3(x - 1.6f, gy - 0.5f, -1.6f), v3(x + 1.6f, gy + 0.4f, 1.6f), DARK);
        cbox(v3(x - 0.8f, gy - 4.0f, -0.8f), v3(x + 0.8f, top, 0.8f));
        mb_box(&mb, v3(x - 1.0f, top, -1.0f), v3(x + 1.0f, top + 0.4f, 1.0f), DARK); /* (a cap) */
    }
    for (int k = 0; k < 2; k++) { /* two lattice beams across: under and over the board, with diagonals between their rails */
        f32 y = k ? b1 + 0.6f : b0 - 2.2f;
        for (int z = -1; z <= 1; z += 2) mb_box(&mb, v3(-PS_POST, y, z * 0.7f - 0.15f), v3(PS_POST, y + 0.35f, z * 0.7f + 0.15f), STEEL),
                                         mb_box(&mb, v3(-PS_POST, y + 1.25f, z * 0.7f - 0.15f), v3(PS_POST, y + 1.6f, z * 0.7f + 0.15f), STEEL);
        for (f32 x = -PS_POST + 1.0f; x < PS_POST - 1.0f; x += 2.0f) mb_box(&mb, v3(x - 0.12f, y + 0.35f, -0.75f), v3(x + 0.12f, y + 1.25f, 0.75f), DARK);
    }
    mb_box(&mb, v3(-PS_W - 0.6f, b0 - 0.6f, -0.45f), v3(PS_W + 0.6f, b1 + 0.6f, 0.45f), 0x2a2a2e); /* the board's frame (the picture
                                                                                                     * sits on it: z +-0.47) */
    /* the computer at the foot of the post on his right (where he came from: its screen to the road and to him) */
    const f32 px = PS_POST * PS_PC_SIDE, pz = -2.6f;
    Vec3 pw = m4_point(&xf, v3(px, 0, pz));
    f32 py = isl_h(pw.x - g_ic.x, pw.z - g_ic.z) - c.y;
    mb_box(&mb, v3(px - 1.3f, py - 1.0f, pz - 1.0f), v3(px + 1.3f, py + 2.6f, pz + 1.0f), 0xd8d8d0);           /* the stand */
    mb_box(&mb, v3(px - 1.8f, py + 2.6f, pz - 0.6f), v3(px + 1.8f, py + 5.4f, pz + 0.6f), 0x303036);           /* the monitor */
    mb_quad(&mb, v3(px + 1.5f, py + 2.9f, pz - 0.62f), v3(px + 1.5f, py + 5.1f, pz - 0.62f), v3(px - 1.5f, py + 5.1f, pz - 0.62f),
            v3(px - 1.5f, py + 2.9f, pz - 0.62f), 0x3aa0f0, 1.0f);                                             /* the screen (blue) */
    static const u32 k_dab[4] = {0xA8261C, 0xD9A52B, 0x2A8A3A, 0x24508C}; /* colour dabs on it: a painting program */
    for (int k = 0; k < 4; k++)
        mb_quad(&mb, v3(px + 1.2f - k * 0.7f, py + 3.2f, pz - 0.64f), v3(px + 1.2f - k * 0.7f, py + 3.7f, pz - 0.64f),
                v3(px + 0.75f - k * 0.7f, py + 3.7f, pz - 0.64f), v3(px + 0.75f - k * 0.7f, py + 3.2f, pz - 0.64f), k_dab[k], 1.0f);
    mb_box(&mb, v3(px - 1.4f, py + 2.6f, pz - 1.5f), v3(px + 1.4f, py + 2.75f, pz - 1.0f), 0x505058);          /* the keyboard ledge */
    cbox(v3(px - 1.3f, py - 1.0f, pz - 1.0f), v3(px + 1.3f, py + 2.6f, pz + 1.0f));
    Model *m = mb_finish(&mb, "paint sign");
    if (m) add_inst(m, xf, m4_point(&xf, v3(0, b0, 0)), 60.0f);
    g_cxf = old;
    g_w->psign_xf = xf;
    g_w->psign_c = m4_point(&xf, v3(0, (b0 + b1) * 0.5f, 0));
    g_w->psign_pc = m4_point(&xf, v3(px, py, pz - 2.4f));
    g_w->psign_on = 1;
    for (int i = 0; i < g_w->ninst && plat_getenv("BRW_SITES"); i++) { /* (the palms near it: their crowns in front of the board?) */
        int palm = 0;
        for (int k = 0; k < g_npalms; k++) palm |= g_w->inst[i].model == g_palms[k];
        Vec3 d = v3_sub(g_w->inst[i].pos, c);
        if (palm && v3_dot(d, u) > -110.0f && v3_dot(d, u) < 60.0f && fabsf(v3_dot(d, s)) < 60.0f)
            LOG("paint sign: a palm at %.0f %.0f (along %.0f, across %.0f, r %.0f)", g_w->inst[i].pos.x, g_w->inst[i].pos.z, v3_dot(d, u), v3_dot(d, s), g_w->inst[i].radius);
    }
    if (plat_getenv("BRW_SITES")) LOG("paint sign: over the road at %.0f %.1f %.0f (along %.2f %.2f), computer at %.0f %.1f %.0f", c.x, c.y, c.z, u.x, u.z, g_w->psign_pc.x, g_w->psign_pc.y, g_w->psign_pc.z);
}
