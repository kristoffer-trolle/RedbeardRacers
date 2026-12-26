/* 19-12 (a new dungeon - the old one under the grass with its 4 fixed rooms is gone): an Egyptian temple (the desert
 * track's sandstone bricks, painted columns, hieroglyph bands, sphinxes - "Indiana Jones") deep under the desert island.
 *  - In the pyramid's treasure chamber: a dark pit in the floor by the west wall, a ladder on the wall down into it (World.lad_down 2:
 *    walking at it climbs DOWN). (The sign outside was taken away again, 19-12.)
 *  - Down the ladder (game/dungeon.c fades to black and moves him): the hall (5x the old rooms) - columns, Johnny Thunder, a portal.
 *  - The portal: the wave room, one big room built once. Its cover pieces (DG_OBS: columns, low walls, blocks - each its own instance
 *    and its own collision triangles) are switched on and off per wave by game/dungeon.c, which also lays the traps, the enemies,
 *    the chest and the next portal. Nothing is built while playing.
 * Both rooms are far under the sea floor (no water, no terrain near): everything in world coordinates round g_dg_c. */
#define DG_HALL_Y (-100.0f)
#define DG_AR_Y (-150.0f)
#define DG_HALL_R 28.0f
#define DG_AR_R 40.0f
#define DG_T 1.5f
#define DG_PW 4.5f /* a gate's half opening */
#define DG_PH 7.5f
static f32 g_dun_x = 1e9f, g_dun_z = 1e9f; /* (roads.c: the old shaft - gone) */
static f32 g_dun_fy;
static u32 g_dt_wall, g_dt_floor, g_dt_pillar, g_dt_hier, g_dt_hier2, g_dt_glyph, g_dt_dark, g_dt_wing;
static const u32 DG_SAND = 0xE8D2A0, DG_SAND2 = 0xC8AE7C, DG_DARK = 0x8a7450;

