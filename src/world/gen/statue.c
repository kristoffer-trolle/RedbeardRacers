/* 20-12: the town house at ~(-2010, 43) is the GOLD STATUE's plinth - a tall concrete column on a stepped base, so the
 * statue (src/game/statue.c: Redbeard in gold bricks, built one coin at a time) stands over the houses round it. On the column's
 * front, down by the ground, a gold emblem with RØDSKÆG on it: walk up to it and press X to give a coin = one brick. */
static f32 g_statue_lx = 1e9f, g_statue_lz = 1e9f; /* the site (local), set by worldgen */
#define STATUE_H 20.0f /* the column's height (the statue stands on its top) */

static void statue_plinth(MeshBuilder *mb) {
    const u32 CON = 0xb8b4aa, CON2 = 0x9c988e, GOLD = 0xD9A52B, DARK = 0x3a2a10;
    const f32 by = g_by, H = STATUE_H;
    solid(mb, v3(0, 0, 0), 0, v3(-13.0f, by - 1.0f, -10.0f), v3(13.0f, by + 1.2f, 10.0f), CON2, 8.0f);   /* the steps */
    solid(mb, v3(0, 0, 0), 0, v3(-10.5f, by + 1.2f, -8.0f), v3(10.5f, by + 2.4f, 8.0f), CON, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(-8.5f, by + 2.4f, -6.0f), v3(8.5f, by + H, 6.0f), CON, 8.0f);           /* the column */
    solid(mb, v3(0, 0, 0), 0, v3(-9.6f, by + H, -7.1f), v3(9.6f, by + H + 1.2f, 7.1f), CON2, 8.0f);     /* the top */
    mb_box(mb, v3(-8.62f, by + H - 1.6f, -6.12f), v3(8.62f, by + H - 1.0f, 6.12f), GOLD);                /* a gold band round it */
    mb_box(mb, v3(-8.62f, by + 2.4f, -6.12f), v3(8.62f, by + 2.9f, 6.12f), GOLD);
    /* the emblem: a gold plate with a dark rim, RØDSKÆG in dark letters, a coin either side */
    mb_box(mb, v3(-6.2f, by + 3.6f, -6.5f), v3(6.2f, by + 8.4f, -6.0f), DARK);
    mb_box(mb, v3(-5.9f, by + 3.9f, -6.8f), v3(5.9f, by + 8.1f, -6.4f), GOLD);
    sign_letters(mb, "REDBEARD", 0.0f, by + 5.2f, -6.85f, 0.3f, DARK);
    bank_coin_pic(mb, -7.4f, by + 6.0f, -6.7f, 1.2f, 0.5f, 0);
    bank_coin_pic(mb, 7.4f, by + 6.0f, -6.7f, 1.2f, 0.5f, 0);
    if (g_cxf) {
        Vec3 o = m4_point(g_cxf, v3(0, by + H + 1.2f, 0)), f = v3_sub(m4_point(g_cxf, v3(0, 0, -1)), m4_point(g_cxf, v3(0, 0, 0)));
        g_w->statue_base = o;
        g_w->statue_yaw = atan2f(f.x, f.z); /* (the statue looks out over the emblem) */
        g_w->statue_emb = m4_point(g_cxf, v3(0, by + 1.3f, -11.5f));
        g_w->statue_on = 1;
        if (plat_getenv("BRW_SITES")) LOG("statue plinth: top %.1f %.1f %.1f, faces %.2f %.2f, emblem %.1f %.1f %.1f", o.x, o.y, o.z, f.x, f.z,
                                          g_w->statue_emb.x, g_w->statue_emb.y, g_w->statue_emb.z);
    }
}
