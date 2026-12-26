/* 18-12: PIRATFITNESS - the town house at ~(-2042, 147) (seen from the road at (-2069, 139)) made into a gym you can
 * walk into: dark red walls with a black band, an open door at the front (-z) between two windows, a gold-on-black sign and a
 * huge dumbbell + Jolly Roger on the roof. Inside: a rubber floor, three treadmills along the back wall (a mirror wall on the
 * left), a lifting platform, a dumbbell rack, a punching bag hanging from the ceiling and the front desk by the door. People work
 * out at posts (POST_CUSTOMER on two treadmills and at the bag, POST_SEAT behind the desk). Redbeard's: the lifting platform and the
 * middle treadmill (World.gym_at/gym_dir; the rhythm games in src/game/gym.c). */
static f32 g_gym_lx = 1e9f, g_gym_lz = 1e9f; /* the site (local), set by worldgen */

static void gym_dumbbell(MeshBuilder *mb, f32 x0, f32 x1, f32 y, f32 z, f32 r) { /* a bar along x with a plate at each end */
    const u32 BAR = 0xB8B8BC, PL = 0x1c1c20;
    mb_box(mb, v3(x0, y - r * 0.18f, z - r * 0.18f), v3(x1, y + r * 0.18f, z + r * 0.18f), BAR);
    for (int e = 0; e < 2; e++) {
        f32 xa = e ? x1 - r * 0.9f : x0 + r * 0.2f;
        mb_box(mb, v3(xa, y - r, z - r), v3(xa + r * 0.7f, y + r, z + r), PL);
        mb_box(mb, v3(xa - 0.02f, y - r * 0.7f, z - r * 0.7f), v3(xa + r * 0.72f, y + r * 0.7f, z + r * 0.7f), 0x34343a);
    }
}