/* a textured quad on a wall: o = its bottom corner, n = the way it faces, w x h; the texture once every `tile` along it */
static void dg_face(MeshBuilder *mb, u32 tex, Vec3 o, Vec3 n, f32 w, f32 h, f32 tile, u32 rgb) {
    Vec3 u = v3_scale(v3_cross(n, v3(0, 1, 0)), w), v = v3(0, h, 0);
    Vec3 q[4] = {o, v3_add(o, v), v3_add(v3_add(o, u), v), v3_add(o, u)};
    f32 su = w / tile;
    f32 uv[8] = {0, 1, 0, 0, su, 0, su, 1};
    u32 c[4] = {rgb, rgb, rgb, rgb};
    mb_texture(mb, tex);
    mb_quad4(mb, q, uv, c);
    mb_texture(mb, 0);
}
static void dg_solid(MeshBuilder *mb, u32 tex, Vec3 n, Vec3 x, u32 rgb, f32 tile) {
    tbox(mb, tex, n, x, rgb, tile);
    cbox(n, x);
}
static void dg_torch(MeshBuilder *mb, f32 x, f32 z, f32 nx, f32 nz) { /* on a wall, sticking out along (nx, nz) */
    f32 y = g_dun_fy + 6.0f;
    Vec3 p = v3(x + nx * 0.5f, y, z + nz * 0.5f);
    mb_box(mb, v3(p.x - 0.25f, y - 1.4f, p.z - 0.25f), v3(p.x + 0.25f, y, p.z + 0.25f), 0x4a3018);
    mb_box(mb, v3(p.x - 0.45f, y, p.z - 0.45f), v3(p.x + 0.45f, y + 0.3f, p.z + 0.45f), 0xC9A030); /* (a gold bowl) */
    mb_box(mb, v3(p.x - 0.35f, y + 0.3f, p.z - 0.35f), v3(p.x + 0.35f, y + 1.1f, p.z + 0.35f), 0xff9a20);
    mb_box(mb, v3(p.x - 0.2f, y + 1.1f, p.z - 0.2f), v3(p.x + 0.2f, y + 1.6f, p.z + 0.2f), 0xffe060);
    if (g_w->ndun_torch < 40) g_w->dun_torch[g_w->ndun_torch++] = v3(p.x, y + 0.9f, p.z);
}
/* an Egyptian column: a base, the painted shaft, a wide capital; collision round it all */
static void dg_column(MeshBuilder *mb, f32 x, f32 z, f32 h, f32 r) {
    const f32 y = g_dun_fy;
    tbox(mb, g_dt_wall, v3(x - r - 0.6f, y, z - r - 0.6f), v3(x + r + 0.6f, y + 1.0f, z + r + 0.6f), DG_SAND2, 4.0f);
    tbox(mb, g_dt_pillar, v3(x - r, y + 1.0f, z - r), v3(x + r, y + h - 1.6f, z + r), 0xffffff, MAX(4.0f, 2.0f * r));
    tbox(mb, g_dt_wall, v3(x - r - 0.9f, y + h - 1.6f, z - r - 0.9f), v3(x + r + 0.9f, y + h, z + r + 0.9f), DG_SAND, 4.0f);
    mb_box(mb, v3(x - r - 0.95f, y + h - 1.2f, z - r - 0.95f), v3(x + r + 0.95f, y + h - 0.8f, z + r + 0.95f), 0x2a6ab0); /* (a blue band) */
    cbox(v3(x - r - 0.6f, y, z - r - 0.6f), v3(x + r + 0.6f, y + h, z + r + 0.6f));
}
static Vec3 g_dg_pan[24], g_dg_pan_n[24]; /* 21-12: LR's hieroglyph panel bricks (bricks.bpl SdsrtH3) against the walls (local) */
static int g_dg_npan;
/* a closed room round (0, 0): sandstone walls with a hieroglyph band, a cobbled floor, a dark ceiling, torches */
static void dg_room(MeshBuilder *mb, f32 R, f32 h) {
    const f32 y = g_dun_fy, T = DG_T;
    dg_solid(mb, g_dt_floor, v3(-R - T, y - 1.0f, -R - T), v3(R + T, y, R + T), 0xd8c49a, 7.0f);
    dg_solid(mb, g_dt_wall, v3(-R - T, y + h, -R - T), v3(R + T, y + h + 1.0f, R + T), 0x8a7a5c, 6.0f);
    dg_solid(mb, g_dt_wall, v3(-R - T, y, -R - T), v3(R + T, y + h, -R), DG_SAND, 6.0f);
    dg_solid(mb, g_dt_wall, v3(-R - T, y, R), v3(R + T, y + h, R + T), DG_SAND, 6.0f);
    dg_solid(mb, g_dt_wall, v3(-R - T, y, -R), v3(-R, y + h, R), DG_SAND, 6.0f);
    dg_solid(mb, g_dt_wall, v3(R, y, -R), v3(R + T, y + h, R), DG_SAND, 6.0f);
    for (int s = 0; s < 4; s++) { /* the hieroglyph bands (light ones high up, dark ones low down) and a gold line between */
        Vec3 n = s == 0 ? v3(0, 0, 1) : s == 1 ? v3(0, 0, -1) : s == 2 ? v3(1, 0, 0) : v3(-1, 0, 0);
        Vec3 u = v3_cross(n, v3(0, 1, 0)); /* (along the wall) */
        Vec3 o = v3_sub(v3_scale(n, -(R - 0.04f)), v3_scale(u, R)); /* the wall's left end, seen from inside */
        dg_face(mb, g_dt_hier, v3_add(o, v3(0, y + h * 0.42f, 0)), n, 2.0f * R, 4.0f, 4.0f, 0xffffff);
        dg_face(mb, g_dt_hier2, v3_add(o, v3(0, y + 0.6f, 0)), n, 2.0f * R, 2.6f, 3.0f, 0xffffff);
        Vec3 g0 = v3_add(o, v3(0, y + h * 0.42f - 0.35f, 0)), g1 = v3_add(v3_add(g0, v3_scale(u, 2.0f * R)), v3_add(v3_scale(n, 0.2f), v3(0, 0.3f, 0)));
        mb_box(mb, v3(MIN(g0.x, g1.x), g0.y, MIN(g0.z, g1.z)), v3(MAX(g0.x, g1.x), g1.y, MAX(g0.z, g1.z)), 0xD8B030);
        for (int t = 0; t < 2 && g_dg_npan < 24; t++) { /* 21-12: a hieroglyph panel near each end of every wall */
            f32 at = t ? R * 0.72f : -R * 0.72f;
            g_dg_pan[g_dg_npan] = v3_add(v3_add(v3_scale(n, -(R - 1.0f)), v3_scale(u, at)), v3(0, y, 0));
            g_dg_pan_n[g_dg_npan++] = n;
        }
        for (int t = 1; t <= 3; t++) { /* torches on every wall (not in the middle: the gates and the ladder) */
            f32 at = -R + 2.0f * R * t / 4.0f;
            if (t == 2) continue;
            Vec3 tp = v3_add(v3_scale(n, -R), v3_scale(u, at));
            dg_torch(mb, tp.x, tp.z, n.x, n.z);
        }
    }
}
/* a gate in a wall: two columns and a lintel with the winged sun; (cx, cz) = the middle of the opening on the floor, n = its front */
static void dg_gate(MeshBuilder *mb, f32 cx, f32 cz, Vec3 n) {
    Vec3 u = v3_cross(n, v3(0, 1, 0));
    const f32 y = g_dun_fy;
    for (int sd = -1; sd <= 1; sd += 2) {
        Vec3 c = v3(cx + u.x * sd * (DG_PW + 1.2f) + n.x * 0.6f, 0, cz + u.z * sd * (DG_PW + 1.2f) + n.z * 0.6f);
        tbox(mb, g_dt_pillar, v3(c.x - 1.1f, y, c.z - 1.1f), v3(c.x + 1.1f, y + DG_PH, c.z + 1.1f), 0xffffff, 3.0f);
        cbox(v3(c.x - 1.1f, y, c.z - 1.1f), v3(c.x + 1.1f, y + DG_PH, c.z + 1.1f));
    }
    Vec3 a = v3(cx - u.x * (DG_PW + 2.6f) + n.x * 1.9f, y + DG_PH, cz - u.z * (DG_PW + 2.6f) + n.z * 1.9f);
    Vec3 b = v3(cx + u.x * (DG_PW + 2.6f) - n.x * 0.2f, y + DG_PH + 2.2f, cz + u.z * (DG_PW + 2.6f) - n.z * 0.2f);
    tbox(mb, g_dt_wall, v3(MIN(a.x, b.x), a.y, MIN(a.z, b.z)), v3(MAX(a.x, b.x), b.y, MAX(a.z, b.z)), DG_SAND, 4.0f);
    Vec3 o = v3(cx - u.x * 4.0f + n.x * 1.95f, y + DG_PH + 0.3f, cz - u.z * 4.0f + n.z * 1.95f);
    dg_face(mb, g_dt_wing, o, n, 8.0f, 1.6f, 8.0f, 0xffffff); /* (the winged sun over it) */
    mb_box(mb, v3(cx - 0.12f - fabsf(u.x) * DG_PW + n.x * 0.1f, y + 0.02f, cz - 0.12f - fabsf(u.z) * DG_PW + n.z * 0.1f),
           v3(cx + 0.12f + fabsf(u.x) * DG_PW + n.x * 0.1f, y + 0.06f, cz + 0.12f + fabsf(u.z) * DG_PW + n.z * 0.1f), 0x1a1208); /* (its threshold) */
}

