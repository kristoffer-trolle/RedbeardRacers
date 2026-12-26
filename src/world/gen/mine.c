/* 21-12: the mine - the way in behind the knights' castle (a pit with a ladder down, as the pyramid's) and the ladder up
 * by the mine's back wall. The mine itself (its blocks, caves, enemies) is built and run by game/mine.c; its floor, walls and ray hits
 * are world.c's (World.mine). */
#define MINE_PIT_X (-1030.0f)
#define MINE_PIT_Z 80.0f

static void mine_build(void) {
    const f32 Y = MINI_Y, H = 2.3f; /* (the knights' town's flat ground; the pit's half width) */
    const Vec3 P = v3(MINE_PIT_X, Y, MINE_PIT_Z);
    g_w->mine_lad_top = g_w->mine_lad_in = -1;
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, 12.0f)) return;
    mb_quad(&mb, v3(-H, 0.06f, -H), v3(-H, 0.06f, H), v3(H, 0.06f, H), v3(H, 0.06f, -H), 0x050403, 1.0f); /* the hole */
    for (int s = 0; s < 4; s++) { /* a low rim of grey stones */
        f32 a0 = -H - 0.7f, a1 = H + 0.7f;
        if (s == 0) mb_brick(&mb, v3(a0, 0, -H - 0.7f), v3(a1, 0.5f, -H), 0x8a8a8a, 0.8f);
        if (s == 1) mb_brick(&mb, v3(a0, 0, H), v3(a1, 0.5f, H + 0.7f), 0x8a8a8a, 0.8f);
        if (s == 2) mb_brick(&mb, v3(-H - 0.7f, 0, -H), v3(-H, 0.5f, H), 0x7a7a7a, 0.8f);
        if (s == 3) mb_brick(&mb, v3(H, 0, -H), v3(H + 0.7f, 0.5f, H), 0x7a7a7a, 0.8f);
    }
    /* a wooden frame over it (a mine's head frame) with a lantern */
    mb_box(&mb, v3(-H - 0.6f, 0.5f, H + 0.05f), v3(-H - 0.1f, 5.2f, H + 0.55f), 0x6a4426);
    mb_box(&mb, v3(H + 0.1f, 0.5f, H + 0.05f), v3(H + 0.6f, 5.2f, H + 0.55f), 0x6a4426);
    mb_box(&mb, v3(-H - 0.8f, 5.2f, H - 0.05f), v3(H + 0.8f, 5.8f, H + 0.65f), 0x5a3a20);
    mb_box(&mb, v3(-0.3f, 4.4f, H + 0.1f), v3(0.3f, 5.2f, H + 0.5f), 0xF2CD37);
    Model *m = mb_finish(&mb, "mine pit");
    if (m) add_inst(m, m4_translate(P), v3(P.x, Y + 2.0f, P.z), 8.0f);
    cbox(v3(P.x - H - 0.6f, Y + 0.5f, P.z + H + 0.05f), v3(P.x - H - 0.1f, Y + 5.2f, P.z + H + 0.55f));
    cbox(v3(P.x + H + 0.1f, Y + 0.5f, P.z + H + 0.05f), v3(P.x + H + 0.6f, Y + 5.2f, P.z + H + 0.55f));
    if (g_w->nlad < 47) {
        int L = g_w->nlad; /* the ladder down: on the pit's west side, from deep down to 3.5 over the grass (walking at it: down) */
        stack_ladder(v3(P.x - H + 0.05f, Y - 14.0f, P.z), v3(1, 0, 0), 17.5f);
        if (g_w->nlad > L) g_w->lad_down[L] = 2, g_w->lad_hw[L] = 0, g_w->mine_lad_top = L;
        L = g_w->nlad; /* the ladder up: against the mine's back wall, in the middle */
        stack_ladder(v3(MINE_X0 + (MINE_W / 2 + 0.5f) * MINE_CS, MINE_Y0, MINE_Z0 + 0.05f), v3(0, 0, 1), MINE_H - 0.5f);
        if (g_w->nlad > L) g_w->mine_lad_in = L;
    }
    g_w->mine_top = P;
    g_w->mine_out = v3(P.x + H + 2.5f, Y + 0.3f, P.z - 1.0f);
    if (plat_getenv("BRW_SITES")) LOG("mine: pit at %.0f %.1f %.0f, ladders %d/%d", P.x, Y, P.z, g_w->mine_lad_top, g_w->mine_lad_in);
}