static void fitness(MeshBuilder *mb) {
    const f32 X = 19, Z = 11, ZB = 16, H = 15, /* (18-12 v2: wider and deeper - the front stays where it was, the back grows: ZB) */ T = 0.8f, D = 4.0f, DH = 8.5f;
    const u32 WALL = 0x8a1a16, BK = 0x18181c, GOLD = 0xF2CD37;
    f32 by = g_by;
    /* the walls (an open door at -z), a black band round the top, a flat roof */
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-D, by + H, -Z + T), WALL, H);
    solid(mb, v3(0, 0, 0), t_house, v3(D, by, -Z), v3(X, by + H, -Z + T), WALL, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-D, by + DH, -Z), v3(D, by + H, -Z + T), WALL, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, ZB - T), v3(X, by + H, ZB), WALL, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-X + T, by + H, ZB), WALL, H);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, -Z), v3(X, by + H, ZB), WALL, H);
    mb_box(mb, v3(-X - 0.1f, by + H - 2.0f, -Z - 0.1f), v3(X + 0.1f, by + H, ZB + 0.1f), BK);
    solid(mb, v3(0, 0, 0), 0, v3(-X, by + H, -Z), v3(X, by + H + 0.5f, ZB), 0x3a3a40, 1.0f);
    for (int sd = -1; sd <= 1; sd += 2) { /* front windows */
        f32 x0 = sd < 0 ? -X + 2.5f : D + 2.0f, x1 = sd < 0 ? -D - 2.0f : X - 2.5f;
        mb_quad(mb, v3(x0, by + 2.5f, -Z - 0.1f), v3(x0, by + 9.0f, -Z - 0.1f), v3(x1, by + 9.0f, -Z - 0.1f), v3(x1, by + 2.5f, -Z - 0.1f), 0x30405a, 0.9f);
        mb_box(mb, v3(x0 - 0.4f, by + 2.0f, -Z - 0.5f), v3(x1 + 0.4f, by + 2.5f, -Z), BK);
    }
    /* the sign over the door: PIRATFITNESS in gold on black, a little dumbbell either side */
    mb_box(mb, v3(-14.5f, by + 9.4f, -Z - 0.4f), v3(14.5f, by + 12.4f, -Z), BK);
    sign_letters(mb, "PIRATE GYM", 0.0f, by + 9.9f, -Z - 0.4f, 0.4f, GOLD);
    for (int sd = -1; sd <= 1; sd += 2) gym_dumbbell(mb, sd * 12.8f - 0.9f, sd * 12.8f + 0.9f, by + 10.9f, -Z - 0.55f, 0.45f);
    /* on the roof: a huge dumbbell on two posts, and a Jolly Roger */
    for (int sd = -1; sd <= 1; sd += 2) mb_box(mb, v3(sd * 5.0f - 0.4f, by + H + 0.5f, 1.6f), v3(sd * 5.0f + 0.4f, by + H + 3.0f, 2.4f), 0x2a2a30);
    gym_dumbbell(mb, -10.0f, 10.0f, by + H + 4.6f, 2.0f, 2.4f);
    pirate_flag(mb, X - 3.0f, ZB - 3.0f, by + H + 0.5f, 0.8f);
    roof_cage(v3(-8.0f, by + H + 0.5f, 10.0f)); /* 20-12: a captured pirate on the roof - the jump power-up gets you up */
    /* inside: a dark rubber floor, the ceiling, lamps */
    art_box(mb, ART_RUBBER, v3(-X + T, by, -Z + T), v3(X - T, by + 0.15f, ZB - T), 0x3c4250, 4.0f); /* (19-12: a rubber mat) */
    for (int k = 0; k < 2; k++) /* 19-12: posters of a strong pirate on the wall opposite the mirror */
        art_decal(mb, ART_GYM, v3(-X + T + 0.06f, by + 7.0f, -3.0f + k * 9.0f), v3(0, 0, -1), 3.6f, 7.2f);
    door_ramp(mb, by, -Z - 2.0f, D + 1.0f);
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, ZB), v3(-X, by + H - 0.05f, ZB), 0xd0d0c8, 0.7f);
    for (int k = 0; k < 6; k++) mb_box(mb, v3(-12.0f + (k % 3) * 12.0f - 2.0f, by + H - 0.4f, (k < 3 ? -2.0f : 9.0f) - 1.0f), v3(-12.0f + (k % 3) * 12.0f + 2.0f, by + H - 0.05f, (k < 3 ? -2.0f : 9.0f) + 1.0f), 0xfff4d0);
    /* the mirror wall (left seen from the door: +x) */
    mb_quad(mb, v3(X - T - 0.05f, by + 1.5f, -7.0f), v3(X - T - 0.05f, by + 9.5f, -7.0f), v3(X - T - 0.05f, by + 9.5f, 13.0f), v3(X - T - 0.05f, by + 1.5f, 13.0f), 0xb8d0e0, 1.0f);
    mb_quad(mb, v3(X - T - 0.05f, by + 1.5f, 13.0f), v3(X - T - 0.05f, by + 9.5f, 13.0f), v3(X - T - 0.05f, by + 9.5f, -7.0f), v3(X - T - 0.05f, by + 1.5f, -7.0f), 0xb8d0e0, 1.0f);
    int grp = shop_group();
    /* three treadmills along the back wall, the runners facing the wall (their screens) */
    for (int k = 0; k < 3; k++) {
        f32 x = -12.0f + k * 7.0f, zb0 = 9.0f, zb1 = 14.5f; /* (well apart, far behind the lifting platform) */
        mb_box(mb, v3(x - 1.4f, by + 0.15f, zb0), v3(x + 1.4f, by + 0.8f, zb1), 0x3a3a40);
        mb_box(mb, v3(x - 1.05f, by + 0.8f, zb0 + 0.3f), v3(x + 1.05f, by + 0.86f, zb1 - 0.3f), 0x101012);
        for (int sd = -1; sd <= 1; sd += 2) mb_box(mb, v3(x + sd * 1.25f - 0.15f, by + 0.8f, zb1 - 0.5f), v3(x + sd * 1.25f + 0.15f, by + 4.4f, zb1 - 0.2f), 0x5a5a60);
        mb_box(mb, v3(x - 1.4f, by + 4.0f, zb1 - 0.8f), v3(x + 1.4f, by + 4.8f, zb1), 0x2a2a30);
        mb_box(mb, v3(x - 0.8f, by + 4.2f, zb1 - 0.85f), v3(x + 0.8f, by + 4.65f, zb1 - 0.8f), 0x40c060);
        cbox(v3(x - 1.4f, by, zb0), v3(x + 1.4f, by + 0.86f, zb1));
        if (k == 1) { /* (the middle one is Redbeard's: gym.c) */
            if (g_cxf) g_w->gym_at[1] = m4_point(g_cxf, v3(x, by + 0.86f, 11.4f)), g_w->gym_dir[1] = v3_norm(v3(g_cxf->m[8], 0, g_cxf->m[10]));
        } else
            add_post(v3(x, by + 0.9f, 11.8f), 0, 1, POST_CUSTOMER, grp, 0);
    }
    { /* the lifting platform (right seen from the door: -x side): wood on rubber, a rack behind - gym.c draws the barbell */
        const f32 lx = -12.0f, lz = -1.5f;
        mb_box(mb, v3(lx - 3.0f, by + 0.15f, lz - 3.0f), v3(lx + 3.0f, by + 0.3f, lz + 3.0f), 0x1c1c20);
        mb_box(mb, v3(lx - 2.0f, by + 0.3f, lz - 2.6f), v3(lx + 2.0f, by + 0.35f, lz + 2.6f), 0xb08050);
        for (int sd = -1; sd <= 1; sd += 2) {
            mb_box(mb, v3(lx + sd * 2.6f - 0.2f, by + 0.3f, lz + 2.2f), v3(lx + sd * 2.6f + 0.2f, by + 5.0f, lz + 2.6f), 0x5a5a60);
            mb_box(mb, v3(lx + sd * 2.6f - 0.2f, by + 3.6f, lz + 1.7f), v3(lx + sd * 2.6f + 0.2f, by + 3.8f, lz + 2.6f), 0xC81E1E);
        }
        mb_box(mb, v3(lx - 2.8f, by + 5.0f, lz + 2.2f), v3(lx + 2.8f, by + 5.3f, lz + 2.6f), 0x5a5a60);
        if (g_cxf) {
            g_w->gym_at[0] = m4_point(g_cxf, v3(lx, by + 0.35f, lz));
            g_w->gym_dir[0] = v3_norm(v3(-g_cxf->m[8], 0, -g_cxf->m[10])); /* (facing the door: local -z) */
        }
    }
    { /* the dumbbell rack along the mirror (+x side): two shelves of pairs */
        const f32 rx0 = X - T - 3.2f, rx1 = X - T - 1.0f, rz0 = -3.0f, rz1 = 4.0f;
        mb_box(mb, v3(rx0, by + 0.15f, rz0), v3(rx1, by + 0.5f, rz1), 0x3a3a40);
        mb_box(mb, v3(rx0, by + 1.6f, rz0), v3(rx1, by + 1.85f, rz1), 0x3a3a40);
        for (int sd = 0; sd < 2; sd++) mb_box(mb, v3(rx0, by + 0.15f, sd ? rz1 - 0.3f : rz0), v3(rx1, by + 1.85f, sd ? rz1 : rz0 + 0.3f), 0x5a5a60);
        cbox(v3(rx0, by, rz0), v3(rx1, by + 1.85f, rz1));
        for (int s = 0; s < 2; s++)
            for (int k = 0; k < 4; k++) {
                f32 z = rz0 + 1.0f + k * 1.6f, y = by + (s ? 2.2f : 0.85f), r = 0.25f + k * 0.05f;
                mb_box(mb, v3((rx0 + rx1) * 0.5f - 0.1f, y - 0.07f, z - 0.55f), v3((rx0 + rx1) * 0.5f + 0.1f, y + 0.07f, z + 0.55f), 0xB8B8BC);
                for (int e = -1; e <= 1; e += 2) mb_box(mb, v3((rx0 + rx1) * 0.5f - r, y - r, z + e * 0.5f - 0.12f), v3((rx0 + rx1) * 0.5f + r, y + r, z + e * 0.5f + 0.12f), 0x1c1c20);
            }
    }
    { /* the punching bag from the ceiling (middle, nearer the door) */
        const f32 px = 4.0f, pz = 1.0f;
        mb_box(mb, v3(px - 0.08f, by + 8.5f, pz - 0.08f), v3(px + 0.08f, by + H, pz + 0.08f), 0x8a8a90);
        mb_box(mb, v3(px - 0.9f, by + 3.0f, pz - 0.9f), v3(px + 0.9f, by + 8.5f, pz + 0.9f), 0xC81E1E);
        mb_box(mb, v3(px - 0.95f, by + 7.6f, pz - 0.95f), v3(px + 0.95f, by + 8.0f, pz + 0.95f), BK);
        mb_box(mb, v3(px - 0.95f, by + 3.5f, pz - 0.95f), v3(px + 0.95f, by + 3.9f, pz + 0.95f), BK);
        cbox(v3(px - 0.9f, by + 3.0f, pz - 0.9f), v3(px + 0.9f, by + 8.5f, pz + 0.9f));
        add_post(v3(px, by + 0.2f, pz - 2.4f), 0, 1, POST_CUSTOMER, grp, 0);
    }
    { /* the front desk by the door (left of it seen from outside: +x), the clerk on a stool behind */
        const f32 kz = -6.5f;
        mb_box(mb, v3(6.0f, by, kz - 1.0f), v3(12.5f, by + 3.0f, kz + 0.9f), 0xe8e8e4);
        mb_box(mb, v3(6.0f, by + 3.0f, kz - 1.1f), v3(12.5f, by + 3.2f, kz + 1.0f), BK);
        cbox(v3(6.0f, by, kz - 1.0f), v3(12.5f, by + 3.2f, kz + 0.9f));
        gym_dumbbell(mb, 10.0f, 11.6f, by + 3.5f, kz, 0.3f);
        mb_box(mb, v3(8.3f, by, kz + 1.9f), v3(10.3f, by + 1.55f, kz + 3.7f), 0x2a2a30);
        add_post(v3(9.3f, by + 1.8f, kz + 2.8f), 0, -1, POST_SEAT, grp, 0);
    }
    customers(CUST_GYM, -Z, -3.5f, 3.0f, 9.3f, -3.7f);
    g_w->gym_on = g_cxf != NULL;
    if (plat_getenv("BRW_SITES") && g_cxf) {
        Vec3 dc = m4_point(g_cxf, v3(0, by, -Z));
        LOG("pirate fitness: door %.1f %.1f %.1f, lift %.1f %.1f %.1f, treadmill %.1f %.1f %.1f", dc.x, dc.y, dc.z,
            g_w->gym_at[0].x, g_w->gym_at[0].y, g_w->gym_at[0].z, g_w->gym_at[1].x, g_w->gym_at[1].y, g_w->gym_at[1].z);
    }
}