/* the pyramid end: the pit, the ladder. M = the desert island's middle, Y its ground */
static void dg_pyramid(Vec3 M, f32 Y) {
    const f32 CZ = -18.0f, CR = 7.0f;
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, 60.0f)) return;
    /* the pit: x -6.9 .. -3.2 (the west wall at -7), z -24.6 .. -20 - black, a dark stone rim */
    const f32 x0 = -CR + 0.05f, x1 = -3.2f, z0 = CZ - 6.6f, z1 = CZ - 2.0f;
    mb_quad(&mb, v3(x0, Y + 0.05f, z0), v3(x0, Y + 0.05f, z1), v3(x1, Y + 0.05f, z1), v3(x1, Y + 0.05f, z0), 0x050403, 1.0f);
    mb_quad(&mb, v3(x0, Y + 0.04f, z0 - 0.6f), v3(x0, Y + 0.04f, z1 + 0.6f), v3(x1 + 0.6f, Y + 0.04f, z1 + 0.6f), v3(x1 + 0.6f, Y + 0.04f, z0 - 0.6f), 0x6a5636, 1.0f);
    /* (19-12: the 3 white "skulls" by the pit looked like left-over treasure - gone) */
    Model *m = mb_finish(&mb, "dungeon pit");
    if (m) add_inst(m, m4_translate(v3(M.x, 0, M.z)), v3(M.x - 5.0f, Y, M.z + CZ - 4.0f), 8.0f);
    if (g_w->nlad < 48) { /* the ladder on the west wall, from deep down the pit to 3.5 over the floor */
        int L = g_w->nlad;
        stack_ladder(v3(M.x - CR + 0.05f, Y - 14.0f, M.z + CZ - 4.3f), v3(1, 0, 0), 17.5f);
        if (g_w->nlad > L) g_w->lad_down[L] = 2, g_w->lad_hw[L] = 0, g_w->dg_lad_pyr = L;
    }
    g_w->dg_pyr_y = Y;
    g_w->dg_pyr_out = v3(M.x - 4.6f, Y + 0.2f, M.z + CZ + 3.0f);
    g_w->dg_pyr_sky = v3(M.x + 4.0f, Y + 11.0f * 1.75f + 9.0f, M.z + CZ + 2.0f); /* (over the top: he drops onto it) */
    /* (19-12: the sign in front of the pyramid - arrow + skull - is gone again) */
}

static void dun_build(void) {
    if (g_des_c.y < -999.0f) return;
    Vec3 M = g_des_c;
    g_dt_wall = texcache_get("gamedata/racec0r2/adpymid.brt");
    g_dt_floor = texcache_get("gamedata/racec0r2/adroad7.brt");
    g_dt_pillar = texcache_get("gamedata/racec0r2/adpillar.brt");
    g_dt_hier = texcache_get("gamedata/racec0r2/adhiero.brt");
    g_dt_hier2 = texcache_get("gamedata/racec0r2/adhier0.brt");
    g_dt_glyph = texcache_get("gamedata/racec0r2/adglyphs.brt");
    g_dt_dark = texcache_get("gamedata/racec0r2/adhiero3.brt");
    g_dt_wing = texcache_get("gamedata/racec0r2/adwing.brt");
    dg_pyramid(M, DES_Y);
    const Vec3 C = v3(M.x, 0, M.z - 18.0f); /* both rooms right under the pyramid */
    Mat4 xf = m4_translate(C);
    const Mat4 *old = g_cxf;
    g_cxf = &xf; /* (cbox/cquad: local -> world) */
    g_w->ndun_torch = 0;
    g_w->dg_i0 = g_w->ninst;
    MeshBuilder mb;
    /* the hall: the ladder up on the east wall, the portal in the west wall, two rows of columns, sphinxes by the portal */
    g_dun_fy = DG_HALL_Y;
    if (mb_begin(&mb, g_a, 125.0f)) { /* (extent: the y down there) */
        const f32 R = DG_HALL_R, H = 18.0f, y = DG_HALL_Y;
        dg_room(&mb, R, H);
        for (int i = 0; i < 4; i++)
            for (int j = -1; j <= 1; j += 2) dg_column(&mb, -18.0f + i * 12.0f, j * 11.0f, H, 1.4f);
        dg_gate(&mb, -R + 0.05f, 0.0f, v3(1, 0, 0));
        mb_quad(&mb, v3(R - 5.0f, y + H - 0.05f, -2.5f), v3(R, y + H - 0.05f, -2.5f), v3(R, y + H - 0.05f, 2.5f), v3(R - 5.0f, y + H - 0.05f, 2.5f), 0x050403, 1.0f); /* (the hole the ladder goes up into) */
        mb_box(&mb, v3(-22.0f, y, -2.6f), v3(22.0f, y + 0.06f, 2.6f), 0x8a2a1a); /* a dark red runner from the ladder to the portal */
        mb_box(&mb, v3(-22.0f, y, -2.8f), v3(22.0f, y + 0.05f, 2.8f), 0xD8B030);
        for (int k = 0; k < 6; k++) /* bones and skulls in the corners */
            mb_box(&mb, v3(-R + 1.0f + (k % 3) * 1.3f, y, R - 2.0f - (k / 3) * 1.6f), v3(-R + 1.8f + (k % 3) * 1.3f, y + 0.7f, R - 1.3f - (k / 3) * 1.6f), 0xF4F0E4);
        Model *m = mb_finish(&mb, "dungeon hall");
        if (m) add_inst(m, xf, v3(C.x, y + H * 0.5f, C.z), R * 1.5f);
        g_w->dun_inst = g_w->ninst - 1;
    }
    {
        g_cxf = old; /* (level_prop: world coordinates) */
        f32 lx = C.x - g_ic.x, lz = C.z - g_ic.z;
        for (int sd = -1; sd <= 1; sd += 2) /* two sphinxes guarding the portal */
            level_prop("gamedata/racec0r2/adstat1.brm", lx - DG_HALL_R + 9.0f, lz + sd * 9.5f, DG_HALL_Y, 5.0f, 0.0f);
        g_cxf = &xf;
    }
    if (g_w->nlad < 48) { /* the ladder up: on the east wall, into the hole in the ceiling */
        int L = g_w->nlad;
        stack_ladder(v3(C.x + DG_HALL_R - 0.05f, DG_HALL_Y, C.z), v3(-1, 0, 0), 19.0f);
        if (g_w->nlad > L) g_w->dg_lad_hall = L;
    }
    g_w->dg_hall_y = DG_HALL_Y;
    g_w->dg_hall_in = v3(C.x + DG_HALL_R - 11.0f, DG_HALL_Y + 0.2f, C.z);
    g_w->dg_jt = v3(C.x + DG_HALL_R - 15.0f, DG_HALL_Y + 0.2f, C.z + 5.5f);
    g_w->dg_hall_portal = v3(C.x - DG_HALL_R + 0.6f, DG_HALL_Y, C.z);
    /* the wave room: exit door (south wall, west of the middle), the next portal (north wall), columns in the corners */
    g_dun_fy = DG_AR_Y;
    const f32 R = DG_AR_R, H = 20.0f, y = DG_AR_Y;
    if (mb_begin(&mb, g_a, 175.0f)) {
        dg_room(&mb, R, H);
        for (int k = 0; k < 4; k++) dg_column(&mb, (k & 1) ? R - 4.0f : -R + 4.0f, (k & 2) ? R - 4.0f : -R + 4.0f, H, 1.8f);
        dg_gate(&mb, 0.0f, R - 0.05f, v3(0, 0, -1));
        { /* the exit: a green door with the green running-man sign over it - not part of the temple, you see it at once */
            const f32 ex = -10.0f, ez = -R;
            mb_box(&mb, v3(ex - 2.6f, y, ez - 0.2f), v3(ex + 2.6f, y + 6.8f, ez + 0.35f), 0x1c9a3c);           /* green frame */
            mb_box(&mb, v3(ex - 2.1f, y, ez - 0.2f), v3(ex + 2.1f, y + 6.3f, ez + 0.45f), 0xd8dcd4);           /* the door */
            mb_box(&mb, v3(ex - 1.8f, y + 3.0f, ez + 0.45f), v3(ex + 1.8f, y + 3.4f, ez + 0.65f), 0x1c9a3c);   /* push bar */
            mb_box(&mb, v3(ex - 0.06f, y, ez + 0.45f), v3(ex + 0.06f, y + 6.3f, ez + 0.5f), 0x888c84);          /* (two leaves) */
            mb_box(&mb, v3(ex - 3.4f, y + 7.4f, ez - 0.2f), v3(ex + 3.4f, y + 10.4f, ez + 0.5f), 0x10a040);    /* the sign */
            static const char *run[] = {"..........XX..........", "......XXX.XX...XXXXXX.", ".....X.XXXX....X....X.", "....X..XXX.X...X....X.",
                                        "...X...XXX..X..X....X.", "......XXXX......X...X.", ".....X....X.....X...X.", "....X......X....X...X.",
                                        "...X.......XX..XXXXXX."};
            for (int r = 0; r < 9; r++) /* (white, on the sign's room side only) */
                for (int c = 0; run[r][c]; c++)
                    if (run[r][c] == 'X') mb_box(&mb, v3(ex - 3.1f + c * 0.28f, y + 9.9f - (r + 1) * 0.28f, ez + 0.5f), v3(ex - 3.1f + (c + 1) * 0.28f, y + 9.9f - r * 0.28f, ez + 0.6f), 0xffffff);
            g_w->dg_ar_exit = m4_point(&xf, v3(ex, y, ez + 1.2f));
            g_w->dg_exit_sign = m4_point(&xf, v3(ex, y + 8.9f, ez + 0.8f));
        }
        Model *m = mb_finish(&mb, "dungeon wave room");
        if (m) add_inst(m, xf, v3(C.x, y + H * 0.5f, C.z), R * 1.5f);
    }
    /* the cover pieces: each its own little model and its own collision triangles (game/dungeon.c switches them per wave) */
    static const f32 ob[DG_OBS][5] = { /* x, z, half x, half z, height (h 20: a column to the ceiling) */
        {-14, 12, 2.0f, 2.0f, 20}, {14, 12, 2.0f, 2.0f, 20}, {-14, -12, 2.0f, 2.0f, 20}, {14, -12, 2.0f, 2.0f, 20},
        {-27, 0, 1.0f, 6.0f, 5.0f}, {27, 0, 1.0f, 6.0f, 5.0f}, {0, 22, 6.0f, 1.0f, 5.0f}, {0, -20, 6.0f, 1.0f, 5.0f},
        {-25, 25, 3.0f, 3.0f, 5.5f}, {25, 25, 3.0f, 3.0f, 5.5f}, {-26, -26, 3.0f, 3.0f, 5.5f}, {26, -26, 3.0f, 3.0f, 5.5f},
        {-8, 2, 1.0f, 4.0f, 5.0f}, {8, 2, 1.0f, 4.0f, 5.0f}}; /* (19-12: the walls 3.6 -> 5.4 high - he hides behind them) */
    g_w->dg_nob = 0;
    for (int k = 0; k < DG_OBS; k++) {
        if (!mb_begin(&mb, g_a, 175.0f)) break;
        f32 x = ob[k][0], z = ob[k][1], hx = ob[k][2], hz = ob[k][3], h = ob[k][4];
        int t0 = g_nct;
        if (h > 10.0f) dg_column(&mb, x, z, H, hx - 0.6f);
        else if (hx == hz) { /* a block: dark hieroglyphs round it, a sand top */
            tbox(&mb, g_dt_hier2, v3(x - hx, y, z - hz), v3(x + hx, y + h, z + hz), 0xffffff, 2.0f * hx);
            tbox(&mb, g_dt_wall, v3(x - hx - 0.3f, y + h, z - hz - 0.3f), v3(x + hx + 0.3f, y + h + 0.6f, z + hz + 0.3f), DG_SAND, 4.0f);
            cbox(v3(x - hx - 0.3f, y, z - hz - 0.3f), v3(x + hx + 0.3f, y + h + 0.6f, z + hz + 0.3f));
        } else { /* a low wall to hide behind: carved stone slabs */
            tbox(&mb, g_dt_glyph, v3(x - hx, y, z - hz), v3(x + hx, y + h, z + hz), 0xffffff, 4.0f);
            tbox(&mb, g_dt_wall, v3(x - hx - 0.2f, y + h, z - hz - 0.2f), v3(x + hx + 0.2f, y + h + 0.4f, z + hz + 0.2f), DG_DARK, 4.0f);
            cbox(v3(x - hx - 0.2f, y, z - hz - 0.2f), v3(x + hx + 0.2f, y + h + 0.4f, z + hz + 0.2f));
        }
        Model *m = mb_finish(&mb, "dungeon cover");
        if (!m) break;
        add_inst(m, xf, m4_point(&xf, v3(x, y + h * 0.5f, z)), sqrtf(hx * hx + hz * hz + h * h * 0.25f) + 1.5f);
        int n = g_w->dg_nob++;
        g_w->dg_ob_inst[n] = g_w->ninst - 1;
        g_w->dg_ob_t0[n] = t0, g_w->dg_ob_nt[n] = g_nct - t0;
        g_w->dg_ob_min[n] = m4_point(&xf, v3(x - hx - 0.6f, y, z - hz - 0.6f));
        g_w->dg_ob_max[n] = m4_point(&xf, v3(x + hx + 0.6f, y + h, z + hz + 0.6f));
    }
    g_cxf = old;
    for (int k = 0; k < g_w->ndun_torch; k++) g_w->dun_torch[k] = m4_point(&xf, g_w->dun_torch[k]);
    for (int k = 0; k < g_dg_npan; k++) bpl_prop_at(&xf, "SdsrtH3", "biege", g_dg_pan[k], g_dg_pan_n[k], 1.8f, 1); /* (breakable) */
    g_w->dg_i1 = g_w->ninst;
    g_w->dg_ar_y = DG_AR_Y, g_w->dg_ar_r = R;
    g_w->dg_ar_c = v3(C.x, DG_AR_Y, C.z);
    g_w->dg_ar_in = v3(C.x, DG_AR_Y + 0.2f, C.z - R + 12.0f);
    g_w->dg_ar_portal = v3(C.x, DG_AR_Y, C.z + R - 0.6f);
    g_w->dun_c = v3(C.x, DG_HALL_Y + 40.0f, C.z); /* (drive.c: the torch light down there) */
    g_w->dun_min = v3(C.x - DG_AR_R - 4.0f, DG_AR_Y - 4.0f, C.z - DG_AR_R - 4.0f);
    g_w->dun_max = v3(C.x + DG_AR_R + 4.0f, DG_HALL_Y + 22.0f, C.z + DG_AR_R + 4.0f);
    g_w->dg_on = 1;
    if (plat_getenv("BRW_SITES"))
        LOG("dungeon: pyramid pit %.0f %.0f, hall %.0f %.0f %.0f, wave room y %.0f, %d cover pieces, %d torches, ladders %d/%d",
            M.x - 5.0f, M.z - 22.0f, C.x, DG_HALL_Y, C.z, DG_AR_Y, g_w->dg_nob, g_w->ndun_torch, g_w->dg_lad_pyr, g_w->dg_lad_hall);
}
