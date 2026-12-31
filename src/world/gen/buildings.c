/* Part of worldgen.c - included there, one translation unit (it shares the generator's state and helpers).
 * The buildings on the sites: forts, houses, shops, tavern, lighthouse, windmill, forge, shipyard, towers, markets,
 * chapel, restaurant, the Octan station - and the things to buy and build (World.builds). */

/* ---- classic LEGO Pirates buildings (local coords around (0,0); g_by = base) ---- */

/* Jolly Roger on a pole (texture: the pirate flag from the Pirate track, racec2r1/pspirflg).
 * Pole foot at (x, y, z), s = size (1: pole 10 high, flag 6 x 4). The two sides of the cloth
 * are a hair apart so they never z-fight. */
static u32 t_pflag;
static Model *g_pflag; /* shared flagpole model for free-standing flags */
/* 20-12: 3 more cages, on flat roofs (the paint shop, the public toilet, PIRATFITNESS) - only the jump power-up gets
 * Redbeard up there (place_cages adds them after the others) */
static Vec3 g_roof_cage[4];
static int g_nroof_cage;
static void roof_cage(Vec3 local) { if (g_cxf && g_nroof_cage < 4) g_roof_cage[g_nroof_cage++] = m4_point(g_cxf, local); }
static void cloth(MeshBuilder *mb, u32 tex, f32 x0, f32 x1, f32 y0, f32 y1, f32 z, u32 c1, u32 c2);
static void pirate_flag(MeshBuilder *mb, f32 x, f32 z, f32 y, f32 s) {
    turned_at(mb, v3(x, y, z), 6, 0.34f * s, 0.24f * s, 10.6f * s, 0x4A3826, 0), turned_at(mb, v3(x, y + 10.6f * s, z), 6, 0.42f * s, 0.12f * s, 0.7f * s, 0xD9A52B, 1);
    cloth(mb, t_pflag, x + 0.2f * s, x + 6.6f * s, y + 6.0f * s, y + 10.2f * s, z, 0x1B1B1B, 0x1B1B1B);
}

/* a free-standing flagpole at island-local (x, z) on ground y, turned by yaw, scaled */
static void place_pirate_flag(f32 x, f32 z, f32 y, f32 yaw, f32 s) {
    if (!g_pflag) return;
    if (plat_getenv("BRW_SITES")) LOG("pirate flag at %.0f %.1f %.0f (x%.1f)", g_ic.x + x, y, g_ic.z + z, s);
    f32 c = cosf(yaw) * s, sn = sinf(yaw) * s;
    Vec3 p = v3(g_ic.x + x, y, g_ic.z + z);
    Mat4 xf = {{c, 0, -sn, 0, 0, s, 0, 0, sn, 0, c, 0, p.x, p.y, p.z, 1}};
    add_inst(g_pflag, xf, v3_add(p, v3(0, 6 * s, 0)), 8.0f * s);
    cquad(v3(p.x - 0.5f * s, p.y, p.z), v3(p.x - 0.5f * s, p.y + 10 * s, p.z), v3(p.x + 0.5f * s, p.y + 10 * s, p.z),
          v3(p.x + 0.5f * s, p.y, p.z), S_WALL);
}

static void cloth(MeshBuilder *mb, u32 tex, f32 x0, f32 x1, f32 y0, f32 y1, f32 z, u32 c1, u32 c2) { /* a flag waving: four strips, both faces */
    f32 h = y1 - y0;
    mb_texture(mb, tex);
    for (int k = 0; k < 4; k++) {
        f32 u0 = k * 0.25f, u1 = u0 + 0.25f, xa = x0 + (x1 - x0) * u0, xb = x0 + (x1 - x0) * u1, w = h * 0.13f;
        f32 za = z + sinf(u0 * 5.5f) * w, zb = z + sinf(u1 * 5.5f) * w, da = -u0 * h * 0.08f, db = -u1 * h * 0.08f, sh = 0.9f + 0.1f * cosf(u0 * 5.5f + 0.7f);
        Vec3 p = v3(xa, y1 + da, za), q = v3(xa, y0 + da, za), r = v3(xb, y0 + db, zb), t = v3(xb, y1 + db, zb);
        u32 c = k < 2 ? c1 : c2;
        if (tex) {
            const f32 T = 0.93f, L = 0.09f; /* (the track's own picture: its first row is the bottom one, a white edge round it) */
            f32 a0 = 0.07f + u0 * 0.86f, a1 = 0.07f + u1 * 0.86f, fa[8] = {a0, T, a0, L, a1, L, a1, T}, fb[8] = {a1, T, a1, L, a0, L, a0, T};
            u32 g = (u32)(sh * 255.0f) * 0x10101u, col[4] = {g, g, g, g};
            Vec3 A[4] = {p, q, r, t}, Bk[4] = {t, r, q, p};
            mb_quad4(mb, A, fa, col), mb_quad4(mb, Bk, fb, col);
        } else mb_quad(mb, p, q, r, t, c, sh), mb_quad(mb, t, r, q, p, c, sh * 0.85f);
    }
    mb_texture(mb, 0);
}
static void flag(MeshBuilder *mb, f32 x, f32 z, f32 y, u32 c1, u32 c2) {
    turned_at(mb, v3(x, y, z), 6, 0.36f, 0.24f, 14.0f, 0x5E4A32, 1), turned_at(mb, v3(x, y + 14, z), 6, 0.4f, 0.1f, 0.6f, 0xD9A52B, 0);
    cloth(mb, 0, x + 0.2f, x + 6.2f, y + 9.5f, y + 13.5f, z, c1, c2);
}

static u32 g_cannon_rgb = 0x5a3a20; /* carriage colour (red at the imperial fort) */
/* dir: the barrel towards 0 = +z, 1 = +x, 2 = -z (a house's front); cheeks on four little wheels, a cast barrel with rings */
static void cannon(MeshBuilder *mb, f32 x, f32 z, f32 y, int dir) {
    Vec3 f = dir == 1 ? v3(1, 0, 0) : v3(0, 0, dir == 2 ? -1.0f : 1.0f), r = dir == 1 ? v3(0, 0, 1) : v3(1, 0, 0), o = v3(x, y, z);
#define CP(F, U, R) v3_add(v3_add(o, v3(0, U, 0)), v3_add(v3_scale(f, F), v3_scale(r, R)))
    for (int s = -1; s <= 1; s += 2) {
        beam(mb, CP(-1.4f, 0.75f, s * 0.75f), CP(1.3f, 1.05f, s * 0.75f), 0.3f, g_cannon_rgb);
        for (int e = -1; e <= 1; e += 2) rod(mb, CP(e * 0.9f, 0.4f, s * 0.7f), CP(e * 0.9f, 0.4f, s * 1.25f), 0.42f, 0.42f, 8, 0x3A2A1C);
    }
    rod(mb, CP(-1.3f, 1.4f, 0), CP(3.5f, 1.75f, 0), 0.62f, 0.4f, 8, 0x2A2C2E);
    rod(mb, CP(-1.3f, 1.4f, 0), CP(-1.8f, 1.36f, 0), 0.3f, 0.2f, 6, 0x232527);
    for (int k = 0; k < 2; k++) rod(mb, CP(k ? 3.2f : 0.4f, k ? 1.73f : 1.52f, 0), CP(k ? 3.6f : 0.8f, k ? 1.76f : 1.55f, 0), k ? 0.52f : 0.66f, k ? 0.52f : 0.66f, 8, 0x3A3C3E);
#undef CP
}

/* ---- things to buy and build: the real model (hidden until bought), a see-through ghost of it and a price tag ---- */
static Model *g_bld_m[BUILD_TYPES], *g_bld_ghost[BUILD_TYPES], *g_bld_tag[BUILD_TYPES];
static Vec3 g_cannon_spot = {0, -1000.0f, 0}; /* island-local, y < -999: none */
static const int k_build_cost[BUILD_TYPES] = {10, 8, 1, 5, 3, 18, 3, 1, 3, 3, 3}; /* (20-12: the sandbag minigun nest 3) */ /* (20-12: the radio host 3 -> 1) */ /* (20-12: the minigun gantry 3) */ /* (20-12: the singer 3 -> 1) */ /* (18-12: the base's fence 3) */ /* (16-12: the speaker 10 -> 3) */ /* (+ the pirate radio host) */ /* cannon, the dragon, singing pirate, the hideout's minigun, a tower sniper, the Ice Planet spaceship */
static int g_bld_ghosting; /* building the see-through 'for sale' copy */
static void sign_letters(MeshBuilder *mb, const char *t, f32 cx, f32 y0, f32 zf, f32 px, u32 ink);
static void ball_at(MeshBuilder *mb, Vec3 p, f32 r, u32 rgb) { /* a round ball standing at p */
    static const f32 q[4] = {0.45f, 1.0f, 1.0f, 0.45f}, y[4] = {0.0f, 0.62f, 1.38f, 2.0f};
    for (int k = 0; k < 3; k++) turned_at(mb, v3(p.x, p.y + y[k] * r, p.z), 7, q[k] * r, q[k + 1] * r, (y[k + 1] - y[k]) * r, rgb, k == 2);
}
/* six barrels in a ring from x0 to x1 round the height y, two rings holding them */
static void gun_barrels(MeshBuilder *mb, f32 x0, f32 x1, f32 y, f32 r) {
    for (int k = 0; k < 6; k++) {
        f32 an = k * 1.047f, dy = sinf(an) * r, dz = cosf(an) * r;
        rod(mb, v3(x0, y + dy, dz), v3(x1, y + dy, dz), 0.1f, 0.1f, 5, 0x5C6064);
    }
    for (int k = 0; k < 2; k++) rod(mb, v3(k ? x1 - 0.45f : x0 + 0.5f, y, 0), v3(k ? x1 - 0.25f : x0 + 0.7f, y, 0), r + 0.14f, r + 0.14f, 8, 0x3A3C3E);
}
static void build_cannon_mesh(MeshBuilder *mb) { /* a pirate cannon on a wooden carriage, barrel along +x */
    for (int s = -1; s <= 1; s += 2) { /* stepped cheeks, wheels */
        f32 z = s * 0.78f;
        face_box(mb, 31, v3(-1.8f, 0.55f, z - 0.2f), v3(1.6f, 1.2f, z + 0.2f), 0x744C28);
        face_box(mb, 31, v3(-0.9f, 1.2f, z - 0.2f), v3(1.6f, 1.85f, z + 0.2f), 0x80552C);
        for (int e = -1; e <= 1; e += 2) {
            rod(mb, v3(e * 1.05f, 0.62f, s * 0.95f), v3(e * 1.05f, 0.62f, s * 1.35f), 0.62f, 0.62f, 9, 0x4E3520);
            rod(mb, v3(e * 1.05f, 0.62f, s * 1.35f), v3(e * 1.05f, 0.62f, s * 1.45f), 0.2f, 0.2f, 6, 0x3A3C3E);
        }
    }
    face_box(mb, 31, v3(-1.6f, 0.75f, -0.6f), v3(1.4f, 1.1f, 0.6f), 0x5E3F26);
    rod(mb, v3(-1.4f, 2.0f, 0), v3(3.4f, 2.1f, 0), 0.68f, 0.46f, 9, 0x2A2C2E); /* the barrel, its rings, muzzle and knob */
    rod(mb, v3(-0.1f, 2.03f, 0), v3(0.25f, 2.04f, 0), 0.72f, 0.7f, 9, 0x3A3C3E);
    rod(mb, v3(3.25f, 2.1f, 0), v3(3.7f, 2.1f, 0), 0.5f, 0.64f, 9, 0x3A3C3E);
    rod(mb, v3(3.7f, 2.1f, 0), v3(3.72f, 2.1f, 0), 0.38f, 0.38f, 8, 0x101112);
    rod(mb, v3(-1.4f, 2.0f, 0), v3(-1.85f, 1.98f, 0), 0.28f, 0.2f, 6, 0x3A3C3E);
    for (int k = 0; k < 4; k++) /* a little pile of cannon balls beside it */
        ball_at(mb, k < 3 ? v3(-0.9f + k * 0.78f, 0, 2.0f) : v3(-0.5f, 0.6f, 2.0f), 0.39f, 0x2A2C2E);
}
static void build_dragon_sign_mesh(MeshBuilder *mb) { /* the dragon for sale: a wooden sign DRAGE on two posts (facing -z) */
    for (int k = -1; k <= 1; k += 2) mb_box(mb, v3(k * 2.9f - 0.2f, 0, 0.0f), v3(k * 2.9f + 0.2f, 4.3f, 0.4f), 0x5a3a20);
    mb_box(mb, v3(-3.3f, 2.2f, -0.05f), v3(3.3f, 4.2f, 0.3f), 0xD8C89C);
    sign_letters(mb, "DRAGON", 0, 2.45f, -0.1f, 0.3f, 0x7a1a10);
}
static void build_ship_sign_mesh(MeshBuilder *mb) { /* the spaceship for sale: an Ice Planet sign RUMSKIB (white/blue/orange, facing -z) */
    for (int k = -1; k <= 1; k += 2) mb_box(mb, v3(k * 3.6f - 0.25f, 0, 0.0f), v3(k * 3.6f + 0.25f, 4.4f, 0.4f), 0xA0A5A9);
    mb_box(mb, v3(-4.0f, 2.1f, -0.05f), v3(4.0f, 4.3f, 0.3f), 0xE8E6DC);
    mb_box(mb, v3(-4.0f, 1.85f, -0.1f), v3(4.0f, 2.1f, 0.3f), 0x1E3A5C);
    mb_box(mb, v3(-4.0f, 4.3f, -0.1f), v3(4.0f, 4.55f, 0.3f), 0xC8702A);
    sign_letters(mb, "SPACESHIP", 0, 2.4f, -0.1f, 0.3f, 0x1E3A5C);
}
static void build_singer_mesh(MeshBuilder *mb) { /* the singer's stage: a cut-down barrel with a round lid of planks on it */
    turned(mb, 10, 1.1f, 1.28f, 0.0f, 0.55f, 0x744C28, 0);
    turned(mb, 10, 1.28f, 1.15f, 0.55f, 1.1f, 0x80552C, 0);
    turned(mb, 10, 1.2f, 1.26f, 0.2f, 0.36f, 0x3A3C3E, 0);
    turned(mb, 10, 1.26f, 1.2f, 0.78f, 0.94f, 0x3A3C3E, 0);
    turned(mb, 10, 1.5f, 1.5f, 1.1f, 1.3f, 0x9A7440, 1);
}
static void build_minigun_mesh(MeshBuilder *mb) { /* a pedestal (the game draws the gun on it, turret.c); for sale: the gun too */
    turned(mb, 8, 1.45f, 1.45f, 0.0f, 0.3f, 0x5E3F26, 1);
    turned(mb, 8, 0.75f, 0.35f, 0.3f, 0.7f, 0x3A3C3E, 1);
    turned(mb, 7, 0.3f, 0.3f, 0.7f, 1.75f, 0x5C6064, 0);
    turned(mb, 8, 0.6f, 0.6f, 1.75f, 2.0f, 0x3A3C3E, 1);
    if (!g_bld_ghosting) return;
    mb_box(mb, v3(-1.4f, 1.75f, -0.65f), v3(0.6f, 2.85f, 0.65f), 0x2A2C2E);
    gun_barrels(mb, 0.6f, 3.6f, 2.3f, 0.36f);
}
static void build_sniper_mesh(MeshBuilder *mb) { /* at the watchtower's foot: a rifle rack (the game draws the sniper up top) */
    mb_box(mb, v3(-0.9f, 0, -0.3f), v3(0.9f, 0.3f, 0.3f), 0x5a3a20);
    mb_box(mb, v3(-0.9f, 0.3f, -0.15f), v3(-0.7f, 2.2f, 0.15f), 0x5a3a20);
    mb_box(mb, v3(0.7f, 0.3f, -0.15f), v3(0.9f, 2.2f, 0.15f), 0x5a3a20);
    mb_box(mb, v3(-0.9f, 2.0f, -0.15f), v3(0.9f, 2.25f, 0.15f), 0x6a4a28);
    if (!g_bld_ghosting) return;
    mb_box(mb, v3(-0.12f, 0.3f, -0.4f), v3(0.12f, 3.4f, -0.2f), 0x4a2a14);  /* a long rifle leaning on it */
    mb_box(mb, v3(-0.07f, 1.4f, -0.45f), v3(0.07f, 3.7f, -0.33f), 0x2a2a2e);
}
static void build_speaker_mesh(MeshBuilder *mb) { /* round 72: the speaker power-up for sale - a red stand with a little
    * black speaker on it (party.c turns LEGO Racers' power-up brick, pink, over it until it is bought) */
    turned(mb, 8, 1.2f, 1.0f, 0.0f, 1.6f, 0xA8261C, 0);
    turned(mb, 8, 1.25f, 1.25f, 1.6f, 1.85f, 0xE8E6DC, 1);
    mb_box(mb, v3(-0.6f, 1.85f, -0.8f), v3(0.6f, 3.6f, 0.8f), 0x1b1b1e);
    mb_box(mb, v3(-0.65f, 2.2f, -0.5f), v3(-0.6f, 3.2f, 0.5f), 0x6a6a70);
}
static void build_radiohost_mesh(MeshBuilder *mb) { /* 16-12: the pirate radio host for sale (sitting on the studio's chair, origin =
    * the seat, facing +x); bought, only a little Jolly Roger on the desk is the model (the host is a person at the post) */
    if (!g_bld_ghosting) {
        mb_box(mb, v3(3.0f, 1.7f, -4.6f), v3(3.7f, 1.8f, -3.9f), 0x2a2a30);
        mb_box(mb, v3(3.28f, 1.8f, -4.32f), v3(3.42f, 4.4f, -4.18f), 0x6a4a28);
        mb_box(mb, v3(3.32f, 3.3f, -4.25f), v3(3.38f, 4.3f, -2.9f), 0x1b1b1b);
        mb_box(mb, v3(3.29f, 3.7f, -3.8f), v3(3.41f, 4.0f, -3.4f), 0xE8E6DC);
        return;
    }
    for (int sd = -1; sd <= 1; sd += 2) { /* legs: thighs forward, shins down (blue) */
        mb_box(mb, v3(-0.3f, 0.0f, sd * 0.05f - (sd < 0 ? 0.55f : 0)), v3(1.4f, 0.55f, sd * 0.05f + (sd > 0 ? 0.55f : 0)), 0x24508C);
        mb_box(mb, v3(0.95f, -1.8f, sd * 0.05f - (sd < 0 ? 0.55f : 0)), v3(1.45f, 0.0f, sd * 0.05f + (sd > 0 ? 0.55f : 0)), 0x24508C);
        mb_box(mb, v3(0.95f, -1.8f, sd * 0.05f - (sd < 0 ? 0.55f : 0)), v3(1.75f, -1.45f, sd * 0.05f + (sd > 0 ? 0.55f : 0)), 0x1b1b1b);
    }
    mb_box(mb, v3(-0.35f, 0.55f, -0.75f), v3(0.35f, 2.35f, 0.75f), 0xA8261C); /* torso: red with white stripes */
    for (int k = 0; k < 3; k++) mb_box(mb, v3(0.35f, 0.9f + k * 0.5f, -0.76f), v3(0.38f, 1.1f + k * 0.5f, 0.76f), 0xE8E6DC);
    for (int sd = -1; sd <= 1; sd += 2) { /* arms forward to the desk, yellow hands */
        mb_box(mb, v3(-0.2f, 1.5f, sd * 0.75f - (sd < 0 ? 0.4f : 0)), v3(1.3f, 1.95f, sd * 0.75f + (sd > 0 ? 0.4f : 0)), 0xA8261C);
        mb_box(mb, v3(1.3f, 1.55f, sd * 0.6f - 0.2f), v3(1.7f, 1.9f, sd * 0.6f + 0.2f), 0xD9A52B);
    }
    mb_box(mb, v3(-0.15f, 2.35f, -0.25f), v3(0.15f, 2.5f, 0.25f), 0xD9A52B); /* neck, head */
    mb_box(mb, v3(-0.45f, 2.5f, -0.45f), v3(0.45f, 3.4f, 0.45f), 0xD9A52B);
    mb_box(mb, v3(0.45f, 2.75f, -0.35f), v3(0.47f, 2.95f, -0.15f), 0x1b1b1b); /* an eye patch and an eye */
    mb_box(mb, v3(0.45f, 2.75f, 0.15f), v3(0.47f, 2.95f, 0.3f), 0x1b1b1b);
    mb_box(mb, v3(-0.7f, 3.4f, -0.7f), v3(0.7f, 3.6f, 0.7f), 0x1b1b1b); /* the tricorn hat with a skull */
    mb_box(mb, v3(-0.45f, 3.6f, -0.45f), v3(0.45f, 4.1f, 0.45f), 0x1b1b1b);
    mb_box(mb, v3(0.46f, 3.7f, -0.15f), v3(0.48f, 3.95f, 0.15f), 0xE8E6DC);
}
static void build_fence_mesh(MeshBuilder *mb) { /* 18-12: the base's fence for sale - a piece of it (two posts, a see-through dark red
    * panel, a skull shield on it); bought: the posts with the red stones that keeps the fence up (basefence.c draws the fence) */
    for (int k = -1; k <= 1; k += 2) {
        mb_box(mb, v3(-0.3f, 0, k * 3.0f - 0.3f), v3(0.3f, 5.6f, k * 3.0f + 0.3f), 0x5a3a20);
        mb_box(mb, v3(-0.45f, 5.6f, k * 3.0f - 0.45f), v3(0.45f, 6.4f, k * 3.0f + 0.45f), 0xA8261C); /* red stones on top */
    }
    mb_box(mb, v3(-0.35f, 2.4f, -0.9f), v3(0.35f, 4.2f, 0.9f), 0x1b1b1b); /* a black shield with a white skull */
    mb_box(mb, v3(0.36f, 2.9f, -0.5f), v3(0.4f, 3.8f, 0.5f), 0xE8E6DC);
    if (!g_bld_ghosting) return;
    mb_box(mb, v3(-0.08f, 0.2f, -2.7f), v3(0.08f, 5.4f, 2.7f), 0x8a1414); /* the panel (see-through as a ghost) */
}
static void build_gantry_mesh(MeshBuilder *mb) { /* 20-12: the minigun gantry for sale - a metal post with a skull plate (and the gun as a ghost) */
    mb_box(mb, v3(-0.25f, 0, -0.25f), v3(0.25f, 3.2f, 0.25f), 0x8a8e96);
    mb_box(mb, v3(-0.35f, 2.2f, -0.9f), v3(0.35f, 3.8f, 0.9f), 0x1b1b1b);
    mb_box(mb, v3(0.36f, 2.6f, -0.45f), v3(0.4f, 3.4f, 0.45f), 0xE8E6DC);
    if (!g_bld_ghosting) return;
    gun_barrels(mb, -1.2f, 1.8f, 4.6f, 0.3f);
}
static void build_nest_mesh(MeshBuilder *mb) { /* 20-12: a ring of sandbags round the minigun pirate (waist high, he shoots
                                                * over it), the gun's swivel post in the middle; for sale: the same see-through + the gun */
    const u32 SAND[3] = {0xC8B07A, 0xB89F68, 0xD4BE8A};
    for (int layer = 0; layer < 4; layer++) {
        f32 y = layer * 0.42f, R = 2.9f - layer * 0.1f;
        for (int k = 0; k < 12; k++) {
            f32 an = (k + (layer & 1) * 0.5f) * 0.5235988f, c = cosf(an), s = sinf(an);
            Vec3 o = v3(c * R, 0, s * R);
            /* a bag: a box along the ring - x along the tangent, z = -the outward normal (keeps mb_box's winding) */
            Vec3 t = v3(-s, 0, c), zn = v3(-c, 0, -s);
            #define NP(X, Y, Z) v3_add(v3_add(o, v3_add(v3_scale(t, X), v3_scale(zn, Z))), v3(0, y + (Y), 0))
            const f32 nx = -0.8f, xx = 0.8f, nz = -0.36f, xz = 0.36f, hy = 0.46f;
            u32 col = SAND[(k + layer) % 3];
            mb_quad(mb, NP(nx, hy, nz), NP(nx, hy, xz), NP(xx, hy, xz), NP(xx, hy, nz), col, 1.0f);
            mb_quad(mb, NP(xx, 0, nz), NP(xx, hy, nz), NP(xx, hy, xz), NP(xx, 0, xz), col, 0.82f);
            mb_quad(mb, NP(nx, 0, xz), NP(nx, hy, xz), NP(nx, hy, nz), NP(nx, 0, nz), col, 0.7f);
            mb_quad(mb, NP(xx, 0, xz), NP(xx, hy, xz), NP(nx, hy, xz), NP(nx, 0, xz), col, 0.9f);
            mb_quad(mb, NP(nx, 0, nz), NP(nx, hy, nz), NP(xx, hy, nz), NP(xx, 0, nz), col, 0.75f);
            #undef NP
        }
    }
    mb_box(mb, v3(-0.12f, 0, -0.12f), v3(0.12f, 2.2f, 0.12f), 0x5a5e66); /* the swivel post */
    if (!g_bld_ghosting) return;
    gun_barrels(mb, -1.0f, 2.6f, 2.3f, 0.3f); /* the gun (for sale) */
}
static void build_mesh(MeshBuilder *mb, int type) {
    if (type == BUILD_NEST) { build_nest_mesh(mb); return; }
    if (type == BUILD_GANTRY) { build_gantry_mesh(mb); return; }
    if (type == BUILD_FENCE) { build_fence_mesh(mb); return; }
    if (type == BUILD_RADIOHOST) { build_radiohost_mesh(mb); return; }
    if (type == BUILD_SPEAKER) { build_speaker_mesh(mb); return; }
    if (type == BUILD_SNIPER) { build_sniper_mesh(mb); return; }
    if (type == BUILD_MINIGUN) build_minigun_mesh(mb);
    else if (type == BUILD_CANNON) build_cannon_mesh(mb);
    else if (type == BUILD_DRAGON) build_dragon_sign_mesh(mb);
    else if (type == BUILD_SHIP) build_ship_sign_mesh(mb);
    else build_singer_mesh(mb);
}
static void build_models(void) {
    if (g_bld_m[BUILD_CANNON]) return;
    static const char *nm[BUILD_TYPES] = {"pirate cannon", "dragon sign", "singer's stage", "minigun pedestal", "sniper rack", "spaceship sign", "speaker stand", "pirate radio flag", "fence post", "gantry sign", "sandbag nest"};
    for (int t = 0; t < BUILD_TYPES; t++) {
        MeshBuilder mb;
        mb_begin(&mb, g_a, 6.0f);
        build_mesh(&mb, t);
        g_bld_m[t] = mb_finish(&mb, nm[t]);
        mb_begin(&mb, g_a, 6.0f); /* the same, see-through */
        g_bld_ghosting = 1;
        build_mesh(&mb, t);
        g_bld_ghosting = 0;
        for (int i = 0; i < mb.nv; i++) mb.v[i].rgba[3] = 96;
        g_bld_ghost[t] = mb_finish(&mb, "not built yet");
        mb_begin(&mb, g_a, 6.0f); /* price tag: a gold coin and the price, facing -z (the game turns it to the camera) */
        sh_coin(&mb, v3(1.5f, 0.9f, 0), 0.98f, 0.14f, 14);
        char tx[8];
        snprintf(tx, sizeof tx, "%d", k_build_cost[t]);
        sign_letters(&mb, tx, -1.4f, 0.0f, -0.1f, 0.36f, 0xD9A52B);
        g_bld_tag[t] = mb_finish(&mb, "price tag");
    }
}

/* a buildable thing at world position p facing yaw (+x of the model); its crew post (world coords) or none */
static int add_build(int type, Vec3 p, f32 yaw, Vec3 crew, int crew_group) {
    build_models();
    if (g_w->nbuilds >= MAX_BUILDS || !g_bld_m[type]) return -1;
    int k = g_w->nbuilds++;
    __typeof__(g_w->builds[0]) *b = &g_w->builds[k];
    memset(b, 0, sizeof *b);
    b->pos = p;
    b->yaw = b->aim = yaw;
    b->type = type;
    b->cost = k_build_cost[type];
    b->tag = g_bld_tag[type];
    f32 c = cosf(yaw), s = sinf(yaw);
    Mat4 xf = {{c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, p.x, p.y, p.z, 1}};
    WorldInst *wi = add_inst(g_bld_m[type], xf, v3_add(p, v3(0, 1.5f, 0)), 5.0f);
    b->inst = g_w->ninst - 1;
    if (wi) wi->hidden = 1;
    add_inst(g_bld_ghost[type], xf, v3_add(p, v3(0, 1.5f, 0)), 5.0f);
    b->ghost = g_w->ninst - 1;
    b->post = -1;
    b->extra = -1;
    if (crew_group >= 0 && g_w->nposts < MAX_POSTS) { /* the crew turns up once it is built */
        const Mat4 *sx = g_cxf;
        g_cxf = NULL;
        add_post(crew, c, -s, POST_GANG, crew_group, 0);
        g_cxf = sx;
        b->post = g_w->nposts - 1;
        g_w->posts[b->post].pad = 3; /* fixed + waits for the build */
    }
    return k;
}

/* person at a post, in the local coordinates of the building being made (g_cxf = its transform) */
static void add_post(Vec3 local, f32 dir_x, f32 dir_z, int role, int group, int armed) {
    if (!g_w || g_w->nposts >= MAX_POSTS) return;
    Vec3 p = g_cxf ? m4_point(g_cxf, local) : local;
    f32 wx = dir_x, wz = dir_z;
    if (g_cxf) {
        wx = g_cxf->m[0] * dir_x + g_cxf->m[8] * dir_z;
        wz = g_cxf->m[2] * dir_x + g_cxf->m[10] * dir_z;
    }
    int k = g_w->nposts++;
    g_w->posts[k].pos = p;
    g_w->posts[k].yaw = atan2f(-wz, wx);
    g_w->posts[k].role = (u8)role;
    g_w->posts[k].group = (u8)group;
    g_w->posts[k].armed = (u8)armed;
    g_w->posts[k].pad = 0;
    if (group == 11 && plat_getenv("BRW_SITES")) LOG("knight post at %.0f %.1f %.0f", p.x, p.y, p.z);
}
static void add_chest(Vec3 local) {
    if (!g_w || g_w->nchests >= MAX_CHESTS) return;
    g_w->chests[g_w->nchests++] = g_cxf ? m4_point(g_cxf, local) : local;
}
static void post_fixed(void) { if (g_w->nposts) g_w->posts[g_w->nposts - 1].pad = 1; } /* stays put (walls, towers) */
static int g_next_group = 2; /* 0 = admiral gang, 1 = market seller, 2.. = shops */

/* walkable ramp (planks, collision on top) from (x, z0, y0) to (x, z1, y1), half width hw, along z */
static void ramp_z(MeshBuilder *mb, f32 x, f32 hw, f32 z0, f32 y0, f32 z1, f32 y1) {
    Vec3 p[4] = {v3(x - hw, y0, z0), v3(x - hw, y1, z1), v3(x + hw, y1, z1), v3(x + hw, y0, z0)};
    f32 len = fabsf(z1 - z0), uv[8] = {0, 0, 0, len / 8, 2, len / 8, 2, 0};
    u32 c[4] = {0xffffff, 0xffffff, 0xffffff, 0xffffff};
    mb_texture(mb, t_planks);
    mb_quad4(mb, p, uv, c);
    mb_quad(mb, v3(x - hw, MIN(y0, y1) - 0.6f, z0), v3(x - hw, y0, z0), v3(x - hw, y1, z1), v3(x - hw, MIN(y0, y1) - 0.6f, z1), 0x6a4a28, 0.7f);
    mb_quad(mb, v3(x + hw, MIN(y0, y1) - 0.6f, z1), v3(x + hw, y1, z1), v3(x + hw, y0, z0), v3(x + hw, MIN(y0, y1) - 0.6f, z0), 0x6a4a28, 0.8f);
    for (f32 t = 0.25f; t < 1.0f; t += 0.25f) { /* posts under it */
        f32 z = z0 + (z1 - z0) * t, y = y0 + (y1 - y0) * t;
        mb_box(mb, v3(x - hw, g_by, z - 0.5f), v3(x - hw + 1, y, z + 0.5f), 0x5a3a20);
        mb_box(mb, v3(x + hw - 1, g_by, z - 0.5f), v3(x + hw, y, z + 0.5f), 0x5a3a20);
    }
    cquad(p[0], p[1], p[2], p[3], S_ROAD);
}

/* The admiral's fortress (Eldorado Fortress): white plaster walls with a gate on every side,
 * a wooden wall walk all round the inside (reached by two long ramps), round-the-corner towers,
 * the governor's house, barracks, cannons and imperial flags. Home of the admiral gang. */
static void fence_line(Vec3 a, Vec3 b, int high);
/* The admiral's compound: no big walls any more (they did not work) - a low white picket fence round it with
 * an opening on every side, the governor's house, barracks, a well, flags, a few cannons, 7 admirals. */
static void guard_house(MeshBuilder *mb);
static void frame_ladder(MeshBuilder *mb, f32 x, f32 z, f32 y0, f32 y1, f32 ox, f32 oz);
static Vec3 g_pol_cage; static int g_has_pol_cage; /* 18-12: the police station's prison cage (gen/police.c) */
static Vec3 g_fort_cage; static int g_has_fort_cage; /* round 50: the admirals' cage stands inside the fence */
static Vec3 g_fort_c; static int g_has_fort_c; /* 21-12: the fort's middle (world) - no street pirate flags near it */
static void admiral_fort(MeshBuilder *mb) {
    const f32 S = 60, G = 9, WL = 22, GAP = 10; /* WL: this much of the front and the back either side of the gate is a white castle wall; GAP: then room for a cannon */
    u32 saved = t_wall;
    t_wall = t_house; /* LR's plaster with the yellow corner stones */
    if (g_cxf) { /* the fence: 10-unit pieces (smashable), in world space */
        const Mat4 *xf = g_cxf;
        g_cxf = NULL;
        for (int side = 0; side < 4; side++)
            for (int half = -1; half <= 1; half += 2) {
                Vec3 a, b;
                f32 a0 = half * S, a1 = half * (side < 2 ? G + WL + GAP : G);
                if (side == 0) { a = v3(a0, g_by, -S); b = v3(a1, g_by, -S); }
                else if (side == 1) { a = v3(a0, g_by, S); b = v3(a1, g_by, S); }
                else if (side == 2) { a = v3(-S, g_by, a0); b = v3(-S, g_by, a1); }
                else { a = v3(S, g_by, a0); b = v3(S, g_by, a1); }
                fence_line(m4_point(xf, a), m4_point(xf, b), 0);
            }
        g_cxf = xf;
    }
    { /* a short white castle wall with merlons either side of the main gate and of the one at the back (the rest is a fence) */
        u32 tw = t_house; /* (LR's white plaster with the yellow corner stones, like the Sabre tower) */
        const f32 WH = 4.2f, T = 1.6f;
        for (int q = 0; q < 4; q++) {
            int sd = q & 1 ? 1 : -1;
            f32 wz = q & 2 ? S : -S, x0 = sd < 0 ? -(G + WL) : G, x1 = sd < 0 ? -G : G + WL;
            solid(mb, v3(0, 0, 0), tw, v3(x0, g_by - 1.0f, wz - T * 0.5f), v3(x1, g_by + WH, wz + T * 0.5f), 0xE8E6DC, 8.0f);
            for (f32 x = x0; x + 1.6f <= x1 + 0.01f; x += 3.2f) /* merlons */
                tbox(mb, tw, v3(x, g_by + WH, wz - T * 0.5f), v3(x + 1.6f, g_by + WH + 1.4f, wz + T * 0.5f), 0xE8E6DC, 4.0f);
            f32 tx = sd * (G + WL); /* a square tower where the wall ends */
            solid(mb, v3(0, 0, 0), tw, v3(tx - 2.2f, g_by - 1.0f, wz - 2.2f), v3(tx + 2.2f, g_by + WH + 2.2f, wz + 2.2f), 0xE8E6DC, 8.0f);
            for (int c = 0; c < 4; c++) {
                f32 cx = tx + ((c & 1) ? 1.0f : -2.2f), cz = wz + ((c & 2) ? 1.0f : -2.2f);
                tbox(mb, tw, v3(cx, g_by + WH + 2.2f, cz), v3(cx + 1.2f, g_by + WH + 3.4f, cz + 1.2f), 0xE8E6DC, 4.0f);
            }
            /* a cannon in the gap between the tower and the fence, pointing out */
            g_cannon_rgb = 0xA8261C;
            cannon(mb, sd * (G + WL + 2.2f + (GAP - 2.2f) * 0.5f), wz, g_by, q & 2 ? 0 : 2);
            g_cannon_rgb = 0x5a3a20;
        }
    }
    for (int side = 0; side < 4; side++) /* white gate posts with a blue knob either side of each opening */
        for (int sd = -1; sd <= 1; sd += 2) {
            f32 x = side < 2 ? sd * G : (side == 2 ? -S : S), z = side < 2 ? (side == 0 ? -S : S) : sd * G;
            mb_box(mb, v3(x - 0.6f, g_by, z - 0.6f), v3(x + 0.6f, g_by + 3.6f, z + 0.6f), 0xE8E6DC);
            mb_box(mb, v3(x - 0.7f, g_by + 3.6f, z - 0.7f), v3(x + 0.7f, g_by + 4.4f, z + 0.7f), 0x24508C);
        }
    t_wall = saved;
    /* round 50: no plaster houses inside the fence any more - the imperial guard house in the middle (the same
     * building as the one north of the fort), a ladder up its back, the admiral's hat on its roof */
    guard_house(mb);
    frame_ladder(mb, -1.25f, 12.7f, g_by, g_by + 22.0f, 0, 1);
    if (plat_getenv("BRW_SITES") && g_w->nlad > 0)
        LOG("fort ladder: %.1f %.1f %.1f -> %.1f out %.2f %.2f", g_w->lad_bot[g_w->nlad - 1].x, g_w->lad_bot[g_w->nlad - 1].y, g_w->lad_bot[g_w->nlad - 1].z,
            g_w->lad_top[g_w->nlad - 1].y, g_w->lad_out[g_w->nlad - 1].x, g_w->lad_out[g_w->nlad - 1].z);
    g_fort_cage = g_cxf ? m4_point(g_cxf, v3(-36, g_by, 6)) : v3(-36, g_by, 6);
    g_has_fort_cage = 1;
    mb_box(mb, v3(24, g_by, 14), v3(30, g_by + 2.2f, 20), 0x8a8a84);
    mb_box(mb, v3(24.6f, g_by + 2.2f, 14.6f), v3(29.4f, g_by + 2.4f, 19.4f), 0x3a6aa0);
    flag(mb, 0, -22, g_by + 2, 0x24508C, 0xE8E6DC);
    flag(mb, -G - 3, -S - 2, g_by + 2, 0xA8261C, 0xD9A52B);
    flag(mb, G + 3, -S - 2, g_by + 2, 0x24508C, 0xE8E6DC);
    flag(mb, -G - 3, S + 2, g_by + 2, 0x24508C, 0xE8E6DC);
    flag(mb, G + 3, S + 2, g_by + 2, 0xA8261C, 0xD9A52B);
    add_chest(v3(0, g_by + 0.1f, -26)); /* the admiral's treasure in front of the governor's house */
    if (g_cxf) { /* 21-12: LR's admiral flags (bricks.bpl sadm_flg) inside the fence: the corners and either side of the gate */
        g_fort_c = m4_point(g_cxf, v3(0, 0, 0)), g_has_fort_c = 1;
        static const f32 fp[6][2] = {{-52, -52}, {52, -52}, {-52, 52}, {52, 52}, {-15, -50}, {15, -50}};
        for (int k = 0; k < 6; k++) bpl_prop_at(g_cxf, "sadm_flg", "white", v3(fp[k][0], g_by, fp[k][1]), v3(0, 0, -1), 2.0f, 1);
    }
    if (g_cxf) { /* round 69: a tall pole on the guard house's roof up to a rope-bridge platform (gen/bridges.c) */
        g_fpole = m4_point(g_cxf, v3(-7, g_by + 22.0f, 0));
        g_fpole_x = v3_sub(m4_point(g_cxf, v3(1, 0, 0)), m4_point(g_cxf, v3(0, 0, 0)));
        g_fpole_ok = 1;
    }
    g_w->treasure_at[2] = g_cxf ? m4_point(g_cxf, v3(4, g_by + 22.2f, 2)) : v3(4, g_by + 22.2f, 2); /* the admiral's hat: on the guard house's roof (round 50) */
    if (g_cxf) { /* 22-12: Governor Broadside's home - he stands on the guard house's roof, looking out over the gate */
        g_w->fort_c = m4_point(g_cxf, v3(0, g_by, 0));
        g_w->gov_post = m4_point(g_cxf, v3(2, g_by + 22.2f, -4));
        Vec3 f = v3_sub(m4_point(g_cxf, v3(0, 0, -1)), m4_point(g_cxf, v3(0, 0, 0)));
        g_w->gov_yaw = atan2f(-f.z, f.x);
        g_w->fort_on = 1;
    }
    /* 7 admirals: one at each opening, three in the courtyard */
    for (int side = 0; side < 4; side++) {
        f32 a = -(G + 4.0f), out = S + 4;
        Vec3 p = side == 0 ? v3(a, g_by, -out) : side == 1 ? v3(a, g_by, out) : side == 2 ? v3(-out, g_by, a) : v3(out, g_by, a);
        f32 dx = side == 2 ? -1.0f : side == 3 ? 1.0f : 0.0f, dz = side == 0 ? -1.0f : side == 1 ? 1.0f : 0.0f;
        add_post(p, dx, dz, POST_GANG, 0, 1);
    }
    add_post(v3(-24, g_by, -24), 0, -1, POST_GANG, 0, 1);
    add_post(v3(24, g_by, -20), 0, -1, POST_GANG, 0, 1);
    add_post(v3(4, g_by, -16), 0, -1, POST_GANG, 0, 1);
}

/* The islanders' camp (King Kahuka's throne, LEGO 6262): a dark hut under a huge grey stone
 * face with horns, palm leaves on the roof, painted shields, drums and a camp fire. Islanders
 * with bows guard it and wander about. */
static void islander_camp(MeshBuilder *mb) {
    f32 by = g_by;
    if (g_cxf) g_w->chief_c = m4_point(g_cxf, v3(0, by + 0.3f, -14.0f)), g_w->chief_on = 1; /* (19-12: the chief sets off from here) */
    u32 stone = 0x8a8a84;
    art_box(mb, ART_SURF_PLASTER, v3(-24, by, -24), v3(24, by + 0.3f, 24), 0x8E7C54, 12.0f);
    for (int k = 0; k < 4; k++) turned_at(mb, v3(k & 1 ? 9.2f : -9.2f, by, k & 2 ? 10.2f : -2.2f), 6, 0.8f, 0.65f, 11.5f, 0x5E4A32, 1); /* green clearing */
    /* the hut */
    solid(mb, v3(0, 0, 0), art_tex(ART_THATCH), v3(-9, by, -2), v3(9, by + 10, 10), 0x8a6a48, 6.0f); /* (19-12 (3): woven bamboo and straw, tools/art) */
    mb_texture(mb, 0);
    mb_quad(mb, v3(-3, by, -2.1f), v3(-3, by + 7, -2.1f), v3(3, by + 7, -2.1f), v3(3, by, -2.1f), 0x100804, 1.0f); /* doorway */
    /* the stone face on top: head block, brow, eyes, nose, grinning mouth, horns */
    cbox(v3(-8, by + 10, -1), v3(8, by + 24, 9));
    { /* a carved head: its corners cut off, narrower at the chin and the crown */
        static const f32 fx[8] = {-5.2f, 5.2f, 8, 8, 5.2f, -5.2f, -8, -8}, fz[8] = {-1, -1, 1.8f, 6.2f, 9, 9, 6.2f, 1.8f};
        static const f32 y[5] = {10, 12.5f, 20, 23, 24.4f}, k[5] = {0.9f, 1.0f, 1.0f, 0.88f, 0.62f}, sh[8] = {0.95f, 0.88f, 0.8f, 0.74f, 0.7f, 0.68f, 0.7f, 0.86f};
        mb_texture(mb, art_tex(ART_W_STONE));
        for (int r = 0; r < 4; r++)
            for (int q = 0; q < 8; q++) {
                int n = (q + 1) & 7;
                f32 l = sqrtf((fx[n] - fx[q]) * (fx[n] - fx[q]) + (fz[n] - fz[q]) * (fz[n] - fz[q])) / 7.0f;
                Vec3 a = v3(fx[q] * k[r], by + y[r], 4 + (fz[q] - 4) * k[r]), b = v3(fx[n] * k[r], by + y[r], 4 + (fz[n] - 4) * k[r]);
                Vec3 c = v3(fx[q] * k[r + 1], by + y[r + 1], 4 + (fz[q] - 4) * k[r + 1]), d = v3(fx[n] * k[r + 1], by + y[r + 1], 4 + (fz[n] - 4) * k[r + 1]);
                mb_quad_uv(mb, a, c, d, b, 0, -y[r] / 7.0f, l, -y[r + 1] / 7.0f, stone, sh[q] + (r == 3 ? 0.12f : 0));
            }
        mb_texture(mb, 0);
        for (int q = 1; q < 7; q++) mb_quad(mb, v3(fx[0] * 0.62f, by + 24.4f, 4 + (fz[0] - 4) * 0.62f), v3(fx[q + 1] * 0.62f, by + 24.4f, 4 + (fz[q + 1] - 4) * 0.62f), v3(fx[q] * 0.62f, by + 24.4f, 4 + (fz[q] - 4) * 0.62f), v3(fx[0] * 0.62f, by + 24.4f, 4 + (fz[0] - 4) * 0.62f), stone, 1.0f);
    }
    for (int sd = -1; sd <= 1; sd += 2) { /* a heavy brow, round eyes deep under it, ear stones */
        rod(mb, v3(sd * 0.4f, by + 18.9f, -1.5f), v3(sd * 6.2f, by + 20.3f, -0.7f), 0.9f, 0.7f, 7, 0x74746C);
        rod(mb, v3(sd * 3.4f, by + 17.2f, -0.9f), v3(sd * 3.4f, by + 17.2f, -1.25f), 1.5f, 1.35f, 10, 0x5E5E58);
        rod(mb, v3(sd * 3.4f, by + 17.2f, -1.25f), v3(sd * 3.4f, by + 17.2f, -1.3f), 1.1f, 1.1f, 10, 0x101010);
        rod(mb, v3(sd * 3.4f, by + 17.2f, -1.3f), v3(sd * 3.4f, by + 17.2f, -1.36f), 0.4f, 0.4f, 7, 0xD9A52B);
        rod(mb, v3(sd * 7.6f, by + 16.5f, 4), v3(sd * 9.2f, by + 16.5f, 4), 1.9f, 1.5f, 8, 0x74746C);
    }
    rod(mb, v3(0, by + 18.6f, -1.1f), v3(0, by + 14.6f, -2.0f), 0.7f, 1.3f, 7, 0x7E7E76); /* the nose */
    mb_quad(mb, v3(4.6f, by + 11.2f, -1.25f), v3(4.6f, by + 13.2f, -1.25f), v3(-4.6f, by + 13.2f, -1.25f), v3(-4.6f, by + 11.2f, -1.25f), 0x1A1210, 1.0f);
    mb_quad(mb, v3(-4.6f, by + 11.2f, -1.25f), v3(-4.6f, by + 13.2f, -1.25f), v3(4.6f, by + 13.2f, -1.25f), v3(4.6f, by + 11.2f, -1.25f), 0x1A1210, 1.0f);
    for (int k = 0; k < 7; k++) /* teeth, from above and below by turns */
        rod(mb, v3(-3.9f + 1.3f * k, by + (k & 1 ? 11.1f : 13.3f), -1.35f), v3(-3.9f + 1.3f * k, by + (k & 1 ? 12.7f : 11.7f), -1.4f), 0.55f, 0.12f, 5, 0xE8E6DC);
    for (int sd = -1; sd <= 1; sd += 2) /* horns */
        rod(mb, v3(sd * 7.6f, by + 20.6f, 4), v3(sd * 11.0f, by + 22.6f, 4), 1.5f, 1.1f, 8, 0xE8E6DC), rod(mb, v3(sd * 10.8f, by + 22.3f, 4), v3(sd * 13.4f, by + 27.0f, 4), 1.1f, 0.05f, 8, 0xE8E6DC);
    for (int k = 0; k < 5; k++) /* white feathers on the crown */
    { /* (fanned out, pointed) */
        f32 t = (f32)(k - 2) * 0.32f, l = 5.6f - 0.5f * fabsf((f32)k - 2.0f), sn = sinf(t), c = cosf(t), w = 0.75f, x0 = (f32)(k - 2) * 1.5f;
        const f32 f[4][2] = {{x0, by + 23.8f}, {x0 + sn * l * 0.6f + c * w, by + 24 + c * l * 0.6f - sn * w}, {x0 + sn * l, by + 24 + c * l}, {x0 + sn * l * 0.6f - c * w, by + 24 + c * l * 0.6f + sn * w}};
        sh_prof(mb, f, 4, 3.3f, 3.6f, k & 1 ? 0xA8261C : 0xE8E6DC, 0);
    }
    /* palm leaves over the hut: two layers of big leaves hanging out over the walls */
    mb_texture(mb, art_tex(ART_BUSH));
    for (int k = 0; k < 18; k++) {
        f32 a = (f32)k * 0.698f + (k >= 9 ? 0.35f : 0), ca = cosf(a), sa = sinf(a), l = k >= 9 ? 8.5f : 11.5f;
        Vec3 c0 = v3(ca * 6.0f, by + (k >= 9 ? 12.4f : 11.4f), 4 + sa * 4.0f);
        leaf_card(mb, c0, v3(-sa * 4.6f, 0, ca * 4.6f), v3(ca * l, -3.6f, sa * l * 0.85f), rgb_k(0x4C6E34, k >= 9 ? 0.8f : 0.6f), rgb_k(0x5E7E3A, k >= 9 ? 1.15f : 1.0f));
    }
    mb_texture(mb, 0);
    /* shields beside the door, drums, camp fire */
    for (int sd = -1; sd <= 1; sd += 2) {
        art_decal(mb, ART_SHIELD, v3(sd * 6, by + 5.0f, -2.2f), v3(-1, 0, 0), 3.4f, 5.6f); /* (19-12 (3): painted shields, tools/art/tribal_shield.png) */
        turned_at(mb, v3(sd * 12.0f, by, -6.5f), 8, 1.2f, 1.6f, 3.0f, 0x7A5E3A, 0), turned_at(mb, v3(sd * 12.0f, by + 3.0f, -6.5f), 8, 1.7f, 1.65f, 0.25f, 0xDCCBA0, 1);
        turned_at(mb, v3(sd * 12.0f, by + 0.9f, -6.5f), 8, 1.4f, 1.45f, 0.35f, 0xA8261C, 0);
    }
    for (int k = 0; k < 4; k++) /* logs */
        { f32 a = k * 0.785f; rod(mb, v3(cosf(a) * 2.6f, by + 0.6f, -12.3f + sinf(a) * 2.6f), v3(-cosf(a) * 2.6f, by + 0.9f, -12.3f - sinf(a) * 2.6f), 0.38f, 0.38f, 6, 0x5E3F26); }
    for (int k = 0; k < 3; k++) /* flames */
        turned_at(mb, v3(-0.6f + k * 0.6f, by + 0.9f, -12.6f + (k & 1) * 0.5f), 6, 0.8f - 0.15f * k, 0.05f, 2.4f + k * 0.6f, k == 1 ? 0xE8B040 : 0xD06A20, 0);
    add_chest(v3(4.5f, by + 0.3f, -6.5f)); /* their treasure by the hut */
    g_w->treasure_at[3] = g_cxf ? m4_point(g_cxf, v3(-4.5f, by + 0.3f, -6.5f)) : v3(-4.5f, by + 0.3f, -6.5f); /* the magic idol (round 36) */
    /* the islanders */
    static const f32 pp[][2] = {{-14, -10}, {14, -10}, {0, -18}, {-18, 6}, {18, 6}, {-10, 18}, {10, 18}, {0, -9}};
    for (int k = 0; k < 8; k++) add_post(v3(pp[k][0], by + 0.3f, pp[k][1]), pp[k][0] * 0.1f, -1.0f, POST_GANG, 14, 1);
    add_post(v3(-7, by + 0.3f, 24), -0.3f, 1.0f, POST_GANG, 14, 1); /* 21-12: two more */
    add_post(v3(7, by + 0.3f, 24), 0.3f, 1.0f, POST_GANG, 14, 1);
}

/* Sabre Island (LEGO 6265): a small white two-storey imperial tower with yellow corner stones and
 * red brick spots, an arch, a lattice railing on the roof, a blue and white flag and a cannon. */
static void sabre_tower(MeshBuilder *mb) {
    f32 by = g_by, X = 7, Z = 7, H = 24;
    solid(mb, v3(0, 0, 0), art_tex(ART_SURF_PLASTER), v3(-X, by, -Z), v3(-2.5f, by + H, Z), 0xE8E2D0, 12.0f); /* two legs with the arch between */
    solid(mb, v3(0, 0, 0), art_tex(ART_SURF_PLASTER), v3(2.5f, by, -Z), v3(X, by + H, Z), 0xE8E2D0, 12.0f);
    solid(mb, v3(0, 0, 0), art_tex(ART_SURF_PLASTER), v3(-2.5f, by + 9, -Z), v3(2.5f, by + H, Z), 0xE8E2D0, 12.0f);
    solid(mb, v3(0, 0, 0), t_planks, v3(-X - 1, by + H, -Z - 1), v3(X + 1, by + H + 0.6f, Z + 1), 0xffffff, 6.0f); /* roof deck */
    mb_texture(mb, 0);
    house_quoins(mb, -X, -Z, X, Z, by, by + H - 0.6f, 0xD9A52B);
    for (int k = -1; k <= 1; k += 2) { house_side_window(mb, ART_HOUSEWIN, k * X, k > 0, by + 14, by + 18, 0); }
    house_frame(mb, ART_HOUSEWIN, 2.4f, 5.4f, by + 14, by + 18, -Z, -1), house_frame(mb, ART_HOUSEWIN, -1.6f, 1.6f, by + 14, by + 18, Z, 1);
    face_box(mb, 15, v3(-X - 0.4f, by + 11, -Z - 0.3f), v3(X + 0.4f, by + 11.6f, Z + 0.4f), 0xE4E0D2);
    for (int sd = 0; sd < 5; sd++) { /* white lattice railing (gap at the ladder on the front) */
        int e = sd == 4 ? 2 : sd;
        f32 x0 = e == 1 ? X + 0.6f : -X - 1, x1 = e == 0 ? -X - 0.6f : X + 1, z0 = e == 3 ? Z + 0.6f : -Z - 1, z1 = e == 2 ? -Z - 0.6f : Z + 1;
        if (sd == 2) x1 = -6.8f;
        if (sd == 4) x0 = -2.7f;
        mb_box(mb, v3(x0, by + H + 2.8f, z0), v3(x1, by + H + 3.2f, z1), 0xE4E0D2), mb_box(mb, v3(x0, by + H + 0.6f, z0), v3(x1, by + H + 0.9f, z1), 0xE4E0D2);
        { /* crossed laths between the rails */
            Vec3 p = v3((e >= 2 ? x0 : (x0 + x1) * 0.5f), 0, (e < 2 ? z0 : (z0 + z1) * 0.5f)), q = v3((e >= 2 ? x1 : p.x), 0, (e < 2 ? z1 : p.z));
            int n = MAX(1, (int)(v3_len(v3_sub(q, p)) / 2.0f));
            for (int l = 0; l < n; l++) {
                Vec3 a = v3_add(p, v3_scale(v3_sub(q, p), (f32)l / n)), b = v3_add(p, v3_scale(v3_sub(q, p), (f32)(l + 1) / n));
                beam(mb, v3(a.x, by + H + 0.8f, a.z), v3(b.x, by + H + 2.9f, b.z), 0.12f, 0xE4E0D2), beam(mb, v3(a.x, by + H + 2.9f, a.z), v3(b.x, by + H + 0.8f, b.z), 0.12f, 0xE4E0D2);
            }
        }
        cbox(v3(x0, by + H + 0.6f, z0), v3(x1, by + H + 3.2f, z1));
    }
    { /* a ladder up the front of the left leg to the roof deck */
        f32 lx = -4.75f, lz = -Z - 0.7f;
        for (int sd = -1; sd <= 1; sd += 2)
            mb_box(mb, v3(lx + sd * 1.6f - 0.25f, by, lz - 0.3f), v3(lx + sd * 1.6f + 0.25f, by + H + 1.6f, lz + 0.3f), 0x6a4a28);
        for (f32 y = by + 1.2f; y < by + H + 0.4f; y += 1.5f)
            mb_box(mb, v3(lx - 1.6f, y, lz - 0.2f), v3(lx + 1.6f, y + 0.3f, lz + 0.2f), 0x8a6038);
        if (g_w->nlad < 48 && g_cxf) {
            int L = g_w->nlad++;
            Vec3 o0 = m4_point(g_cxf, v3(0, 0, 0)), o1 = m4_point(g_cxf, v3(0, 0, -1));
            g_w->lad_bot[L] = m4_point(g_cxf, v3(lx, by, lz - 0.4f));
            g_w->lad_top[L] = m4_point(g_cxf, v3(lx, by + H + 0.6f, lz - 0.4f));
            g_w->lad_out[L] = v3_norm(v3(o1.x - o0.x, 0, o1.z - o0.z));
            if (plat_getenv("BRW_SITES")) LOG("sabre ladder: %.0f %.1f %.0f out %.2f %.2f", g_w->lad_bot[L].x, g_w->lad_bot[L].y, g_w->lad_bot[L].z, g_w->lad_out[L].x, g_w->lad_out[L].z);
        }
    }
    /* stairs inside the arch up to the roof: a steep plank ramp on the back */
    ramp_z(mb, -X - 3.5f, 3.0f, Z + 18, by + 0.2f, -Z + 1, by + H + 0.6f);
    mb_box(mb, v3(-X - 7, by, -Z - 1), v3(-X - 6.2f, by + H + 0.6f, -Z), 0x5a3a20);
    flag(mb, X, -Z, by + H + 0.6f, 0x24508C, 0xE8E6DC);
    cannon(mb, 9, -14.5f, by, 2);
    for (int k = 0; k < 4; k++) /* cannon balls */
        mb_box(mb, v3(12 + (k & 1) * 0.9f, by, -11 + (k >> 1) * 0.9f), v3(12.8f + (k & 1) * 0.9f, by + 0.8f, -10.2f + (k >> 1) * 0.9f), 0x1b1b1b);
    add_post(v3(0, by + H + 0.6f, 0), 0, -1, POST_GANG, 13, 1);
    post_fixed();
    add_post(v3(4, by + H + 0.6f, 4), 1, 0, POST_GANG, 13, 1);
    post_fixed();
    add_post(v3(9, by, -9), 0, -1, POST_GANG, 13, 1);
    add_post(v3(-12, by, -6), -1, 0, POST_GANG, 13, 1);
    add_post(v3(4, by, 12), 0, 1, POST_GANG, 13, 1);
    /* up on the roof: a chest of gold and a power-up for whoever climbs the ladder */
    add_chest(v3(-4.0f, by + H + 0.6f, 4.0f));
    if (g_w->npu_spot < 32) g_w->pu_spot[g_w->npu_spot++] = g_cxf ? m4_point(g_cxf, v3(3.5f, by + H + 0.6f, -3.5f)) : v3(3.5f, by + H + 0.6f, -3.5f);
    /* (the freeze pistol that lay here is on the Ice Planet since round 54) */
}

/* A shop: plastered ground floor you can walk into (door, shop window, counter, shelves),
 * a dwelling above. The shopkeeper stands behind the counter, two armed customers browse. */
/* ---- 29-12: a shop's front (facing -z at -Z): what the flat houses lacked. Pillars at the corners on stone feet, display windows set in
 * frames with goods behind them, a sloping striped awning, the name on a board under lamps on bent arms, a cornice with studs. ---- */
static void front_window(MeshBuilder *mb, f32 x0, f32 x1, f32 y0, f32 y1, f32 z, u32 frame, u32 base) {
    wall_pic(mb, ART_SHOPWIN, x0, x1, y0, y1, z - 0.08f, -1, 0xffffff, 1.0f);
    mb_box(mb, v3(x0 - 0.5f, y0, z - 0.55f), v3(x0, y1, z), frame), mb_box(mb, v3(x1, y0, z - 0.55f), v3(x1 + 0.5f, y1, z), frame);
    mb_box(mb, v3(x0 - 0.5f, y1, z - 0.55f), v3(x1 + 0.5f, y1 + 0.5f, z), frame);
    mb_box(mb, v3(x0 - 0.9f, y0 - 0.5f, z - 1.1f), v3(x1 + 0.9f, y0, z), frame);
    for (int k = 0; k < 3; k++) { /* panels under the window */
        f32 w = (x1 - x0) / 3.0f, x = x0 + w * k;
        mb_box(mb, v3(x + 0.25f, y0 - 1.6f, z - 0.3f), v3(x + w - 0.25f, y0 - 0.7f, z), base);
    }
}
static void front_awning(MeshBuilder *mb, f32 x0, f32 x1, f32 y, f32 z, f32 out, u32 c0, u32 c1) {
    const u32 c[2] = {c0, c1};
    awning(mb, v3(x0, y, z), v3(x1 - x0, 0, 0), v3(0, -out * 0.55f, -out), MAX(4, (int)((x1 - x0) / 1.7f)) | 1, c, 2);
    mb_plain_kind(PLAIN_CLOTH);
    for (int s = 0; s < 2; s++) { f32 x = s ? x1 : x0; mb_quad(mb, v3(x, y - out * 0.55f, z - out), v3(x, y, z), v3(x, y - out * 0.55f, z), v3(x, y - out * 0.55f, z), c0, 0.75f); }
    mb_plain_kind(-1);
}
static void front_frame(MeshBuilder *mb, f32 X, f32 Z, f32 by, f32 H, u32 pillar, u32 trim) {
    for (int s = -1; s <= 1; s += 2) {
        f32 a = s < 0 ? -X - 0.5f : X - 1.7f;
        mb_box(mb, v3(a, by, -Z - 0.6f), v3(a + 2.2f, by + H, -Z + 1.6f), pillar);
        mb_box(mb, v3(a - 0.3f, by - 0.3f, -Z - 0.9f), v3(a + 2.5f, by + 1.5f, -Z + 1.9f), 0x8C8E8C);
        mb_box(mb, v3(a - 0.3f, by + H - 2.6f, -Z - 0.9f), v3(a + 2.5f, by + H - 1.8f, -Z + 1.9f), trim);
    }
    mb_box(mb, v3(-X - 0.9f, by + H - 0.6f, -Z - 1.1f), v3(X + 0.9f, by + H + 0.5f, -Z + 0.4f), trim); /* the cornice, studs along it */
    mb_box(mb, v3(-X - 0.5f, by + H - 1.1f, -Z - 0.7f), v3(X + 0.5f, by + H - 0.6f, -Z), pillar);
    for (f32 x = -X + 0.4f; x <= X; x += 1.6f) turned_at(mb, v3(x, by + H + 0.5f, -Z - 0.35f), 6, 0.46f, 0.46f, 0.3f, trim, 1);
}
/* the name board: the picture at its left (art < 0: none), the name in real letters, a frame, lamps over it */
static void front_board(MeshBuilder *mb, const char *name, int art, f32 hw, f32 y0, f32 y1, f32 z, u32 board, u32 frame, u32 ink) {
    f32 h = y1 - y0, pw = art >= 0 ? h * 2.0f : 0.0f, ym = (y0 + y1) * 0.5f;
    const char *t = lang_tr(name);
    mb_box(mb, v3(-hw - 0.35f, y0 - 0.35f, z - 0.4f), v3(hw + 0.35f, y1 + 0.35f, z), frame);
    mb_box(mb, v3(-hw, y0, z - 0.5f), v3(hw, y1, z - 0.4f), board);
    if (art >= 0) wall_pic(mb, art, hw - pw, hw, y0, y1, z - 0.58f, -1, 0xffffff, 1.0f); /* (seen from -z the left is +x) */
    Vec3 c = v3(-pw * 0.5f, ym, z - 0.6f);
    if (lang_has_cjk(t)) sign_cjk(mb, t, c, v3(-1, 0, 0), h * 0.85f, ink);
    else sign_text(mb, SF_SLAB, t, c, v3(-1, 0, 0), v3(0, 1, 0), h * 0.6f, 2.0f * hw - pw - 1.4f, ink);
    for (int k = -1; k <= 1; k++) { /* lamps on bent arms */
        f32 x = k * hw * 0.66f;
        mb_box(mb, v3(x - 0.1f, y1 + 0.9f, z - 1.6f), v3(x + 0.1f, y1 + 1.1f, z), 0x232325);
        mb_box(mb, v3(x - 0.1f, y1 + 0.5f, z - 1.7f), v3(x + 0.1f, y1 + 1.1f, z - 1.5f), 0x232325);
        turned_at(mb, v3(x, y1 + 0.05f, z - 1.6f), 6, 0.7f, 0.2f, 0.55f, 0x2C6238, 0);
    }
}
/* the whole ground floor front of a shop: windows either side of the door (half width D), awnings, pillars, cornice, name board */
static void store_front(MeshBuilder *mb, f32 X, f32 Z, f32 D, f32 by, f32 H, const char *name, int art, f32 hw, u32 frame, u32 cloth, u32 pillar, u32 trim, u32 board) {
    for (int sd = -1; sd <= 1; sd += 2) {
        f32 x0 = sd < 0 ? -X + 3.4f : D + 1.8f, x1 = sd < 0 ? -D - 1.8f : X - 3.4f;
        front_window(mb, x0, x1, by + 2.4f, by + 7.2f, -Z, frame, (frame >> 1) & 0x7f7f7f);
        front_awning(mb, x0 - 0.8f, x1 + 0.8f, by + 9.4f, -Z, 3.0f, cloth, 0xE4E0D2);
    }
    front_awning(mb, -D - 0.6f, D + 0.6f, by + 10.0f, -Z, 3.6f, cloth, 0xE4E0D2);
    front_frame(mb, X, Z, by, H, pillar, trim);
    if (name) front_board(mb, name, art, hw, H < 12.0f ? by + H + 0.9f : by + H - 4.2f, H < 12.0f ? by + H + 2.7f : by + H - 1.5f, -Z - (H < 12.0f ? 0.3f : 0.0f), board, trim, 0xE8D9A0);
}
/* pillars either side of an open garage's mouth (x +-W at z), a beam over it */
static void gate_frame(MeshBuilder *mb, f32 W, f32 z, f32 by, f32 H, u32 pillar, u32 trim) {
    for (int s = -1; s <= 1; s += 2) {
        f32 x = s * (W + 0.5f);
        mb_box(mb, v3(x - 1.0f, by, z - 0.8f), v3(x + 1.0f, by + H, z + 1.2f), pillar);
        mb_box(mb, v3(x - 1.3f, by - 0.2f, z - 1.1f), v3(x + 1.3f, by + 1.6f, z + 1.5f), 0x8C8E8C);
        mb_box(mb, v3(x - 1.3f, by + H - 0.8f, z - 1.1f), v3(x + 1.3f, by + H, z + 1.5f), trim);
        for (int k = 0; k < 3; k++) mb_box(mb, v3(x - 1.05f, by + 1.6f + k * 1.0f, z - 0.85f), v3(x + 1.05f, by + 2.1f + k * 1.0f, z + 1.25f), k & 1 ? 0xD9A52B : 0x232325);
    }
}
static void shop(MeshBuilder *mb, u32 rgb) {
    const f32 X = 16, Z = 11, H = 11, T = 0.8f, D = 4.0f; /* half sizes, storey, wall thickness, door half width */
    f32 by = g_by;
    /* walls with a door in the front (-z) */
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(D, by, -Z), v3(X, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-D, by + 8.5f, -Z), v3(D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z - T), v3(X, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-X + T, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, -Z), v3(X, by + H, Z), rgb, H);
    /* shop windows either side of the door, a striped awning and a sign board */
    store_front(mb, X, Z, D, by, H, NULL, -1, 0.0f, 0x5E3F26, 0x2C6238, 0x9A8E78, 0x5E3F26, 0x1B1B1B);
    mb_box(mb, v3(-6.4f, by + H + 0.6f, -Z - 0.6f), v3(6.4f, by + H + 3.0f, -Z), 0x5E3F26);
    for (int k = 0; k < 4; k++) art_decal(mb, ART_COIN, v3(-3.9f + k * 2.6f, by + H + 1.8f, -Z - 0.64f), v3(-1, 0, 0), 2.0f, 2.0f);
    /* inside: wooden floor, ceiling, counter, shelves with goods */
    mb_texture(mb, t_planks);
    mb_box_tiled(mb, v3(-X + T, by, -Z + T), v3(X - T, by + 0.15f, Z - T), 0xffffff, 8.0f);
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, Z), v3(-X, by + H - 0.05f, Z), 0xd8ccb0, 0.7f);
    mb_box(mb, v3(-9, by, 3), v3(9, by + 3.4f, 5.5f), 0x8a6038);
    cbox(v3(-9, by, 3), v3(9, by + 3.4f, 5.5f));
    mb_box(mb, v3(-9.2f, by + 3.4f, 2.8f), v3(9.2f, by + 3.7f, 5.7f), 0xc8a070);
    for (int sh = 0; sh < 3; sh++) { /* shelves on the back wall */
        f32 y = by + 2.0f + sh * 2.8f;
        mb_box(mb, v3(-X + 2, y, Z - T - 2.2f), v3(X - 2, y + 0.3f, Z - T), 0x6a4a28);
        for (int g = 0; g < 9; g++)
            mb_box(mb, v3(-X + 3 + g * 3.3f, y + 0.3f, Z - T - 1.9f), v3(-X + 4.8f + g * 3.3f, y + 1.6f + (g & 1) * 0.6f, Z - T - 0.4f),
                   g_colors[(g + sh * 4) % 10]);
    }
    barrel_at(mb, v3(-X + 2.8f, by, -Z + 3.2f), 1.0f), crate_at(mb, v3(-X + 5.8f, by, -Z + 3.2f), 1.2f, 2.5f, 1.2f);
    /* the dwelling upstairs */
    g_by = by + H;
    g_front = FRONT_SHOP;
    colonial(mb, v3(0, 0, 0), -X, -Z, X, Z, 1, rgb, 0);
    g_front = FRONT_PORCH;
    g_by = by;
    int grp = shop_group();
    add_post(v3(0, by + 0.15f, 8), 0, -1, POST_SHOPKEEPER, grp, 0);
    add_post(v3(-10, by + 0.15f, -4), 1, 0, POST_CUSTOMER, grp, 1);
    add_post(v3(11, by + 0.15f, -1), -1, 0, POST_CUSTOMER, grp, 1);
}

/* Imperial trading post: white walls over a grey stone ground floor, red roof */
/* 16-12: the trading post made into the pirate maths school - walk in through the door (-z): a classroom, the
 * blackboard on the back wall, the teacher (the skeleton pirate, peds.c POST_TEACHER) by his desk, pupils at their desks.
 * {X} in front of the desk: the sums (mathclass.c, World.math_p). Signs on the front and the roof, two in the grass. */
static void math_school(MeshBuilder *mb) {
    const f32 X = 26, Z = 15, H = 14, T = 0.8f, D = 3.0f, DH = 7.0f;
    const u32 WALL = 0x96503C, RED = 0xA8261C, YEL = 0xD9A52B, WOOD = 0x8a6038;
    f32 by = g_by;
    const u32 br = art_tex(ART_BRICKS);
    solid(mb, v3(0, 0, 0), br, v3(-X, by, -Z), v3(-D, by + H, -Z + T), WALL, 9.6f); /* the walls, a door in the front */
    solid(mb, v3(0, 0, 0), br, v3(D, by, -Z), v3(X, by + H, -Z + T), WALL, 9.6f);
    solid(mb, v3(0, 0, 0), br, v3(-D, by + DH, -Z), v3(D, by + H, -Z + T), WALL, 9.6f);
    solid(mb, v3(0, 0, 0), br, v3(-X, by, Z - T), v3(X, by + H, Z), WALL, 9.6f);
    solid(mb, v3(0, 0, 0), br, v3(-X, by, -Z), v3(-X + T, by + H, Z), WALL, 9.6f);
    solid(mb, v3(0, 0, 0), br, v3(X - T, by, -Z), v3(X, by + H, Z), WALL, 9.6f);
    solid(mb, v3(0, 0, 0), 0, v3(-X, by + H, -Z), v3(X, by + H + 0.5f, Z), 0xb8b8b0, 9.6f); /* (the roof slab) */
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, Z), v3(-X, by + H - 0.05f, Z), 0xF4F0E0, 0.75f);
    mb_texture(mb, t_planks); /* a wooden floor */
    mb_quad_uv(mb, v3(-X + T, by + 0.14f, -Z + T), v3(-X + T, by + 0.14f, Z - T), v3(X - T, by + 0.14f, Z - T), v3(X - T, by + 0.14f, -Z + T), 0, 0, 4, 8, 0xC89A68, 1.0f);
    mb_texture(mb, 0);
    for (int sd = -1; sd <= 1; sd += 2) { /* 19-12: two bookcases inside the front wall, either side of the door */
        f32 cx = sd * 16.0f, zf = -Z + T + 1.2f;
        solid(mb, v3(0, 0, 0), 0, v3(cx - 4.2f, by, -Z + T), v3(cx + 4.2f, by + 6.8f, zf), 0x6a4426, 1.0f);
        for (int r = 0; r < 3; r++)
            for (int c = -1; c <= 1; c += 2) art_decal(mb, ART_BOOKS, v3(cx + c * 2.0f, by + 1.25f + r * 2.1f, zf + 0.03f), v3(1, 0, 0), 3.9f, 1.95f);
    }
    for (int sd = -1; sd <= 1; sd += 2) /* windows on the long sides (outside and in) */
        for (int k = -1; k <= 1; k++)
            for (int io = 1; io < 2; io++) { /* (inside only: outside they are real windows) */
                f32 x = io ? sd * (X - T - 0.06f) : sd * (X + 0.06f);
                mb_box(mb, v3(x - 0.05f, by + 3.0f, k * 8.0f - 2.0f), v3(x + 0.05f, by + 7.0f, k * 8.0f + 2.0f), 0x6aa0d8);
            }
    for (int k = 0; k < 3; k++) mb_box(mb, v3(-12.0f + k * 12.0f - 2.0f, by + H - 0.4f, -1.0f), v3(-12.0f + k * 12.0f + 2.0f, by + H - 0.05f, 1.0f), 0xfff4d0);
    for (int k = 0; k < 3; k++) /* tall windows in the front, a stone foot, corners in blocks */
        for (int sd = -1; sd <= 1; sd += 2) house_frame(mb, ART_HOUSEWIN, sd * (8.0f + k * 5.8f) - 1.7f, sd * (8.0f + k * 5.8f) + 1.7f, by + 3.0f, by + 7.2f, -Z, -1);
    for (int sd = 0; sd < 2; sd++) for (int k = -1; k <= 1; k++) house_side_window(mb, ART_HOUSEWIN, sd ? X : -X, sd, by + 3.0f, by + 7.4f, k * 8.0f);
    house_quoins(mb, -X, -Z, X, Z, by + 0.2f, by + H - 1.0f, 0xC2A878);
    front_awning(mb, -D - 0.8f, D + 0.8f, by + 9.6f, -Z, 3.0f, 0xD9A52B, 0xA8261C);
    face_box(mb, 15, v3(-X - 0.5f, by + H - 0.9f, -Z - 0.5f), v3(X + 0.5f, by + H + 0.6f, Z + 0.5f), 0xE4E0D2);
    /* the blackboard with sums in chalk, the teacher's desk */
    const f32 zb = Z - T - 0.12f;
    mb_box(mb, v3(-10.0f, by + 2.6f, zb - 0.3f), v3(10.0f, by + 8.4f, zb), WOOD);
    mb_box(mb, v3(-9.6f, by + 3.0f, zb - 0.36f), v3(9.6f, by + 8.0f, zb - 0.3f), 0x1e4a32);
    sign_letters(mb, "1+2=3", 4.0f, by + 6.0f, zb - 0.36f, 0.3f, 0xF4F4E8);
    sign_letters(mb, "4+3=7", -4.0f, by + 6.0f, zb - 0.36f, 0.3f, 0xF4F4E8);
    sign_letters(mb, "5+8=?", 0.0f, by + 3.8f, zb - 0.36f, 0.3f, YEL);
    mb_box(mb, v3(-4.0f, by, 8.0f), v3(4.0f, by + 2.7f, 10.0f), WOOD);
    cbox(v3(-4.0f, by, 8.0f), v3(4.0f, by + 2.7f, 10.0f));
    add_post(v3(5.5f, by + 0.2f, 11.0f), 0, -1, POST_TEACHER, 1, 0);
    post_fixed();
    g_w->math_p = g_cxf ? m4_point(g_cxf, v3(0, by + 0.2f, 5.5f)) : v3(0, by + 0.2f, 5.5f);
    g_w->math_on = 1;
    /* the pupils' desks and chairs (facing the board), five pupils */
    static const f32 dx[4] = {-17.0f, -9.0f, 9.0f, 17.0f}, dz[3] = {-8.0f, -2.0f, 4.0f};
    int np = 0;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++) {
            f32 x = dx[c], z = dz[r];
            mb_box(mb, v3(x - 2.0f, by, z - 0.8f), v3(x + 2.0f, by + 2.2f, z + 0.8f), 0xb07a48);
            cbox(v3(x - 2.0f, by, z - 0.8f), v3(x + 2.0f, by + 2.2f, z + 0.8f));
            mb_box(mb, v3(x - 0.8f, by, z - 3.9f), v3(x + 0.8f, by + 1.55f, z - 2.3f), (r + c) & 1 ? 0x2050c0 : RED);
            if (((r * 4 + c) * 7) % 12 < 5 && np < 5) add_post(v3(x, by + 1.8f, z - 3.1f), 0, 1, POST_SEAT, 1, 0), np++; /* (16-12: 0.9 further
                                                     * from the desk - so close they were lifted up onto its top) */
        }
    /* outside: a sign over the door, a big sum on the roof, two little signs in the grass */
    front_board(mb, "PIRATE SCHOOL", -1, 11.0f, by + 10.2f, by + 12.6f, -Z, 0x24508C, 0xE4E0D2, 0xE8D9A0);
    for (int sd = -1; sd <= 1; sd += 2) mb_box(mb, v3(sd * 7.0f - 0.4f, by + H, -Z + 1.0f), v3(sd * 7.0f + 0.4f, by + H + 22.0f, -Z + 1.8f), 0x3a3a40);
    mb_box(mb, v3(-10.0f, by + H + 15.0f, -Z + 0.9f), v3(10.0f, by + H + 22.5f, -Z + 1.0f), 0x1e4a32);
    mb_box(mb, v3(-10.6f, by + H + 14.4f, -Z + 1.0f), v3(10.6f, by + H + 23.1f, -Z + 1.9f), WOOD);
    sign_letters(mb, "1+1=2", 0.0f, by + H + 16.2f, -Z + 0.9f, 1.0f, 0xF4F4E8);
    for (int sd = -1; sd <= 1; sd += 2) {
        f32 x = sd * 14.0f, z = -Z - 10.0f;
        const char *t = sd < 0 ? "1+1=PIRATE" : "2+2=4";
        f32 w = (f32)strlen(t) * 4 * 0.3f * 0.5f + 0.6f;
        mb_box(mb, v3(x - 0.25f, by - 1.0f, z - 0.15f), v3(x + 0.25f, by + 2.6f, z + 0.25f), 0x5a3a20); /* (16-12: up to the board - it went up
                                                                                                         * through the letters) */
        mb_box(mb, v3(x - w, by + 2.6f, z - 0.1f), v3(x + w, by + 4.8f, z + 0.3f), 0xF4F0E0);
        sign_letters(mb, t, x, by + 3.1f, z - 0.1f, 0.3f, RED);
    }
}

/* pirate hideout: plank shack on stilts with a black flag */
static void hideout(MeshBuilder *mb) {
    f32 by = g_by;
    for (int i = 0; i < 4; i++) {
        f32 x = (i & 1) ? 9 : -9, z = (i & 2) ? 7 : -7;
        turned_at(mb, v3(x, by - 6, z), 6, 0.9f, 0.75f, 9.0f, 0x5E4A32, 0);
    }
    g_by = by + 3;
    shack(mb, -10, -8, 10, 8);
    g_by = by;
    flag(mb, 9, -8, by + 12, 0x1B1B1B, 0x1B1B1B);
}

/* imperial guard house: stone ground floor, white upper floor with battlements, red/yellow flag */
static void guard_house(MeshBuilder *mb) {
    u32 saved = t_wall;
    t_wall = t_stone;
    solid(mb, v3(0, 0, 0), t_wall, v3(-16, g_by, -12), v3(16, g_by + 11, 12), 0xb8b8b0, 9.6f);
    t_wall = saved;
    f32 by = g_by;
    house_door(mb, 0, by, -12.0f);
    house_quoins(mb, -16, -12, 16, 12, by, by + 10.6f, 0xC2A878);
    for (int k = -1; k <= 1; k += 2) house_frame(mb, ART_HOUSEWIN, k * 9.0f - 1.8f, k * 9.0f + 1.8f, by + 3.4f, by + 7.6f, -12.0f, -1);
    g_by = by + 11;
    g_cren_h = 1.4f; /* round 69: low merlons - Redbeard hops over them (a jump is ~2.5) */
    colonial(mb, v3(0, 0, 0), -15, -11, 15, 11, 1, 0xE8E6DC, 1);
    g_cren_h = 2.5f;
    g_by = by;
    { /* round 50: the battlements hold you in up on the roof (a gap at the back for the admirals' fort's ladder) */
        f32 ty = by + 22.0f, hy = ty + 1.4f;
        cbox(v3(-15, ty, -11), v3(15, hy, -9));
        cbox(v3(-15, ty, -11), v3(-13, hy, 11));
        cbox(v3(13, ty, -11), v3(15, hy, 11));
        cbox(v3(-15, ty, 9), v3(-3.0f, hy, 11));
        cbox(v3(0.5f, ty, 9), v3(15, hy, 11));
    }
    flag(mb, 12, 8, by + 22 + 2, 0xA8261C, 0xD9A52B);
    cannon(mb, -8, -14.5f, by, 2);
    cannon(mb, 8, -14.5f, by, 2);
}

static Model *g_stall[4]; /* the market stalls (built with the other breakable props in worldgen.c) */
/* market square: four stalls with striped awnings (each its own breakable prop, g_stall - round 52) */
static void market(MeshBuilder *mb) {
    f32 by = g_by;
    art_box(mb, ART_TILES, v3(-21, by, -21), v3(21, by + 0.25f, 21), 0xA89C84, 9.0f); /* paved square */
    for (int k = 0; k < 4; k++) {
        f32 cx = (k & 1) ? 10.0f : -10.0f, cz = (k & 2) ? 10.0f : -10.0f;
        if (!g_stall[k] || !g_cxf || g_w->nbrk >= 1590 || g_w->ninst >= MAX_INST - 50) continue;
        Mat4 lx = m4_translate(v3(cx, by, cz));
        brk_begin();
        add_inst(g_stall[k], m4_mul(g_cxf, &lx), m4_point(g_cxf, v3(cx, by + 4.0f, cz)), 8.0f);
        cbox(v3(cx - 5, by, cz - 2.5f), v3(cx + 5, by + 3.2f, cz + 2.5f));
        brk_end(5.0f);
    }
}

static f32 g_site_gap = 8.0f; /* clear space between building sites */
/* 16-12: is world point (x, z) within r of a pedestrian lane (World.walk) built so far? (props off the footpaths) */
static int near_walk_lane(f32 x, f32 z, f32 r) {
    if (!g_w || !g_w->walk) return 0;
    for (int i = 0; i < g_w->nwalk; i++) {
        Vec3 a = g_w->walk[i];
        Vec3 b = i + 1 < g_w->nwalk && !g_w->walk_brk[i] ? g_w->walk[i + 1] : a;
        f32 ex = b.x - a.x, ez = b.z - a.z, ll = ex * ex + ez * ez;
        f32 t = ll > 1e-6f ? ((x - a.x) * ex + (z - a.z) * ez) / ll : 0.0f;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        f32 dx = a.x + ex * t - x, dz = a.z + ez * t - z;
        if (dx * dx + dz * dz < r * r) return 1;
    }
    return 0;
}
static int site_free(const Site *s, int n, f32 x, f32 z, f32 r) {
    for (int i = 0; i < n; i++)
        if (fabsf(s[i].x - x) < s[i].hx + r + g_site_gap && fabsf(s[i].z - z) < s[i].hz + r + g_site_gap) return 0;
    return 1;
}

/* LEGO Racers arrow signs on the outside of sharp curves: a row of boards pointing into the
 * bend, one row for each driving direction (back to back) */
static void curve_signs(int first, int count) {
    if (!g_m_sign) return;
    int last = -100;
    for (int s = 0; s < count; s++) {
        int a = first + (s - 7 + count) % count, m = first + s, b = first + (s + 7) % count;
        f32 d0x = g_path[m].x - g_path[a].x, d0z = g_path[m].z - g_path[a].z;
        f32 d1x = g_path[b].x - g_path[m].x, d1z = g_path[b].z - g_path[m].z;
        f32 l0 = sqrtf(d0x * d0x + d0z * d0z) + 1e-4f, l1 = sqrtf(d1x * d1x + d1z * d1z) + 1e-4f;
        f32 cross = (d0x * d1z - d0z * d1x) / (l0 * l1), dot = (d0x * d1x + d0z * d1z) / (l0 * l1);
        f32 turn = atan2f(cross, dot); /* + = turning towards +side (left in x/z with y up) */
        if (fabsf(turn) < 0.26f || s - last < 25) continue;
        if (g_path[m].tunnel || g_path[m].board) continue;
        { /* never across the mouth of a side road (signs stand on the outside of the bend) */
            f32 ux0, uz0;
            side_at(first, count, 1, s, &ux0, &uz0);
            f32 out0 = turn > 0 ? -1.0f : 1.0f;
            int junction = 0;
            for (int k = -10; k <= 10 && !junction; k += 2) {
                int si = first + (s + k + count) % count;
                f32 px = g_path[si].x + ux0 * out0 * (ROAD_HW + 4.0f), pz = g_path[si].z + uz0 * out0 * (ROAD_HW + 4.0f);
                for (int j = 0; j < g_npath && !junction; j++) {
                    if (g_path[j].pid == g_path[si].pid) continue;
                    f32 dx = g_path[j].x - px, dz = g_path[j].z - pz;
                    junction = dx * dx + dz * dz < (ROAD_HW + 6.0f) * (ROAD_HW + 6.0f);
                }
            }
            if (junction) continue;
        }
        last = s;
        f32 ux, uz;
        side_at(first, count, 1, s, &ux, &uz);
        f32 out = turn > 0 ? -1.0f : 1.0f; /* the outside of the bend */
        for (int k = -1; k <= 1; k++) {
            int si = first + (s + k * 3 + count) % count;
            f32 sx, sz;
            side_at(first, count, 1, (s + k * 3 + count) % count, &sx, &sz);
            f32 px = g_path[si].x + sx * out * (ROAD_HW + 2.5f), pz = g_path[si].z + sz * out * (ROAD_HW + 2.5f);
            f32 gy = isl_h(px, pz);
            if (gy < g_path[si].h - 3.0f) gy = g_path[si].h; /* on an embankment: stand at road level */
            /* the board faces the oncoming driver: its normal (model z) along the road */
            f32 fx = -sz, fz = sx; /* road direction at this sample */
            f32 yaw = atan2f(fx, fz);
            /* arrow points into the bend: mirror for one turning direction */
            place_model(g_m_sign, 0.36f, g_ic, px, pz, gy, yaw, turn > 0 ? 1.0f : -1.0f, 0);
            if (k == 0 && plat_getenv("BRW_SITES"))
                LOG("sign at %.0f %.1f %.0f road dir %.2f %.2f turn %.2f", g_ic.x + px, gy, g_ic.z + pz, fx, fz, turn);
            place_model(g_m_sign, 0.36f, g_ic, px + fx * 0.8f, pz + fz * 0.8f, gy, yaw + 3.14159265f,
                        turn > 0 ? -1.0f : 1.0f, 0);
        }
    }
}

/* building: mesh in local coords, instance + collision rotated by quarter turns q */
/* ---- more of the pirate town ---- */

/* block letters (3x5) on a sign board in the building frame, facing -z at z = zf */
static void sign_letters(MeshBuilder *mb, const char *t, f32 cx, f32 y0, f32 zf, f32 px, u32 ink) {
    t = lang_tr(t); /* (21-12: the sign in the chosen language - lang/<code>.txt) */
    if (lang_has_cjk(t)) { sign_cjk(mb, t, v3(cx, y0 + 2.5f * px, zf - 0.27f), v3(-1, 0, 0), 7.0f * px, ink); return; }
    /* 29-12: real lettering (asset/signfont.c), as big as the block letters were and no wider than they had room for */
    int cols = 0;
    for (const char *p = t; *p; p++) cols += (*p & 0xC0) != 0x80 ? 4 : 0;
    sign_text(mb, SF_SLAB, t, v3(cx, y0 + 2.6f * px, zf - 0.09f), v3(-1, 0, 0), v3(0, 1, 0), 5.6f * px, (f32)cols * px, ink);
}

/* register a ladder (building frame) from (x, y0, z) up to y1; out = the climber's side (frame direction) */
static void frame_ladder(MeshBuilder *mb, f32 x, f32 z, f32 y0, f32 y1, f32 ox, f32 oz) {
    f32 sx = oz, sz = -ox; /* across the ladder */
    for (int sd = -1; sd <= 1; sd += 2)
        mb_box(mb, v3(x + sx * sd * 1.6f - 0.25f, y0, z + sz * sd * 1.6f - 0.25f), v3(x + sx * sd * 1.6f + 0.25f, y1 + 1.4f, z + sz * sd * 1.6f + 0.25f), 0x6a4a28);
    for (f32 y = y0 + 1.2f; y < y1 + 0.3f; y += 1.5f)
        mb_box(mb, v3(x - fabsf(sx) * 1.6f - 0.2f * fabsf(sz), y, z - fabsf(sz) * 1.6f - 0.2f * fabsf(sx)),
               v3(x + fabsf(sx) * 1.6f + 0.2f * fabsf(sz), y + 0.3f, z + fabsf(sz) * 1.6f + 0.2f * fabsf(sx)), 0x8a6038);
    if (g_w->nlad < 48 && g_cxf) {
        int L = g_w->nlad++;
        Vec3 o0 = m4_point(g_cxf, v3(0, 0, 0)), o1 = m4_point(g_cxf, v3(ox, 0, oz));
        g_w->lad_bot[L] = m4_point(g_cxf, v3(x + ox * 0.4f, y0, z + oz * 0.4f));
        g_w->lad_top[L] = m4_point(g_cxf, v3(x + ox * 0.4f, y1, z + oz * 0.4f));
        g_w->lad_out[L] = v3_norm(v3(o1.x - o0.x, 0, o1.z - o0.z));
    }
}

/* a helicopter pad on a flat roof (part of the building's own model): a round dark pad, a white ring and a white H at (x, y, z)
 * in the building's frame; what is parked there is kept and saved like on the base's pads */
#define HPAD_R 9.0f
static void roof_pad(MeshBuilder *mb, f32 x, f32 y, f32 z) {
    if (g_w->nhpad >= 4 || !g_cxf) return;
#define HP(X, Z, DY) v3(x + (X), y + (DY), z + (Z))
    const int N = 20;
    for (int k = 0; k < N; k++) {
        f32 a0 = 6.2831853f * k / N, a1 = 6.2831853f * (k + 1) / N;
        f32 c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1), r0 = HPAD_R - 1.6f, r1 = HPAD_R - 0.8f;
        mb_quad(mb, HP(0, 0, 0.16f), HP(c1 * HPAD_R, s1 * HPAD_R, 0.16f), HP(c0 * HPAD_R, s0 * HPAD_R, 0.16f), HP(0, 0, 0.16f), 0x3c3c42, 1.0f);
        mb_quad(mb, HP(c0 * r0, s0 * r0, 0.22f), HP(c0 * r1, s0 * r1, 0.22f), HP(c1 * r1, s1 * r1, 0.22f), HP(c1 * r0, s1 * r0, 0.22f), 0xE8E6DC, 1.0f);
    }
    static const f32 Hb[3][4] = {{-3.2f, -2.4f, -4.0f, 4.0f}, {2.4f, 3.2f, -4.0f, 4.0f}, {-2.4f, 2.4f, -0.45f, 0.45f}}; /* the H */
    for (int k = 0; k < 3; k++)
        mb_quad(mb, HP(Hb[k][0], Hb[k][2], 0.22f), HP(Hb[k][0], Hb[k][3], 0.22f), HP(Hb[k][1], Hb[k][3], 0.22f), HP(Hb[k][1], Hb[k][2], 0.22f), 0xE8E6DC, 1.0f);
#undef HP
    int i = g_w->nhpad++;
    g_w->hpad[i] = m4_point(g_cxf, v3(x, y, z)), g_w->hpad_roof[i] = 1;
    if (plat_getenv("BRW_SITES")) LOG("roof heli pad at %.0f %.1f %.0f", g_w->hpad[i].x, g_w->hpad[i].y, g_w->hpad[i].z);
}

/* the tavern (KRO): a wide two-storey house, a hanging sign, tables with benches outside, pirates having a sit-down */
static void tavern(MeshBuilder *mb) {
    f32 by = g_by;
    colonial(mb, v3(0, 0, 0), -20, -11, 20, 11, 2, 0xE4CD9E, 0);
    beam(mb, v3(11, by + 11.0f, -11), v3(11, by + 11.0f, -15.4f), 0.16f, 0x232325), beam(mb, v3(11, by + 9.6f, -11), v3(11, by + 10.9f, -13.4f), 0.12f, 0x232325);
    mb_box(mb, v3(6.8f, by + 6.9f, -15.1f), v3(15.2f, by + 10.6f, -14.3f), 0x5E3F26);
    mb_box(mb, v3(7.2f, by + 7.3f, -15.2f), v3(14.8f, by + 10.2f, -15.0f), 0x24508C);
    sign_letters(mb, "INN", 11.0f, by + 7.7f, -15.2f, 0.42f, 0xD9A52B);
    for (int t = 0; t < 2; t++) { /* tables with benches on both long sides; people sit at them */
        f32 tx = -10.0f + t * 12.0f, tz = -20.0f;
        art_box(mb, ART_FENCE, v3(tx - 3.6f, by + 2.25f, tz - 1.5f), v3(tx + 3.6f, by + 2.6f, tz + 1.5f), 0xE8D4B0, 3.0f);
        for (int l = -1; l <= 1; l += 2) beam(mb, v3(tx + l * 2.6f, by, tz - 1.2f), v3(tx + l * 2.6f, by + 2.3f, tz + 0.9f), 0.18f, 0x5E4A32), beam(mb, v3(tx + l * 2.6f, by, tz + 1.2f), v3(tx + l * 2.6f, by + 2.3f, tz - 0.9f), 0.18f, 0x5E4A32);
        cbox(v3(tx - 3.5f, by, tz - 1.4f), v3(tx + 3.5f, by + 2.6f, tz + 1.4f));
        for (int s = -1; s <= 1; s += 2) {
            mb_box(mb, v3(tx - 3.5f, by + 1.6f, tz + s * 3.0f - 0.6f), v3(tx + 3.5f, by + 1.9f, tz + s * 3.0f + 0.6f), 0x7A5E3A);
            for (int l = -1; l <= 1; l += 2) mb_box(mb, v3(tx + l * 2.7f - 0.2f, by, tz + s * 3.0f - 0.5f), v3(tx + l * 2.7f + 0.2f, by + 1.6f, tz + s * 3.0f + 0.5f), 0x5E4A32);
            add_post(v3(tx + (s > 0 ? 1.6f : -1.6f), by + 1.8f, tz + s * 3.1f), 0, (f32)-s, POST_SEAT, 1, 0);
        }
        for (int m = 0; m < 2; m++) /* mugs */
            turned_at(mb, v3(tx - 1.2f + m * 2.5f, by + 2.6f, tz), 6, 0.36f, 0.32f, 0.75f, 0x8C6A3A, 0), turned_at(mb, v3(tx - 1.2f + m * 2.5f, by + 3.35f, tz), 6, 0.36f, 0.25f, 0.2f, 0xE8E6DC, 1);
        bpl_prop_at(g_cxf, "spizza", "yellow", v3(tx + 0.05f, by + 2.6f, tz), v3(0, 0, -1), 0.5f, 0); /* 21-12: LR's pizza */
    }
    for (int k = 0; k < 3; k++) barrel_at(mb, v3(18.4f, by + (k == 2 ? 2.8f : 0.0f), k == 2 ? -13.2f : -14.4f + k * 2.5f), 1.0f);
    add_post(v3(0, by + 0.2f, -12.5f), 0, -1, POST_VENDOR, 1, 0); /* the landlord sells at the door */
}

/* one piece of cafe furniture at site-local (x, by, z), its local +x turned to (dx, dz): an instance of its own, a
 * breakable prop (half = collision box half-size, h its height; 0 = none: chairs) */
static void cafe_piece(Model *m, f32 x, f32 by, f32 z, f32 dx, f32 dz, f32 half, f32 h) {
    if (!m || !g_cxf || g_w->nbrk >= 1590 || g_w->ninst >= MAX_INST - 50) return;
    Mat4 lx = {{dx, 0, dz, 0, 0, 1, 0, 0, -dz, 0, dx, 0, x, by, z, 1}}; /* (x axis -> (dx, dz)) */
    Mat4 xf = m4_mul(g_cxf, &lx);
    Vec3 c = m4_point(g_cxf, v3(x, by + 1.5f, z));
    brk_begin();
    add_inst(m, xf, c, half > 0 ? 5.0f : 3.0f);
    if (half > 0) cbox(v3(x - half, by, z - half), v3(x + half, by + h, z + half));
    brk_end(half > 0 ? 2.2f : 1.4f);
}

/* restaurant (cafe): a small house with a striped awning and a CAFE sign, and in front a terrace: four little
 * tables under parasols, a chair on every side, guests sitting at them, a waiter at the door */
static void restaurant(MeshBuilder *mb) {
    f32 by = g_by;
    g_front = FRONT_DOOR;
    colonial(mb, v3(0, 0, 0), -14, 2, 14, 18, 1, 0xE8E6DC, 0);
    g_front = FRONT_PORCH;
    for (int sd = -1; sd <= 1; sd += 2) front_awning(mb, sd * 7.8f - 5.0f, sd * 7.8f + 5.0f, by + 9.3f, 2.0f, 3.4f, 0xA8261C, 0xE4E0D2);
    front_board(mb, "CAFE", -1, 5.0f, by + 9.2f, by + 11.2f, 1.6f, 0x2C6238, 0xE4E0D2, 0xE8D9A0);
    art_box(mb, ART_TILES, v3(-16.0f, by, -26.0f), v3(16.0f, by + 0.15f, 1.0f), 0xB49C78, 7.0f);
    for (int t = 0; t < 4; t++) { /* the tables and chairs are their own breakable props (g_cafe_*: a car smashes them) */
        f32 tx = (t & 1) ? 7.5f : -7.5f, tz = (t & 2) ? -19.0f : -8.5f;
        cafe_piece(g_cafe_table[t], tx, by, tz, 1.0f, 0.0f, 1.6f, 2.6f);
        bpl_prop_at(g_cxf, "spizza", "yellow", v3(tx - 0.8f, by + 2.6f, tz - 0.9f), v3(0, 0, -1), 0.42f, 0); /* 21-12: LR's pizza */
        for (int c = 0; c < 4; c++) { /* chairs on all four sides, facing the table; most have someone on them */
            f32 dx = c == 0 ? -1 : c == 1 ? 1 : 0, dz = c == 2 ? -1 : c == 3 ? 1 : 0;
            f32 cx = tx + dx * 2.8f, cz = tz + dz * 2.8f;
            cafe_piece(g_cafe_chair, cx, by, cz, dx, dz, 0.0f, 0.0f);
            if ((t + c) % 4 != 3) add_post(v3(cx, by + 1.8f, cz), -dx, -dz, POST_SEAT, 1, 0);
        }
    }
    for (int k = 0; k < 6; k++) /* flower boxes round the terrace */
    {
        f32 x = -14.0f + k * 5.6f;
        mb_box(mb, v3(x - 2.0f, by, -26.6f), v3(x + 2.0f, by + 1.2f, -25.4f), 0x7A5E3A);
        for (int q = 0; q < 4; q++) turned_at(mb, v3(x - 1.5f + q, by + 1.2f, -26.0f), 5, 0.55f, 0.1f, 0.8f + 0.25f * (q & 1), q & 1 ? 0xA8261C : 0x2C6238, 0);
    }
    add_post(v3(3.0f, by + 0.2f, -1.0f), 0, -1, POST_VENDOR, 1, 0); /* the waiter */
}

/* lighthouse: red and white stripes, a gallery with a ladder up to it, a lantern that shines at night */
static void lighthouse(MeshBuilder *mb) {
    f32 by = g_by, H = 40.0f;
    turned_tex(mb, ART_W_STONE, 12, 9.4f, 8.4f, by - 3, by + 2, 0x9C988C, 8, 1);
    turned(mb, 12, 8.4f, 6.0f, by + 2, by + 2.05f, 0x9C988C, 1); /* rock plinth */
    cbox(v3(-8, by - 3, -8), v3(8, by + 2, 8));
    for (int k = 0; k < 8; k++) {
        f32 y0 = by + 2 + k * (H / 8), y1 = y0 + H / 8, r = 6.0f - k * 0.3f;
        turned_tex(mb, ART_SURF_PLASTER, 12, r, r - 0.3f, y0, y1, (k & 1) ? 0xE8E6DC : 0xA8261C, 4, 1);
        if (k == 3 || k == 5) house_frame(mb, ART_HOUSEWIN, -0.9f, 0.9f, y0 + 1.0f, y0 + 3.4f, -r * 0.97f, -1);
    }
    cbox(v3(-5.5f, by + 2, -5.5f), v3(5.5f, by + H + 2, 5.5f));
    f32 gy = by + H + 2;
    turned(mb, 12, 3.9f, 6.5f, gy - 1.6f, gy, 0xE8E6DC, 0), turned(mb, 12, 6.8f, 6.8f, gy, gy + 0.6f, 0x3A3C3E, 1);                /* gallery floor */
    cquad(v3(-6.5f, gy + 0.6f, -6.5f), v3(-6.5f, gy + 0.6f, 6.5f), v3(6.5f, gy + 0.6f, 6.5f), v3(6.5f, gy + 0.6f, -6.5f), S_ROAD);
    for (int k = 0; k < 8; k++) {                                /* railing posts (none where the ladder comes up at +z) */
        f32 a = k * 0.7853982f + 0.3927f;
        turned_at(mb, v3(cosf(a) * 6.2f, gy + 0.6f, sinf(a) * 6.2f), 4, 0.14f, 0.14f, 2.0f, 0x232325, 1);
        if (k != 1) for (int r = 0; r < 2; r++) beam(mb, v3(cosf(a) * 6.2f, gy + 1.5f + r, sinf(a) * 6.2f), v3(cosf(a + 0.785f) * 6.2f, gy + 1.5f + r, sinf(a + 0.785f) * 6.2f), 0.1f, 0x232325);
    }
    turned(mb, 8, 3.3f, 3.3f, gy + 0.6f, gy + 1.4f, 0xA8261C, 1), turned(mb, 8, 2.8f, 2.8f, gy + 1.4f, gy + 4.6f, 0xF4E6A8, 0);
    for (int k = 0; k < 8; k++) beam(mb, v3(cosf(k * 0.785f) * 2.95f, gy + 1.4f, sinf(k * 0.785f) * 2.95f), v3(cosf(k * 0.785f) * 2.95f, gy + 4.6f, sinf(k * 0.785f) * 2.95f), 0.14f, 0x232325);           /* the lantern */
    turned(mb, 12, 3.9f, 3.9f, gy + 4.6f, gy + 5.0f, 0x6E1A14, 1), turned(mb, 12, 3.6f, 2.4f, gy + 5.0f, gy + 6.4f, 0xA8261C, 0), turned(mb, 12, 2.4f, 0.4f, gy + 6.4f, gy + 7.2f, 0xA8261C, 1), turned(mb, 6, 0.35f, 0.05f, gy + 7.2f, gy + 9.0f, 0xD9A52B, 0);
    wall_pic(mb, ART_DOOR, -1.7f, 1.7f, by + 2, by + 7.4f, -6.15f, -1, 0xffffff, 1.0f);
    face_box(mb, 23, v3(-2.3f, by + 2, -6.4f), v3(-1.7f, by + 7.4f, -5.4f), 0xE4E0D2), face_box(mb, 23, v3(1.7f, by + 2, -6.4f), v3(2.3f, by + 7.4f, -5.4f), 0xE4E0D2), face_box(mb, 23, v3(-2.6f, by + 7.4f, -6.6f), v3(2.6f, by + 8.1f, -5.2f), 0xE4E0D2); /* door */
    frame_ladder(mb, 0, 6.7f, by + 2, gy + 0.6f, 0, 1);            /* up the back to the gallery */
    for (int k = 1; k < 4; k++) { /* round 50: iron brackets hold the ladder off the tapering tower */
        f32 y = by + 2 + k * 10.0f, face = (6.0f - 0.3f * (f32)(k * 10) / 5.0f) * 0.92f - 0.3f;
        for (int sd = -1; sd <= 1; sd += 2)
            mb_box(mb, v3(sd * 1.6f - 0.15f, y, face), v3(sd * 1.6f + 0.15f, y + 0.35f, 6.7f), 0x3a3a3a);
    }
    if (g_w->nlamps < 700 && g_cxf) {
        g_w->lamp_brk[g_w->nlamps] = 0;
        g_w->lamps[g_w->nlamps++] = m4_point(g_cxf, v3(0, gy + 2.6f, 0));
    }
    /* (round 69: no power-up on the gallery any more) */
}

/* windmill: a round stone tower, a pointed roof and four sails (on the hills) */
static void windmill(MeshBuilder *mb) {
    f32 by = g_by;
    turned_tex(mb, ART_W_STONE, 12, 7.3f, 6.7f, by - 1, by + 5, 0xB4AFA2, 8, 1);
    turned_tex(mb, ART_SURF_PLASTER, 12, 6.7f, 5.0f, by + 5, by + 22, 0xE4DCC4, 4, 2);
    turned(mb, 12, 7.0f, 7.0f, by + 5, by + 5.5f, 0x5E4A32, 1), turned(mb, 12, 5.6f, 5.6f, by + 21.4f, by + 22.2f, 0x5E4A32, 1);
    house_frame(mb, ART_HOUSEWIN, -1.2f, 1.2f, by + 11.5f, by + 14.5f, -6.0f, -1);
    cbox(v3(-6.5f, by, -6.5f), v3(6.5f, by + 22, 6.5f));
    turned_tex(mb, ART_ROOF, 12, 5.7f, 3.4f, by + 22.2f, by + 26.4f, 0x84503A, 6, 1), turned_tex(mb, ART_ROOF, 12, 3.4f, 0.3f, by + 26.4f, by + 29.4f, 0x84503A, 4, 1);
    turned(mb, 6, 0.4f, 0.1f, by + 29.4f, by + 30.8f, 0xD9A52B, 0);
    wall_pic(mb, ART_DOOR, -1.8f, 1.8f, by, by + 6.6f, -7.25f, -1, 0xffffff, 1.0f);
    face_box(mb, 23, v3(-2.4f, by, -7.5f), v3(-1.8f, by + 6.6f, -6.4f), 0x5E4A32), face_box(mb, 23, v3(1.8f, by, -7.5f), v3(2.4f, by + 6.6f, -6.4f), 0x5E4A32), face_box(mb, 23, v3(-2.8f, by + 6.6f, -7.7f), v3(2.8f, by + 7.4f, -6.2f), 0x5E4A32);  /* door */
    rod(mb, v3(0, by + 24, -4.0f), v3(0, by + 24, -9.2f), 0.8f, 0.7f, 8, 0x3A2A1C); /* axle */
    for (int s = 0; s < 4; s++) { /* sails: a lattice frame with cloth, in an X */
        f32 a = 0.7853982f + s * 1.5707963f, ca = cosf(a), sa = sinf(a), cx = 0, cy = by + 24.0f, z = -8.6f;
        Vec3 p0 = v3(cx + ca * 1.5f - sa * 1.6f, cy + sa * 1.5f + ca * 1.6f, z), p1 = v3(cx + ca * 16 - sa * 1.6f, cy + sa * 16 + ca * 1.6f, z);
        Vec3 p2 = v3(cx + ca * 16 + sa * 1.6f, cy + sa * 16 - ca * 1.6f, z), p3 = v3(cx + ca * 1.5f + sa * 1.6f, cy + sa * 1.5f - ca * 1.6f, z);
        p2 = v3(cx + ca * 16, cy + sa * 16, z), p3 = v3(cx + ca * 1.5f, cy + sa * 1.5f, z); /* cloth on one side of the spar, bare laths on the other */
        for (int l = 0; l < 7; l++) { f32 q = 3.4f + l * 2.05f; beam(mb, v3(cx + ca * q - sa * 1.8f, cy + sa * q + ca * 1.8f, z - 0.12f), v3(cx + ca * q + sa * 1.5f, cy + sa * q - ca * 1.5f, z - 0.12f), 0.1f, 0x7E6444); }
        beam(mb, v3(cx + ca * 2.6f + sa * 1.5f, cy + sa * 2.6f - ca * 1.5f, z - 0.12f), v3(cx + ca * 16 + sa * 1.5f, cy + sa * 16 - ca * 1.5f, z - 0.12f), 0.1f, 0x7E6444);
        mb_quad(mb, p0, p1, p2, p3, 0xE4DCC4, 0.95f);
        mb_quad(mb, p3, p2, p1, p0, 0xC8C0A8, 0.85f);
        Vec3 q0 = v3(cx + ca * 1.0f, cy + sa * 1.0f, z - 0.2f), q1 = v3(cx + ca * 16.5f, cy + sa * 16.5f, z - 0.2f);
        mb_quad(mb, v3(q0.x - sa * 0.3f, q0.y + ca * 0.3f, q0.z), v3(q1.x - sa * 0.3f, q1.y + ca * 0.3f, q1.z),
                v3(q1.x + sa * 0.3f, q1.y - ca * 0.3f, q1.z), v3(q0.x + sa * 0.3f, q0.y - ca * 0.3f, q0.z), 0x5a3a20, 1.0f);
    }
}

/* blacksmith: an open shed with a glowing forge, an anvil and a chimney - the smith sells weapons */
static void forge(MeshBuilder *mb) {
    f32 by = g_by;
    for (int k = 0; k < 4; k++) { /* posts */
        f32 x = (k & 1) ? 11.0f : -11.0f, z = (k & 2) ? 8.0f : -8.0f;
        turned_at(mb, v3(x, by, z), 6, 0.7f, 0.6f, 10.0f, 0x5E4A32, 0), turned_at(mb, v3(x, by - 0.2f, z), 6, 1.0f, 0.9f, 1.0f, 0x8C8E8C, 1);
        beam(mb, v3(x, by + 7.0f, z), v3(x > 0 ? x - 2.8f : x + 2.8f, by + 10.0f, z), 0.25f, 0x5E4A32), beam(mb, v3(x, by + 7.0f, z), v3(x, by + 10.0f, z > 0 ? z - 2.6f : z + 2.6f), 0.25f, 0x5E4A32);
        cbox(v3(x - 0.6f, by, z - 0.6f), v3(x + 0.6f, by + 10, z + 0.6f));
    }
    { /* a tiled roof, ridge along x, boarded gables */
        f32 y0 = by + 10.0f, y1 = by + 15.0f;
        mb_box(mb, v3(-12.0f, y0, -9.0f), v3(12.0f, y0 + 0.6f, -8.2f), 0x5E4A32), mb_box(mb, v3(-12.0f, y0, 8.2f), v3(12.0f, y0 + 0.6f, 9.0f), 0x5E4A32);
        mb_texture(mb, art_tex(ART_ROOF));
        mb_quad_uv(mb, v3(-13, y0, -10.4f), v3(-13, y1, 0), v3(13, y1, 0), v3(13, y0, -10.4f), 0, 0, 3.7f, 1.7f, 0x84503A, 1.0f);
        mb_quad_uv(mb, v3(13, y0, 10.4f), v3(13, y1, 0), v3(-13, y1, 0), v3(-13, y0, 10.4f), 0, 0, 3.7f, 1.7f, 0x84503A, 0.75f);
        mb_quad_uv(mb, v3(13, y0 - 0.1f, -10.4f), v3(13, y1 - 0.1f, 0), v3(-13, y1 - 0.1f, 0), v3(-13, y0 - 0.1f, -10.4f), 0, 0, 3.7f, 1.7f, 0x5E4A32, 0.6f);
        mb_quad_uv(mb, v3(-13, y0 - 0.1f, 10.4f), v3(-13, y1 - 0.1f, 0), v3(13, y1 - 0.1f, 0), v3(13, y0 - 0.1f, 10.4f), 0, 0, 3.7f, 1.7f, 0x5E4A32, 0.6f);
        mb_texture(mb, art_tex(ART_FENCE));
        for (int e = -1; e <= 1; e += 2) {
            Vec3 a = v3(e * 12.0f, y0, -9), b = v3(e * 12.0f, y1 - 0.6f, 0), c = v3(e * 12.0f, y0, 9);
            mb_quad_uv(mb, a, b, b, c, 0, 1, 2, 0, 0xCDB890, 0.85f), mb_quad_uv(mb, c, b, b, a, 0, 1, 2, 0, 0xCDB890, 0.7f);
        }
        mb_texture(mb, 0);
        mb_box(mb, v3(-13, y1 - 0.2f, -0.4f), v3(13, y1 + 0.3f, 0.4f), 0x5E3F26);
    }
    solid(mb, v3(0, 0, 0), t_stone, v3(3, by, 2), v3(10, by + 5, 8), 0x8a8680, 4.0f); /* the forge */
    mb_box(mb, v3(4.5f, by + 2.0f, 1.8f), v3(8.5f, by + 3.8f, 2.1f), 0xff7a10);    /* fire glowing in its mouth */
    mb_box(mb, v3(4.5f, by + 5.0f, 3.5f), v3(8.5f, by + 5.2f, 6.5f), 0xffb030);
    solid(mb, v3(0, 0, 0), t_stone, v3(5, by + 5, 4), v3(8, by + 18, 7), 0x7a7670, 4.0f); /* chimney */
    turned_at(mb, v3(-3, by, 0), 8, 1.3f, 1.2f, 1.5f, 0x5E4A32, 1); /* the anvil on its log: a waist, a face, a horn */
    mb_box(mb, v3(-3.9f, by + 1.5f, -0.7f), v3(-2.1f, by + 1.8f, 0.7f), 0x3A3C3E), mb_box(mb, v3(-3.5f, by + 1.8f, -0.45f), v3(-2.5f, by + 2.4f, 0.45f), 0x2E3032);
    mb_box(mb, v3(-4.6f, by + 2.4f, -0.7f), v3(-1.8f, by + 3.2f, 0.7f), 0x4A4D50), rod(mb, v3(-1.8f, by + 2.85f, 0), v3(-0.2f, by + 3.0f, 0), 0.4f, 0.06f, 6, 0x4A4D50);
    barrel_at(mb, v3(1.0f, by, 5.5f), 0.9f);
    cbox(v3(-5, by, -1.4f), v3(-0.6f, by + 3.2f, 1.4f));
    for (int k = 0; k < 3; k++) /* swords on the rack */
        mb_box(mb, v3(-10.5f + k * 1.2f, by + 2, 7.2f), v3(-10.2f + k * 1.2f, by + 7, 7.5f), 0xc8ccd4);
    mb_box(mb, v3(-11, by + 6.5f, 7.0f), v3(-6.5f, by + 7.0f, 7.8f), 0x5a3a20);
    { /* 19-12 (3): a smith's sign hanging from the front of the roof (tools/art/smith_sign.png, both faces) */
        mb_box(mb, v3(-3.4f, by + 6.6f, -9.75f), v3(3.4f, by + 10.0f, -9.45f), 0x3a2414);
        art_decal(mb, ART_SMITH, v3(0.0f, by + 8.3f, -9.79f), v3(-1, 0, 0), 6.4f, 3.2f);
        art_decal(mb, ART_SMITH, v3(0.0f, by + 8.3f, -9.41f), v3(1, 0, 0), 6.4f, 3.2f);
    }
    add_post(v3(-3.0f, by + 0.2f, -4.0f), 0, -1, POST_SMITH, 1, 0); /* the smith sells the bazooka */
}

/* shipyard on the shore: a half-built hull (keel and ribs) on a slipway, scaffolding, timber stacks */
static void shipyard(MeshBuilder *mb) {
    f32 by = g_by;
    if (t_planks) { mb_texture(mb, t_planks); mb_box_tiled(mb, v3(-26, by - 0.6f, -9), v3(26, by + 0.2f, 9), 0xffffff, 8.0f); mb_texture(mb, 0); }
    mb_box(mb, v3(-22, by + 0.2f, -0.6f), v3(22, by + 2.0f, 0.6f), 0x5a3a20); /* keel */
    for (f32 x = -18; x <= 18; x += 4.5f) { /* ribs: a U on each side */
        f32 w = 7.0f * (1.0f - (x * x) / (26.0f * 26.0f));
        for (int s = -1; s <= 1; s += 2) {
            beam(mb, v3(x, by + 1.8f, 0), v3(x, by + 2.6f, s * w * 0.72f), 0.4f, 0x7A5E3A), beam(mb, v3(x, by + 2.4f, s * w * 0.68f), v3(x, by + 4.8f, s * w), 0.38f, 0x7A5E3A), beam(mb, v3(x, by + 4.6f, s * w), v3(x, by + 9.0f, s * w * 0.96f), 0.35f, 0x7A5E3A);
            if (x < 17.9f) { /* the first planks of the hull */
                f32 x1 = x + 4.5f, w1 = 7.0f * (1.0f - (x1 * x1) / (26.0f * 26.0f));
                for (int p = 0; p < 3; p++) beam(mb, v3(x, by + 4.2f + p * 0.85f, s * (w + 0.45f)), v3(x1, by + 4.2f + p * 0.85f, s * (w1 + 0.45f)), 0.42f, p & 1 ? 0x8A6A42 : 0x9A7648);
            }
        }
    }
    mb_box(mb, v3(-12, by + 8.6f, -8.2f), v3(12, by + 9.2f, -7.4f), 0x7a5a30); /* first planks of the gunwale */
    for (int k = 0; k < 4; k++) { /* scaffolding */
        f32 x = -15 + k * 10;
        turned_at(mb, v3(x, by, 8.9f), 6, 0.36f, 0.3f, 13.0f, 0x7E6444, 1);
        if (k < 3) beam(mb, v3(x, by + 1.0f, 8.9f), v3(x + 10, by + 10.4f, 8.9f), 0.16f, 0x7E6444), beam(mb, v3(x, by + 12.6f, 8.9f), v3(x + 10, by + 12.6f, 8.9f), 0.14f, 0x7E6444);
    }
    mb_box(mb, v3(-16, by + 10.5f, 8.2f), v3(16, by + 11.0f, 9.6f), 0x8a6038);
    for (int k = 0; k < 5; k++) /* timber stack */
        rod(mb, v3(-24, by + 0.6f + (k > 2) * 0.95f, -8.0f + (k % 3) * 1.15f + (k > 2) * 0.57f), v3(-14, by + 0.6f + (k > 2) * 0.95f, -8.0f + (k % 3) * 1.15f + (k > 2) * 0.57f), 0.57f, 0.52f, 7, k & 1 ? 0x8A6A42 : 0x74583A);
    cbox(v3(-22, by, -1), v3(22, by + 2.0f, 1));
}

/* wooden lookout tower on stilts: ladder, platform, roof and the Jolly Roger */
static void watchtower(MeshBuilder *mb) {
    f32 by = g_by, H = 18.0f, R = 12.0f; /* R: room up to the roof (was 6: you hit your head) */
    for (int k = 0; k < 4; k++) {
        f32 x = (k & 1) ? 4.0f : -4.0f, z = (k & 2) ? 4.0f : -4.0f;
        turned_at(mb, v3(x, by - 0.5f, z), 6, 0.62f, 0.5f, H + R + 0.5f, 0x5E4A32, 0);
        cbox(v3(x - 0.5f, by, z - 0.5f), v3(x + 0.5f, by + H, z + 0.5f));
    }
    for (int e = -1; e <= 1; e += 2) /* crossed braces on all sides but the ladder's */
        for (int k = 0; k < 2; k++) {
            f32 y0 = by + 2.0f + k * 7.6f, y1 = y0 + 7.0f;
            beam(mb, v3(e * 4.0f, y0, -4), v3(e * 4.0f, y1, 4), 0.22f, 0x7E6444), beam(mb, v3(e * 4.0f, y1, -4), v3(e * 4.0f, y0, 4), 0.22f, 0x7E6444);
            if (e > 0) beam(mb, v3(-4, y0, 4), v3(4, y1, 4), 0.22f, 0x7E6444), beam(mb, v3(4, y0, 4), v3(-4, y1, 4), 0.22f, 0x7E6444);
        }
    art_box(mb, ART_FENCE, v3(-5.5f, by + H - 0.5f, -5.5f), v3(5.5f, by + H, 5.5f), 0xE8D4B0, 5.0f);
    cquad(v3(-5.5f, by + H, -5.5f), v3(-5.5f, by + H, 5.5f), v3(5.5f, by + H, 5.5f), v3(5.5f, by + H, -5.5f), S_ROAD);
    /* parapet on three sides (the ladder comes up on the fourth) */
    art_box(mb, ART_FENCE, v3(-5.5f, by + H, 5.0f), v3(5.5f, by + H + 1.4f, 5.5f), 0xCDB890, 3.0f), art_box(mb, ART_FENCE, v3(-5.5f, by + H, -5.5f), v3(-5.0f, by + H + 1.4f, 5.5f), 0xCDB890, 3.0f), art_box(mb, ART_FENCE, v3(5.0f, by + H, -5.5f), v3(5.5f, by + H + 1.4f, 5.5f), 0xCDB890, 3.0f);
    hip_roof(mb, ART_FENCE, 0, 0, 7.2f, 7.2f, by + H + R - 0.6f, by + H + R + 1.6f, 0xB89C74); /* roof */
    cbox(v3(-6.5f, by + H + R, -6.5f), v3(6.5f, by + H + R + 0.8f, 6.5f)); /* (22-12: stood on) */
    pirate_flag(mb, 0, 0, by + H + R + 0.8f, 1.0f);
    frame_ladder(mb, 0, -6.2f, by, by + H, 0, -1);
    if (g_cxf && g_w->npu_spot < 32) { /* the lone one by the beach near the paint shop: speed up top (slow time is only the clockmaker's) */
        Vec3 p = m4_point(g_cxf, v3(0, by + H + 0.6f, 0));
        if (fabsf(p.x + 1473.0f) < 12.0f && fabsf(p.z + 426.0f) < 12.0f) g_w->pu_type[g_w->npu_spot] = 2, g_w->pu_spot[g_w->npu_spot++] = p; /* (PU_SPEED) */
    }
}

/* fish market: three stalls under sail-cloth awnings, fish on ice, barrels, a fishmonger */
static void fish_market(MeshBuilder *mb) {
    f32 by = g_by;
    for (int st = 0; st < 3; st++) {
        f32 sx = -14 + st * 14;
        art_box(mb, ART_FENCE, v3(sx - 5, by, -3), v3(sx + 5, by + 3, 3), 0xE8D4B0, 4.0f);
        mb_box(mb, v3(sx - 5.1f, by + 2.9f, -3.1f), v3(sx + 5.1f, by + 3.3f, 3.1f), 0x7E6444);
        for (int k = 0; k < 2; k++) { /* crushed ice, heaped */
            f32 xa = sx - 4.8f + 4.8f * k, xb = xa + 4.8f;
            Vec3 i0[4] = {v3(xa, by + 3.6f, 0), v3(xa, by + 3.3f, 2.9f), v3(xb, by + 3.3f, 2.9f), v3(xb, by + 3.6f, 0)};
            Vec3 i1[4] = {v3(xa, by + 3.3f, -2.9f), v3(xa, by + 3.6f, 0), v3(xb, by + 3.6f, 0), v3(xb, by + 3.3f, -2.9f)};
            pic_quad(mb, PIC_ICE, i0, 0, 0.5f, 1, 1, 0xFFFFFF, 1.0f, 0), pic_quad(mb, PIC_ICE, i1, 0, 0, 1, 0.5f, 0xFFFFFF, 1.0f, 0);
        }
        for (int k = 0; k < 8; k++) { /* fish on it, two rows, every third one a snapper */
            f32 x = sx - 3.9f + k * 1.12f, z = -1.4f + (k & 1) * 2.8f, y = by + 3.52f, t = 0.12f * (f32)((k * 5) % 5 - 2);
            pic_puff(mb, k % 3 == 1 ? PIC_RED_FISH : PIC_SILVER_FISH, v3(x, y, z), v3(1.35f * t, 0, 1.35f), v3(0.62f, 0, -0.62f * t), 0.3f, 1, 0xFFFFFF);
        }
        for (int k = 0; k < 4; k++) turned_at(mb, v3(sx + (k & 1 ? 5.1f : -5.1f), by, k & 2 ? 3.4f : -3.2f), 6, 0.3f, 0.24f, k & 2 ? 6.5f : 7.5f, 0x5E4A32, 0);
        const u32 cloth_c[2] = {st & 1 ? 0xA8261C : 0x24508C, 0xE4E0D2};
        awning(mb, v3(sx - 5.6f, by + 7.5f, -3.8f), v3(11.2f, 0, 0), v3(0, -1.1f, 8.2f), 7, cloth_c, 2);
        cbox(v3(sx - 5, by, -3), v3(sx + 5, by + 3, 3));
    }
    for (int k = 0; k < 4; k++) barrel_at(mb, v3(-19 + k * 2.6f, by, 7.0f + (k & 1) * 0.6f), 1.0f); /* barrels of herring */
    mb_plain_kind(PLAIN_CLOTH); /* a heap of nets */
    sh_ball(mb, v3(16.2f, by, 8.0f), 2.3f, 1.3f, 9, 0x4A6656), sh_ball(mb, v3(18.4f, by, 7.4f), 1.7f, 0.9f, 8, 0x5A5E4A);
    mb_plain_kind(-1);
    add_post(v3(0, by + 0.2f, 5), 0, -1, POST_VENDOR, 1, 0);
    add_post(v3(-14, by + 0.2f, -5), 0, 1, POST_CUSTOMER, 1, 0);
}

/* a little white chapel with a bell tower, a red roof and a cross-less weather vane (it's a pirate island) */
static void chapel(MeshBuilder *mb) {
    f32 by = g_by;
    g_front = FRONT_SHOP;
    colonial(mb, v3(0, 0, 0), -8, -14, 8, 10, 1, 0xE8E6DC, 0);
    g_front = FRONT_PORCH;
    solid(mb, v3(0, 0, 0), art_tex(ART_SURF_PLASTER), v3(-5, by, -20), v3(5, by + 26, -14), 0xE8E2D0, 12.0f);
    mb_texture(mb, 0);
    house_quoins(mb, -5, -20, 5, -14, by, by + 25.4f, 0x9C988C);
    for (int k = 0; k < 2; k++) face_box(mb, 15, v3(-5.4f, by + (k ? 25.2f : 15.6f), -20.4f), v3(5.4f, by + (k ? 26.0f : 16.3f), -13.6f), 0xE4E0D2);
    house_frame(mb, ART_HOUSEWIN, -1.6f, 1.6f, by + 10.2f, by + 14.2f, -20, -1); /* the tower */
    mb_box(mb, v3(-2.2f, by + 18, -20.2f), v3(2.2f, by + 23, -19.8f), 0x1b1b1b);              /* belfry opening */
    for (int k = 0; k < 4; k++) beam(mb, v3(-2.4f, by + 18.6f + k * 1.2f, -20.35f), v3(2.4f, by + 18.6f + k * 1.2f, -20.35f), 0.22f, 0x7E6444);
    turned_at(mb, v3(0, by + 19.4f, -20.6f), 8, 1.1f, 0.5f, 1.7f, 0xB88A2C, 1);
    face_box(mb, 23, v3(-2.9f, by + 17.4f, -20.5f), v3(-2.2f, by + 23, -20), 0xE4E0D2), face_box(mb, 23, v3(2.2f, by + 17.4f, -20.5f), v3(2.9f, by + 23, -20), 0xE4E0D2), face_box(mb, 23, v3(-3.2f, by + 23, -20.7f), v3(3.2f, by + 23.8f, -20), 0xE4E0D2);                  /* the bell */
    house_door(mb, 0, by, -20.0f);                 /* door */
    for (int k = 0; k < 4; k++) { /* pointed roof as shrinking slabs */
        f32 r = 5.6f - k * 1.3f;
        cbox(v3(-r, by + 26 + k * 2.0f, -17 - r), v3(r, by + 28 + k * 2.0f, -17 + r)); /* (22-12: stood on) */
    }
    hip_roof(mb, ART_ROOF, 0, -17, 6.2f, 4.6f, by + 25.8f, by + 36.0f, 0x9C3A28);
    mb_box(mb, v3(-0.15f, by + 34, -17.15f), v3(0.15f, by + 38, -16.85f), 0x1b1b1b);           /* vane */
    mb_box(mb, v3(-0.1f, by + 37, -17.1f), v3(1.6f, by + 37.6f, -16.9f), 0x1b1b1b);
    for (int k = 0; k < 2; k++) { /* benches outside, someone resting: in front of the tower, one each side of the door, facing out
                                   * (round 55f: they stood along the sides, half under the walls) */
        f32 bx = k ? 6.0f : -6.0f;
        mb_box(mb, v3(bx - 2.8f, by, -26.6f), v3(bx + 2.8f, by + 1.9f, -25.4f), 0x6a4a28);
        add_post(v3(bx, by + 1.8f, -26.0f), 0, -1.0f, POST_SEAT, 1, 0);
    }
}

/* the Octan petrol station: an asphalt forecourt out to the road (following the ground), a tall pole with the
 * OCTAN sign, two pumps and a little shop with OCTAN over the door. The Octan man (POST_OCTAN) turns Redbeard's
 * car into a helicopter - and back again. */
static f32 site_ground(f32 lx, f32 lz) { /* the terrain under a point of the building being made (its local frame) */
    const Mat4 *m = g_cxf;
    f32 wx = m->m[12] + m->m[0] * lx + m->m[8] * lz, wz = m->m[14] + m->m[2] * lx + m->m[10] * lz;
    return isl_h(wx - g_ic.x, wz - g_ic.z);
}
/* 17-12 ("you can't get into the gun shop or the toilet without jumping"): a stone ramp from the plinth's edge (z = ze,
 * the door side at -z) down to the ground in front, hw wide each side (like the tailor's) */
static void door_ramp(MeshBuilder *mb, f32 by, f32 ze, f32 hw) {
    f32 z0 = ze, z1 = ze - 6.5f, y0 = by + 0.12f, y1 = MIN(site_ground(0, z1), MIN(site_ground(-hw, z1), site_ground(hw, z1))) - 0.05f;
    if (y0 - y1 <= 0.1f) return;
    if (y0 - y1 > 2.6f) z1 = ze - (y0 - y1) * 2.5f; /* (steep slope: a longer ramp) */
    Vec3 q[4] = {v3(-hw, y1, z1), v3(-hw, y0, z0), v3(hw, y0, z0), v3(hw, y1, z1)};
    f32 uv[8] = {0, 0, 0, 1.2f, 2, 1.2f, 2, 0};
    u32 c[4] = {0xa8a49a, 0xa8a49a, 0xa8a49a, 0xa8a49a};
    mb_texture(mb, t_stone);
    mb_quad4(mb, q, uv, c);
    mb_texture(mb, 0);
    mb_quad(mb, v3(-hw, y1 - 0.8f, z0), v3(-hw, y0, z0), v3(-hw, y1, z1), v3(-hw, y1 - 0.8f, z1), 0x8a867c, 0.7f);
    mb_quad(mb, v3(hw, y1 - 0.8f, z1), v3(hw, y1, z1), v3(hw, y0, z0), v3(hw, y1 - 0.8f, z0), 0x8a867c, 0.8f);
    cquad(q[0], q[1], q[2], q[3], S_ROAD);
    if (plat_getenv("BRW_SITES")) LOG("door ramp: %.2f high over %.1f", y0 - y1, z0 - z1);
}
/* people from the street come shopping here (World.custom): the door in the front wall at z = zd, the goods at (x, z), who serves at (tx, tz) */
static void customers(int kind, f32 zd, f32 x, f32 z, f32 tx, f32 tz) {
    if (!g_cxf || g_w->ncustom >= MAX_CUSTOM) return;
    __typeof__(g_w->custom[0]) *c = &g_w->custom[g_w->ncustom++];
    c->kind = (u8)kind;
    c->front = m4_point(g_cxf, v3(0, g_by, zd - 9.0f)), c->door = m4_point(g_cxf, v3(0, g_by, zd + 2.5f));
    c->in = m4_point(g_cxf, v3(x, g_by, z)), c->till = m4_point(g_cxf, v3(tx, g_by, tz));
    if (plat_getenv("BRW_SITES")) LOG("customers: kind %d at %.0f %.0f, in front %.0f %.0f", kind, c->in.x, c->in.z, c->front.x, c->front.z);
}
static void octan_sign(MeshBuilder *mb, f32 cx, f32 y, f32 z, f32 w, f32 h, f32 d) { /* both faces: red board, white letters */
    mb_box(mb, v3(cx - w, y, z - d), v3(cx + w, y + h, z + d), 0xA8261C);
    mb_box(mb, v3(cx - w, y - 0.5f, z - d - 0.05f), v3(cx + w, y, z + d + 0.05f), 0x2C6238); /* green stripe under it */
    f32 px = h / 7.0f;
    sign_letters(mb, "OCTAN", cx, y + px, z - d, px, 0xE8E6DC);
    sign_text(mb, SF_SLAB, "OCTAN", v3(cx, y + h * 0.5f, z + d + 0.05f), v3(1, 0, 0), v3(0, 1, 0), h * 0.62f, 2 * w - 1.0f, 0xE8E6DC);
    for (int k = 0; k < 2; k++) mb_box(mb, v3(cx - w - 0.2f, y + (k ? h : -0.7f), z - d - 0.1f), v3(cx + w + 0.2f, y + (k ? h + 0.25f : -0.5f), z + d + 0.1f), 0xE8E6DC);
}
static void octan_station(MeshBuilder *mb, f32 r) {
    f32 by = g_by;
    { /* the forecourt: from the back of the lot out over the gap to the road (it slips under the road's own surface) */
        const int NX = 10, NZ = 9;
        f32 z0 = -(r + 13.0f), z1 = r;
        for (int i = 0; i < NX; i++)
            for (int j = 0; j < NZ; j++) {
                f32 xa = -r + 2 * r * i / NX, xb = -r + 2 * r * (i + 1) / NX;
                f32 za = z0 + (z1 - z0) * j / NZ, zb = z0 + (z1 - z0) * (j + 1) / NZ;
                f32 h[4] = {site_ground(xa, za), site_ground(xa, zb), site_ground(xb, zb), site_ground(xb, za)};
                for (int k = 0; k < 4; k++) h[k] += fabsf(h[k] - by) > 0.3f ? 0.4f : 0.12f; /* (on the slope: clear of the grass) */
                mb_quad(mb, v3(xa, h[0], za), v3(xa, h[1], zb), v3(xb, h[2], zb), v3(xb, h[3], za),
                        ((i + j) & 1) ? 0x505054 : 0x4a4a4e, 1.0f);
            }
        for (int k = 0; k < 4; k++) /* white parking lines by the shop */
            mb_box(mb, v3(-r + 4 + k * 7.0f, by + 0.13f, 2.0f), v3(-r + 4.4f + k * 7.0f, by + 0.16f, 9.0f), 0xE8E6DC);
    }
    /* the shop at the back: white, a red band, big windows, OCTAN over the door */
    f32 sx0 = -14, sx1 = 14, sz0 = 10, sz1 = r - 1, H = 9;
    solid(mb, v3(0, 0, 0), 0, v3(sx0, by, sz0), v3(sx1, by + H, sz1), 0xE8E6DC, 8.0f);
    mb_box(mb, v3(sx0 - 0.1f, by + H - 1.4f, sz0 - 0.1f), v3(sx1 + 0.1f, by + H, sz1 + 0.1f), 0xA8261C); /* red band */
    mb_box(mb, v3(sx0 - 1.0f, by + H, sz0 - 1.0f), v3(sx1 + 1.0f, by + H + 0.6f, sz1 + 1.0f), 0x2C6238);  /* flat roof edge */
    wall_pic(mb, ART_GLASS, -2.2f, 2.2f, by, by + 6.5f, sz0 - 0.1f, -1, 0xffffff, 1.0f);
    for (int k = -1; k <= 1; k++) mb_box(mb, v3(k * 2.3f - 0.2f, by, sz0 - 0.4f), v3(k * 2.3f + 0.2f, by + 6.7f, sz0), 0xE8E6DC);
    for (int k = -1; k <= 1; k += 2) front_window(mb, k > 0 ? 3.9f : -12.2f, k > 0 ? 12.2f : -3.9f, by + 2.4f, by + 6.5f, sz0, 0xE8E6DC, 0x2C6238);
    octan_sign(mb, 0, by + H + 0.6f, sz0 + 1.0f, 9.0f, 4.0f, 0.4f);
    /* two pumps on an island, under a little canopy */
    mb_box(mb, v3(-9, by, -7), v3(9, by + 0.5f, -3), 0x9a9a9a);
    for (int k = -1; k <= 1; k += 2) {
        f32 px = k * 5.0f;
        mb_box(mb, v3(px - 1.2f, by + 0.5f, -6.0f), v3(px + 1.2f, by + 5.0f, -4.0f), 0xE8E6DC);
        mb_box(mb, v3(px - 1.35f, by + 0.5f, -6.15f), v3(px + 1.35f, by + 1.1f, -3.85f), 0x3A3C3E);
        turned_at(mb, v3(px, by + 5.0f, -5.0f), 8, 0.35f, 0.35f, 0.4f, 0x3A3C3E, 0), turned_at(mb, v3(px, by + 5.4f, -5.0f), 8, 0.55f, 0.95f, 0.6f, 0xE8E6DC, 0), turned_at(mb, v3(px, by + 6.0f, -5.0f), 8, 0.95f, 0.45f, 0.7f, 0xE8E6DC, 1);
        beam(mb, v3(px + 1.6f, by + 3.4f, -5.2f), v3(px + 2.1f, by + 1.6f, -5.2f), 0.12f, 0x1B1B1B), beam(mb, v3(px + 2.1f, by + 1.6f, -5.2f), v3(px + 1.3f, by + 1.2f, -5.2f), 0.12f, 0x1B1B1B);
        mb_box(mb, v3(px - 1.25f, by + 3.6f, -6.05f), v3(px + 1.25f, by + 4.6f, -3.95f), 0xA8261C);
        mb_box(mb, v3(px - 0.8f, by + 2.4f, -6.1f), v3(px + 0.8f, by + 3.3f, -6.0f), 0x1b1b1b); /* display */
        mb_box(mb, v3(px + 1.2f, by + 2.0f, -5.4f), v3(px + 1.6f, by + 3.6f, -5.0f), 0x1b1b1b); /* hose */
        cbox(v3(px - 1.2f, by, -6.0f), v3(px + 1.2f, by + 5.0f, -4.0f));
    }
    for (int k = -1; k <= 1; k += 2) turned_at(mb, v3(k * 9.0f, by, -5.0f), 8, 0.4f, 0.4f, 10.0f, 0xC8C8C4, 0), turned_at(mb, v3(k * 9.0f, by, -5.0f), 8, 0.7f, 0.7f, 1.2f, 0xD9A52B, 1); /* canopy legs */
    mb_box(mb, v3(-11, by + 10.0f, -9), v3(11, by + 11.0f, -1), 0xE8E6DC);
    mb_box(mb, v3(-11.05f, by + 10.2f, -9.05f), v3(11.05f, by + 10.8f, -0.95f), 0xA8261C);
    cbox(v3(-11, by + 10.0f, -9), v3(11, by + 11.0f, -1));
    /* the tall pole with the sign, at the front corner by the road */
    f32 ox = r - 4, oz = -(r + 4), oy = site_ground(ox, oz);
    for (int k = -1; k <= 1; k += 2) turned_at(mb, v3(ox + k * 3.0f, oy - 1.0f, oz), 8, 0.5f, 0.4f, 23.0f, 0x8C8E8C, 0);
    beam(mb, v3(ox - 3, oy + 12, oz), v3(ox + 3, oy + 12, oz), 0.25f, 0x8C8E8C);
    octan_sign(mb, ox, oy + 22.0f, oz, 6.5f, 4.6f, 0.5f);
    cbox(v3(ox - 0.6f, oy - 1.0f, oz - 0.6f), v3(ox + 0.6f, oy + 22.0f, oz + 0.6f));
    add_post(v3(4.0f, by + 0.2f, 6.0f), 0, -1, POST_OCTAN, 1, 0); /* the Octan man, in front of his shop */
}

/* The paint shop (kind 24): a roomy open garage - no door - to drive into, walls striped in the six colours, paint pots
 * on shelves, MALER over the opening; the painter (POST_PAINTER) stands by the opening and paints the car standing
 * inside for a few coins. The opening faces -z (the road). */
static f32 g_art_lx = 1e9f, g_art_lz = 1e9f; /* the town house at ~(-1538, 258): where one draws the car's pattern oneself (set by worldgen) */
static void paint_shop(MeshBuilder *mb, f32 r, int own) {
    f32 by = g_by, W = 13.0f, D = 12.0f, H = 9.0f; /* inside: 26 wide, 24 deep */
    { /* concrete floor out to the road (following the ground like the Octan forecourt) */
        const int NX = 8, NZ = 8;
        f32 z0 = -(r + (own ? 14.5f : 10.0f)), z1 = D + 1.0f;
        for (int i = 0; i < NX; i++)
            for (int j = 0; j < NZ; j++) {
                f32 xa = -W - 1 + 2 * (W + 1) * i / NX, xb = -W - 1 + 2 * (W + 1) * (i + 1) / NX;
                f32 za = z0 + (z1 - z0) * j / NZ, zb = z0 + (z1 - z0) * (j + 1) / NZ;
                f32 h[4] = {site_ground(xa, za), site_ground(xa, zb), site_ground(xb, zb), site_ground(xb, za)};
                const f32 px[4] = {xa, xa, xb, xb}, pz[4] = {za, zb, zb, za};
                if (own) { /* (bumpy ground here: the highest round each corner, or the grass comes through) */
                    for (int k = 0; k < 4; k++)
                        for (int s = 0; s < 9; s++) h[k] = MAX(h[k], site_ground(px[k] + (s % 3 - 1) * 2.4f, pz[k] + (s / 3 - 1) * 2.4f));
                }
                for (int k = 0; k < 4; k++) h[k] += own && pz[k] < -D + 1.0f ? 0.25f : fabsf(h[k] - by) > 0.3f ? 0.4f : 0.12f;
                mb_quad(mb, v3(xa, h[0], za), v3(xa, h[1], zb), v3(xb, h[2], zb), v3(xb, h[3], za), ((i + j) & 1) ? 0x8a8a86 : 0x828280, 1.0f);
            }
    }
    /* three walls and a flat roof (the front stays open) */
    solid(mb, v3(0, 0, 0), 0, v3(-W - 1, by, D), v3(W + 1, by + H, D + 1), 0xE8E6DC, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(-W - 1, by, -D), v3(-W, by + H, D), 0xE8E6DC, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(W, by, -D), v3(W + 1, by + H, D), 0xE8E6DC, 8.0f);
    mb_box(mb, v3(-W - 1.5f, by + H, -D - 0.5f), v3(W + 1.5f, by + H + 0.8f, D + 1.5f), 0x3a3c40);
    cbox(v3(-W - 1.5f, by + H, -D - 0.5f), v3(W + 1.5f, by + H + 0.8f, D + 1.5f));
    if (!own) roof_cage(v3(0, by + H + 0.8f, 2.0f)); /* 20-12: a cage on the roof */
    gate_frame(mb, W, -D, by, H, 0xE4E0D2, 0x24508C);
    for (int sd = 0; sd < 2 && !own; sd++) for (int k = -1; k <= 1; k += 2) house_side_window(mb, ART_WIN3, sd ? W + 1 : -W - 1, sd, by + 2.8f, by + 6.4f, k * 6.0f);
    static const u32 col[6] = {0x2C6238, 0xA8261C, 0x24508C, 0xD9A52B, 0x262626, 0xf0f0f0};
    for (int k = 0; k < 6; k++) { /* the six colours as broad stripes along the walls (inside) and across the front */
        f32 y = by + 1.5f + k * 0.9f;
        mb_box(mb, v3(-W + 0.01f, y, -D + 1), v3(-W + 0.08f, y + 0.8f, D - 1), col[k]);
        mb_box(mb, v3(W - 0.08f, y, -D + 1), v3(W - 0.01f, y + 0.8f, D - 1), col[k]);
        f32 x = -W - 1 + 2 * (W + 1) * k / 6.0f;
        mb_box(mb, v3(x, by + H - 1.6f, -D - 0.6f), v3(x + 2 * (W + 1) / 6.0f, by + H - 0.2f, -D - 0.4f), col[k]);
    }
    static const u32 pot[12] = {0x2C6238, 0xA8261C, 0x24508C, 0xD9A52B, 0xff78b8, 0xff7a14, 0x8a38d0, 0x14bcb4, 0x9ade1c, 0x74c8ff, 0x7c4822, 0xf0f0f0};
    for (int k = 0; k < 12; k++) { /* paint pots on a shelf at the back */
        f32 x = -10.0f + k * 1.8f;
        turned_at(mb, v3(x + 0.5f, by + 2.5f, D - 1.1f), 8, 0.6f, 0.6f, 1.2f, 0xA8ACB0, 0), turned_at(mb, v3(x + 0.5f, by + 2.8f, D - 1.1f), 8, 0.63f, 0.63f, 0.6f, pot[k], 0), turned_at(mb, v3(x + 0.5f, by + 3.65f, D - 1.1f), 8, 0.5f, 0.5f, 0.03f, pot[k], 1);
    }
    mb_box(mb, v3(-11.0f, by + 2.3f, D - 1.8f), v3(11.0f, by + 2.5f, D - 0.4f), 0x6a3a18);
    if (own) { /* a big picture over the opening (a car full of stars, a brush), two at its sides, patterns on the walls */
        mb_box(mb, v3(-7.4f, by + H + 0.8f, -D - 0.2f), v3(7.4f, by + H + 8.4f, -D + 0.3f), 0x1c2a44);
        art_decal(mb, ART_CARPAINT, v3(0, by + H + 4.6f, -D - 0.24f), v3(-1, 0, 0), 14.4f, 7.2f);
        art_decal(mb, ART_CARPAINT, v3(0, by + 6.4f, D - 0.06f), v3(-1, 0, 0), 9.0f, 4.5f);
        static const char *k_pat[3] = {"0110011011111111011111100011110000011000", "0010000101000010111110001110001101100100", "1010101001010101101010100101010110101010"};
        for (int sd = -1; sd <= 1; sd += 2)
            for (int k = 0; k < 3; k++) { /* 8 x 5 cells: a heart, a zigzag, checks */
                f32 z0 = -D + 2.5f + k * 6.8f, x = sd * (W + 1.0f);
                mb_box(mb, v3(MIN(x, x + sd * 0.12f), by + 2.0f, z0 - 0.4f), v3(MAX(x, x + sd * 0.12f), by + 6.2f, z0 + 6.0f), 0xE8E6DC);
                for (int c = 0; c < 40; c++)
                    if (k_pat[k][c] == '1') {
                        f32 z = z0 + (c & 7) * 0.7f, y = by + 5.1f - (f32)(c >> 3) * 0.7f;
                        mb_box(mb, v3(MIN(x, x + sd * 0.2f), y, z), v3(MAX(x, x + sd * 0.2f), y + 0.7f, z + 0.7f), k == 0 ? 0xA8261C : k == 1 ? 0x24508C : 0x8a38d0);
                    }
            }
    } else { /* MALER on a white board over the opening */
        mb_box(mb, v3(-7.0f, by + H + 0.8f, -D - 0.2f), v3(7.0f, by + H + 4.0f, -D + 0.3f), 0xE8E6DC);
        sign_letters(mb, "PAINTER", 0, by + H + 1.3f, -D - 0.25f, 0.5f, 0xA8261C);
    }
    add_post(v3(W - 3.0f, by + 0.2f, -D - 3.0f), 0, -1, own ? POST_ARTPAINTER : POST_PAINTER, 1, 0); /* the painter by the opening */
    if (own) g_w->art_c = g_cxf ? m4_point(g_cxf, v3(0, by, 0)) : v3(0, by, 0);
    else g_w->paint_c = g_cxf ? m4_point(g_cxf, v3(0, by, 0)) : v3(0, by, 0);
}

/* 16-12: the number plate shop - the town house at ~(-2173, 26) by the harbour made a garage like the painter's
 * (open at the front, -z): drive in, get out and talk to the Octan man by the opening; X: a new plate (game/plate.c). White
 * walls with a red band, a rack of blank plates at the back, a big plate over the opening saying NUMMERPLADER, OCTAN on the
 * roof. The same 3 rnd() as the house. */
static f32 g_plate_lx = 1e9f, g_plate_lz = 1e9f; /* the site (local), set by worldgen */
/* 16-12: the town house at ~(-1959, -124) is a public toilet you walk into: tiles, a sink with a mirror, a toilet in
 * a stall, a urinal on the back wall (toilet.c plays what Redbeard does there). Door at -z (the street), like the burger bar. */
static f32 g_wc_lx = 1e9f, g_wc_lz = 1e9f, g_wc2_lx = 1e9f, g_wc2_lz = 1e9f; /* (2: the house beside Radio Bricks) */
#define WC_NOW g_w->wc[MIN(g_w->nwc, 1)] /* the one being built */
static void wc_set(int k, Vec3 at, Vec3 dir) { /* (local -> world) */
    WC_NOW.at[k] = m4_point(g_cxf, at);
    Vec3 d = m4_point(g_cxf, v3_add(at, dir));
    WC_NOW.dir[k] = v3_norm(v3_sub(d, WC_NOW.at[k]));
}
/* 19-12 (3): the mirror over the sink - much bigger, and a real one: a hole in the left wall (x = -X .. -X + T) behind which
 * the game draws the room again, reflected, and Redbeard's reflection (toilet.c). The sizes are shared with the game: world.h wc_*. */
#define WC_X 14.0f
#define WC_Z 10.0f
#define WC_H 12.0f
#define WC_T 0.8f
#define WC_MZ 4.4f  /* the mirror's half width (along the wall) */
#define WC_MY0 4.3f /* its bottom and top over the floor */
#define WC_MY1 10.6f
static const u32 WC_WALL = 0xd8e6ee, WC_WHITE = 0xE8E6DC, WC_CHROME = 0xb8c0c8;
static void wc_left_wall(MeshBuilder *mb, f32 by, f32 yb, int hole) { /* the left wall round the hole (from yb up), its tiles, the mirror's
    * chrome frame. hole 0 (the building itself): whole - seen from outside a wall (19-12: it was a window into the toilet),
    * inside a plain mirror glass; the game's mirror pass draws the room over it and then this wall WITH the hole */
    const f32 X = WC_X, Z = WC_Z, H = WC_H, T = WC_T, MZ = WC_MZ, y0 = by + WC_MY0, y1 = by + WC_MY1, sx = -X + T;
    if (!hole) {
        tbox(mb, t_house, v3(-X, yb, -Z), v3(sx, by + H, Z), WC_WALL, H);
        mb_texture(mb, 0);
        art_box(mb, ART_TILES, v3(sx, by + 0.12f, -Z + T), v3(sx + 0.08f, by + 5.0f, Z - T), 0xa8cce8, 5.0f);
        mb_quad(mb, v3(sx + 0.05f, y0, MZ), v3(sx + 0.05f, y1, MZ), v3(sx + 0.05f, y1, -MZ), v3(sx + 0.05f, y0, -MZ), 0xc8dce8, 1.0f); /* (the glass) */
    } else {
    tbox(mb, t_house, v3(-X, yb, -Z), v3(sx, by + H, -MZ), WC_WALL, H);
    tbox(mb, t_house, v3(-X, yb, MZ), v3(sx, by + H, Z), WC_WALL, H);
    tbox(mb, t_house, v3(-X, yb, -MZ), v3(sx, y0, MZ), WC_WALL, H);
    tbox(mb, t_house, v3(-X, y1, -MZ), v3(sx, by + H, MZ), WC_WALL, H);
    mb_texture(mb, 0);
    art_box(mb, ART_TILES, v3(sx, by + 0.12f, -Z + T), v3(sx + 0.08f, by + 5.0f, -MZ), 0xa8cce8, 5.0f);
    art_box(mb, ART_TILES, v3(sx, by + 0.12f, MZ), v3(sx + 0.08f, by + 5.0f, Z - T), 0xa8cce8, 5.0f);
    art_box(mb, ART_TILES, v3(sx, by + 0.12f, -MZ), v3(sx + 0.08f, y0, MZ), 0xa8cce8, 5.0f);
    }
    const f32 F = 0.35f;
    mb_box(mb, v3(sx, y0 - F, -MZ - F), v3(sx + 0.16f, y0, MZ + F), WC_CHROME);
    mb_box(mb, v3(sx, y1, -MZ - F), v3(sx + 0.16f, y1 + F, MZ + F), WC_CHROME);
    mb_box(mb, v3(sx, y0, -MZ - F), v3(sx + 0.16f, y1, -MZ), WC_CHROME);
    mb_box(mb, v3(sx, y0, MZ), v3(sx + 0.16f, y1, MZ + F), WC_CHROME);
}
static void wc_sink(MeshBuilder *mb, f32 by) { /* a white basin on a foot, a chrome tap, a soap pump */
    const f32 sx = -WC_X + WC_T;
    mb_box(mb, v3(sx, by + 2.5f, -1.4f), v3(sx + 2.0f, by + 3.1f, 1.4f), WC_WHITE);
    mb_box(mb, v3(sx + 0.3f, by + 3.0f, -1.0f), v3(sx + 1.7f, by + 3.12f, 1.0f), 0x9ab8cc); /* (the bowl's inside) */
    mb_box(mb, v3(sx + 0.4f, by, -0.4f), v3(sx + 1.2f, by + 2.5f, 0.4f), WC_WHITE);
    mb_box(mb, v3(sx, by + 3.1f, -0.15f), v3(sx + 0.3f, by + 4.0f, 0.15f), WC_CHROME);
    mb_box(mb, v3(sx, by + 3.75f, -0.15f), v3(sx + 1.0f, by + 4.0f, 0.15f), WC_CHROME);
    mb_box(mb, v3(sx + 0.8f, by + 3.55f, -0.12f), v3(sx + 1.0f, by + 3.75f, 0.12f), WC_CHROME);
    mb_box(mb, v3(sx, by + 3.1f, 1.0f), v3(sx + 0.5f, by + 3.9f, 1.4f), 0x40a0d0);
}
/* the inside (copy: the mirrored room's version - no left wall (that is where the mirror is), its other walls closed, nothing for
 * the game: no collision, no spots) */
static void wc_inside(MeshBuilder *mb, f32 by, int copy) {
    const f32 X = WC_X, Z = WC_Z, H = WC_H, T = WC_T, sx = -X + T;
    const u32 WHITE = WC_WHITE, CHROME = WC_CHROME;
    if (copy) { /* (the walls, inside: closed - the street does not show in the mirror) */
        tbox(mb, t_house, v3(-X, by, -Z), v3(X, by + H, -Z + T), WC_WALL, H);
        tbox(mb, t_house, v3(-X, by, Z - T), v3(X, by + H, Z), WC_WALL, H);
        tbox(mb, t_house, v3(X - T, by, -Z), v3(X, by + H, Z), WC_WALL, H);
        mb_texture(mb, 0);
    }
    /* blue and white floor tiles, the walls tiled light blue up to 5, a light ceiling, lamps */
    art_box(mb, ART_TILES, v3(-X + T, by + 0.02f, -Z + T), v3(X - T, by + 0.16f, Z - T), 0x9cc0e4, 6.0f); /* (19-12: real tiles, was 54 boxes) */
    art_box(mb, ART_TILES, v3(-X + T, by + 0.12f, Z - T - 0.08f), v3(X - T, by + 5.0f, Z - T), 0xa8cce8, 5.0f); /* (the back wall's tiles) */
    art_box(mb, ART_TILES, v3(X - T - 0.08f, by + 0.12f, -Z + T), v3(X - T, by + 5.0f, Z - T), 0xa8cce8, 5.0f);
    if (copy) art_box(mb, ART_TILES, v3(-X + T, by + 0.12f, -Z + T), v3(X - T, by + 5.0f, -Z + T + 0.08f), 0xa8cce8, 5.0f);
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, Z), v3(-X, by + H - 0.05f, Z), 0xF4F0E0, 0.7f);
    for (int k = 0; k < 2; k++) mb_box(mb, v3(-7.0f + k * 14.0f - 1.6f, by + H - 0.4f, -1.0f), v3(-7.0f + k * 14.0f + 1.6f, by + H - 0.05f, 1.0f), 0xfff4d0);
    /* the sink on the left wall (the mirror over it: wc_left_wall) */
    wc_sink(mb, by);
    if (!copy) {
        cbox(v3(sx, by, -1.4f), v3(sx + 2.0f, by + 3.1f, 1.4f));
        wc_set(0, v3(sx + 3.3f, by + 0.2f, 0.0f), v3(-1, 0, 0));
    }
    /* the toilet in a stall at the back right: a white bowl with a seat, a tank on the wall */
    const f32 tx = 8.5f, bz = Z - T;
    mb_box(mb, v3(4.2f, by, 2.6f), v3(4.6f, by + 7.5f, bz), 0x7aa0c0); /* (the stall's side walls; open in front) */
    mb_box(mb, v3(X - T - 0.4f - 0.01f, by, 2.6f), v3(X - T, by + 7.5f, 2.9f), 0x7aa0c0);
    mb_box(mb, v3(tx - 1.3f, by + 2.6f, bz - 1.1f), v3(tx + 1.3f, by + 4.6f, bz), WHITE); /* the tank */
    mb_box(mb, v3(tx + 0.6f, by + 4.6f, bz - 0.8f), v3(tx + 1.0f, by + 4.75f, bz - 0.4f), CHROME);
    mb_box(mb, v3(tx - 0.9f, by, bz - 3.6f), v3(tx + 0.9f, by + 1.55f, bz - 1.0f), WHITE); /* the bowl */
    mb_box(mb, v3(tx - 1.0f, by + 1.55f, bz - 3.7f), v3(tx + 1.0f, by + 1.75f, bz - 0.9f), WHITE); /* the seat ... */
    mb_box(mb, v3(tx - 0.6f, by + 1.74f, bz - 3.3f), v3(tx + 0.6f, by + 1.77f, bz - 1.3f), 0x5a7890); /* (its hole) */
    mb_box(mb, v3(tx - 1.0f, by + 1.75f, bz - 1.0f), v3(tx + 1.0f, by + 3.6f, bz - 0.85f), 0xe8e8e8); /* ... and its lid, up */
    mb_box(mb, v3(X - T - 0.3f, by + 3.6f, 4.0f), v3(X - T, by + 4.4f, 4.8f), 0xE8E6DC); /* (a toilet roll) */
    if (!copy) {
        cbox(v3(4.2f, by, 2.6f), v3(4.6f, by + 7.5f, bz));
        cbox(v3(tx - 1.3f, by, bz - 1.1f), v3(tx + 1.3f, by + 4.6f, bz));
        wc_set(1, v3(tx, by + 1.6f, bz - 2.2f), v3(0, 0, -1)); /* (sitting: the seat; facing out of the stall) */
    }
    /* two urinals on the back wall at the left (the right one is used), a blue cake in each */
    for (int k = 0; k < 2; k++) {
        f32 ux = -4.5f - k * 5.0f;
        mb_box(mb, v3(ux - 1.0f, by + 2.0f, bz - 1.0f), v3(ux + 1.0f, by + 4.8f, bz), WHITE);
        mb_box(mb, v3(ux - 0.7f, by + 2.3f, bz - 1.02f), v3(ux + 0.7f, by + 4.2f, bz - 0.7f), 0xdce6ec);
        mb_box(mb, v3(ux - 0.3f, by + 2.35f, bz - 0.9f), v3(ux + 0.3f, by + 2.5f, bz - 0.5f), 0x3080e0);
        mb_box(mb, v3(ux - 0.12f, by + 4.8f, bz - 0.3f), v3(ux + 0.12f, by + 6.0f, bz), CHROME);
    }
    mb_box(mb, v3(-7.0f - 0.2f, by, bz - 2.2f), v3(-7.0f + 0.2f, by + 5.0f, bz), 0x7aa0c0); /* (a screen between them) */
    if (!copy) {
        wc_set(2, v3(-4.5f, by + 0.2f, bz - 2.6f), v3(0, 0, 1));
        WC_NOW.wall = m4_point(g_cxf, v3(-4.5f, by + 3.6f, bz - 0.02f));
        WC_NOW.xf = *g_cxf, WC_NOW.by = by;
    }
    /* a hand dryer (19-12: moved along, out of the bigger mirror's way), a bin */
    mb_box(mb, v3(sx, by + 4.4f, 5.4f), v3(sx + 0.9f, by + 5.4f, 6.8f), CHROME);
    mb_box(mb, v3(sx + 0.2f, by, -6.4f), v3(sx + 1.4f, by + 1.8f, -5.2f), 0x606870);
}
static void public_toilet(MeshBuilder *mb) {
    const f32 X = WC_X, Z = WC_Z, H = WC_H, T = WC_T, D = 4.0f;
    const u32 WALL = WC_WALL, BLUE = 0x2a6ab8, WHITE = WC_WHITE;
    f32 by = g_by;
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-D, by + H, -Z + T), WALL, H); /* the walls, an open door at -z */
    solid(mb, v3(0, 0, 0), t_house, v3(D, by, -Z), v3(X, by + H, -Z + T), WALL, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-D, by + 8.0f, -Z), v3(D, by + H, -Z + T), WALL, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z - T), v3(X, by + H, Z), WALL, H);
    wc_left_wall(mb, by, by, 0); /* (the left one: round the mirror's hole; collision whole) */
    cbox(v3(-X, by, -Z), v3(-X + T, by + H, Z));
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, -Z), v3(X, by + H, Z), WALL, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X - 0.3f, by + H, -Z - 0.3f), v3(X + 0.3f, by + H + 0.6f, Z + 0.3f), 0x5a6a78, 1.0f); /* the flat roof */
    if (!g_w->nwc) roof_cage(v3(0, by + H + 0.6f, 2.0f)); /* 20-12: a cage on the (first one's) roof */
    front_frame(mb, X, Z, by, H, 0xE4E0D2, 0x24508C);
    front_awning(mb, -D - 0.6f, D + 0.6f, by + 8.2f, -Z, 2.6f, 0x24508C, 0xE4E0D2);
    door_ramp(mb, by, -12.0f, D + 1.0f); /* (17-12: the plinth's edge, 2 in front of the door) */
    /* the sign over the door: the man and the lady on blue (19-12 (3: the old one was dull - a picture now,
     * tools/art/wc_sign.png, on a dark frame) */
    mb_box(mb, v3(-3.75f, by + 8.25f, -Z - 0.3f), v3(3.75f, by + 11.95f, -Z), 0x1c2a44);
    art_decal(mb, ART_WC, v3(0.0f, by + 10.1f, -Z - 0.34f), v3(-1, 0, 0), 7.0f, 3.5f);
    (void)BLUE, (void)WHITE;
    wc_inside(mb, by, 0);
    if (plat_getenv("BRW_SITES")) LOG("public toilet %d: sink %.1f %.1f %.1f, toilet %.1f %.1f %.1f, urinal %.1f %.1f %.1f", g_w->nwc, WC_NOW.at[0].x, WC_NOW.at[0].y, WC_NOW.at[0].z,
                                      WC_NOW.at[1].x, WC_NOW.at[1].y, WC_NOW.at[1].z, WC_NOW.at[2].x, WC_NOW.at[2].y, WC_NOW.at[2].z);
    customers(CUST_WC, -Z, 0.0f, 0.0f, 0.0f, 1.0f);
    if (g_w->ncustom) g_w->custom[g_w->ncustom - 1].wc = (u8)MIN(g_w->nwc, 1);
    if (g_w->nwc < 2) g_w->nwc++;
}
/* after the toilet's own model is done (never two MeshBuilders at once): the mirrored room and the mirror's wall + sink */
static void wc_mirror_models(void) {
    MeshBuilder mb;
    f32 by = g_w->wc[0].by;
    if (!mb_begin(&mb, g_a, 60.0f + fabsf(by))) return;
    wc_inside(&mb, by, 1);
    g_w->wc_room = mb_finish(&mb, "toilet mirror room");
    if (!mb_begin(&mb, g_a, 60.0f + fabsf(by))) return;
    wc_left_wall(&mb, by, by + 0.16f, 1); /* (not under the floor: drawn in front of all, it showed through) */
    wc_sink(&mb, by);
    g_w->wc_front = mb_finish(&mb, "toilet mirror wall");
}
static void plate_shop(MeshBuilder *mb) {
    f32 by = g_by, W = 12.0f, D = 10.0f, H = 9.0f; /* inside: 24 wide, 20 deep */
    { /* concrete floor out to the road (following the ground) */
        const int NX = 8, NZ = 8;
        f32 z0 = -(D + 9.0f), z1 = D + 1.0f;
        for (int i = 0; i < NX; i++)
            for (int j = 0; j < NZ; j++) {
                f32 xa = -W - 1 + 2 * (W + 1) * i / NX, xb = -W - 1 + 2 * (W + 1) * (i + 1) / NX;
                f32 za = z0 + (z1 - z0) * j / NZ, zb = z0 + (z1 - z0) * (j + 1) / NZ;
                f32 h[4] = {site_ground(xa, za), site_ground(xa, zb), site_ground(xb, zb), site_ground(xb, za)};
                for (int k = 0; k < 4; k++) h[k] += fabsf(h[k] - by) > 0.3f ? 0.4f : 0.12f;
                mb_quad(mb, v3(xa, h[0], za), v3(xa, h[1], zb), v3(xb, h[2], zb), v3(xb, h[3], za), ((i + j) & 1) ? 0x8a8a86 : 0x828280, 1.0f);
            }
    }
    /* three walls and a flat roof (the front stays open) */
    solid(mb, v3(0, 0, 0), 0, v3(-W - 1, by, D), v3(W + 1, by + H, D + 1), 0xE8E6DC, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(-W - 1, by, -D), v3(-W, by + H, D), 0xE8E6DC, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(W, by, -D), v3(W + 1, by + H, D), 0xE8E6DC, 8.0f);
    mb_box(mb, v3(-W - 1.5f, by + H, -D - 0.5f), v3(W + 1.5f, by + H + 0.8f, D + 1.5f), 0x3a3c40);
    cbox(v3(-W - 1.5f, by + H, -D - 0.5f), v3(W + 1.5f, by + H + 0.8f, D + 1.5f));
    gate_frame(mb, W, -D, by, H, 0xE8E6DC, 0x2C6238);
    for (int sd = 0; sd < 2; sd++) for (int k = -1; k <= 1; k += 2) house_side_window(mb, ART_WIN3, sd ? W + 1 : -W - 1, sd, by + 1.8f, by + 4.4f, k * 5.0f);
    /* Octan's red band round the outside and a green one under it */
    for (int sd = -1; sd <= 1; sd += 2) {
        mb_box(mb, v3(sd < 0 ? -W - 1.05f : W + 1.0f, by + 6.0f, -D), v3(sd < 0 ? -W - 1.0f : W + 1.05f, by + 7.2f, D + 1.0f), 0xA8261C);
        mb_box(mb, v3(sd < 0 ? -W - 1.05f : W + 1.0f, by + 5.5f, -D), v3(sd < 0 ? -W - 1.0f : W + 1.05f, by + 6.0f, D + 1.0f), 0x2C6238);
    }
    /* the rack of blank plates on the back wall (white with red edges) and a work bench */
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 6; k++) {
            f32 x = -9.0f + k * 3.2f, y = by + 2.8f + r * 1.3f;
            mb_box(mb, v3(x - 1.3f, y - 0.4f, D - 0.12f), v3(x + 1.3f, y + 0.4f, D - 0.02f), 0xA8261C);
            mb_box(mb, v3(x - 1.2f, y - 0.32f, D - 0.16f), v3(x + 1.2f, y + 0.32f, D - 0.1f), 0xE8E6DC);
            mb_box(mb, v3(x - 1.2f, y - 0.32f, D - 0.18f), v3(x - 0.95f, y + 0.32f, D - 0.15f), 0x24508C);
        }
    mb_box(mb, v3(W - 7.0f, by, D - 3.0f), v3(W - 0.2f, by + 1.6f, D - 0.2f), 0x6a6a70);
    cbox(v3(W - 7.0f, by, D - 3.0f), v3(W - 0.2f, by + 1.6f, D - 0.2f));
    { /* a big plate over the opening: white, red edge, blue strip, NUMMERPLADER */
        const f32 PW = 11.5f, y0 = by + H + 0.8f, y1 = by + H + 4.6f, z = -D - 0.3f;
        mb_box(mb, v3(-PW - 0.4f, y0 - 0.3f, z), v3(PW + 0.4f, y1 + 0.3f, z + 0.5f), 0xA8261C);
        mb_box(mb, v3(-PW, y0, z - 0.05f), v3(PW, y1, z + 0.5f), 0xE8E6DC);
        mb_box(mb, v3(PW - 1.6f, y0, z - 0.1f), v3(PW, y1, z + 0.5f), 0x24508C); /* (the blue strip: on the left seen from the road) */
        sign_letters(mb, "PLATES", -0.8f, y0 + 0.75f, z - 0.05f, 0.44f, 0x141414);
    }
    octan_sign(mb, -W + 5.0f, by + H + 5.2f, D - 2.0f, 4.2f, 3.0f, 0.4f); /* OCTAN on the roof */
    add_post(v3(W - 3.0f, by + 0.2f, -D - 3.0f), 0, -1, POST_PLATER, 1, 0); /* the Octan man by the opening */
    g_w->plate_c = g_cxf ? m4_point(g_cxf, v3(0, by, 0)) : v3(0, by, 0);
}

/* round 60: a big jump ramp for Redbeard's car where a town house stood (~(-1919, -128)), its foot towards
 * the road (-z): planks rising to a steep lip (+z), red/white stripes on the lip, Jolly Rogers at its corners. A power-up
 * hangs in the air over the jump (worldgen: World.pu_spot - the car picks it up in flight) */
static f32 g_ramp_lx = 1e9f, g_ramp_lz = 1e9f; /* the site that becomes the ramp (local), set by worldgen */
#define RAMP_HW 7.5f
static const f32 k_ramp_z[] = {-22.0f, -14.0f, -6.0f, 1.0f, 7.0f, 11.0f, 15.0f}, k_ramp_y[] = {0.15f, 0.9f, 2.4f, 4.4f, 6.8f, 8.9f, 11.3f};
#define RAMP_N 7
static void jump_ramp(MeshBuilder *mb, f32 base) {
    const f32 W = RAMP_HW;
    /* 16-12: the site is levelled ~2 above the pavement - the foot was a high edge. Now it starts out on the pavement,
     * a little under its surface (terrain + 0.6, the pavement is ~+1), and rises straight to the old second point */
    f32 rz[RAMP_N + 1], ry[RAMP_N + 1];
    rz[0] = k_ramp_z[0] - 8.0f;
    ry[0] = MIN(k_ramp_y[0], site_ground(0, rz[0]) + 0.6f - base);
    rz[1] = k_ramp_z[0];
    ry[1] = (ry[0] + k_ramp_y[1]) * 0.5f;
    for (int i = 1; i < RAMP_N; i++) rz[i + 1] = k_ramp_z[i], ry[i + 1] = k_ramp_y[i];
    { /* 19-12 (3: the grass came up through it near the foot, and a high edge where it came out again): the plot's
       * levelled ground meets the slope under the foot - every point now at least 0.5 over the highest ground across its width (the
       * drawn terrain's triangles are 6 wide), and between the points too (a little under the halfway mark: raise both ends) */
        f32 gm[RAMP_N + 1];
        for (int i = 0; i <= RAMP_N; i++) {
            gm[i] = -1e9f;
            for (f32 dz = -3.0f; dz <= 3.01f; dz += 1.5f)
                for (f32 x = -W - 1.0f; x <= W + 1.01f; x += 2.5f) gm[i] = MAX(gm[i], site_ground(x, rz[i] + dz) - base);
        }
        for (int i = 1; i <= RAMP_N; i++) ry[i] = MAX(ry[i], gm[i] + 0.5f);
        { /* (the foot stays low, on the pavement - only the next point goes up as far as the slope under it needs) */
            f32 g0 = -1e9f;
            for (f32 x = -W; x <= W + 0.01f; x += 2.5f) g0 = MAX(g0, site_ground(x, rz[0]) - base);
            ry[0] = g0 + 0.05f; /* (just on the ground: no edge to bump into) */
        }
        for (int it = 0; it < 6; it++)
            for (int i = 1; i <= 2; i++) /* the foot pieces, sampled every half unit */
                for (f32 z = rz[i - 1] + 0.5f; z < rz[i]; z += 0.5f) {
                    f32 t = (z - rz[i - 1]) / (rz[i] - rz[i - 1]), y = ry[i - 1] + (ry[i] - ry[i - 1]) * t, g = -1e9f;
                    for (f32 x = -W; x <= W + 0.01f; x += 2.5f) g = MAX(g, site_ground(x, z) - base);
                    if (y < g + 0.4f && t > 0.3f) ry[i] += (g + 0.4f - y) / t; /* (near the start: the start's own height covers it) */
                }
        for (int i = 2; i <= RAMP_N; i++) ry[i] = MAX(ry[i], ry[i - 1] + 0.2f); /* (always up) */
    }
    if (plat_getenv("BRW_SITES"))
        for (int i = 0; i <= RAMP_N; i++)
            LOG("jump ramp point %d: z %.0f y %.2f, ground %.2f %.2f %.2f", i, rz[i], ry[i], site_ground(-W, rz[i]) - base, site_ground(0, rz[i]) - base, site_ground(W, rz[i]) - base);
    mb_texture(mb, t_planks);
    f32 v = 0;
    for (int i = 0; i < RAMP_N; i++) {
        f32 z0 = rz[i], z1 = rz[i + 1], y0 = base + ry[i], y1 = base + ry[i + 1];
        f32 bot = MIN(base, MIN(y0, y1)) - 1.0f; /* (the sides go down under the low foot too) */
        f32 len = sqrtf((z1 - z0) * (z1 - z0) + (y1 - y0) * (y1 - y0)) / 6.0f;
        mb_quad_uv(mb, v3(-W, y0, z0), v3(-W, y1, z1), v3(W, y1, z1), v3(W, y0, z0), 0, v, W * 2 / 6.0f, v + len, 0xC89A68, 1.0f);
        v += len;
        cquad(v3(-W, y0, z0), v3(-W, y1, z1), v3(W, y1, z1), v3(W, y0, z0), i >= RAMP_N - 3 ? S_JUMP : S_ROAD); /* (the top: a kick upwards, car.c - the same last 3 pieces as before) */
        /* the sides: dark wood down to the ground (and walls) */
        mb_quad_uv(mb, v3(W, bot, z0), v3(W, y0, z0), v3(W, y1, z1), v3(W, bot, z1), 0, 0, (z1 - z0) / 6.0f, (y1 - bot) / 6.0f, 0x7A5838, 0.82f);
        mb_quad_uv(mb, v3(-W, bot, z1), v3(-W, y1, z1), v3(-W, y0, z0), v3(-W, bot, z0), 0, 0, (z1 - z0) / 6.0f, (y1 - bot) / 6.0f, 0x7A5838, 0.7f);
        cquad(v3(W, bot, z0), v3(W, y0, z0), v3(W, y1, z1), v3(W, bot, z1), S_WALL);
        cquad(v3(-W, bot, z1), v3(-W, y1, z1), v3(-W, y0, z0), v3(-W, bot, z0), S_WALL);
    }
    f32 zl = k_ramp_z[RAMP_N - 1], yl = base + ry[RAMP_N];
    mb_quad_uv(mb, v3(W, base - 1.0f, zl), v3(W, yl, zl), v3(-W, yl, zl), v3(-W, base - 1.0f, zl), 0, 0, W * 2 / 6.0f, (yl - base + 1) / 6.0f, 0x7A5838, 0.9f);
    cquad(v3(W, base - 1.0f, zl), v3(W, yl, zl), v3(-W, yl, zl), v3(-W, base - 1.0f, zl), S_WALL);
    mb_texture(mb, 0);
    for (int k = 0; k < 6; k++) { /* red/white stripes on the lip */
        f32 x0 = -W + k * (2 * W / 6), x1 = x0 + 2 * W / 6, z0 = k_ramp_z[RAMP_N - 2], y0 = base + ry[RAMP_N - 1];
        Vec3 a = v3(x0, y0 + 0.05f, z0), b = v3(x0, yl + 0.05f, zl), c = v3(x1, yl + 0.05f, zl), d = v3(x1, y0 + 0.05f, z0);
        mb_quad(mb, a, b, c, d, (k & 1) ? 0xE8E6DC : 0xA8261C, 1.0f);
    }
    for (int i = 0; i + 1 < RAMP_N; i += 2) /* posts under the edges */
        for (int sg = -1; sg <= 1; sg += 2)
            turned_at(mb, v3(sg * (W + 0.15f), base - 1.0f, k_ramp_z[i + 1]), 7, 0.5f, 0.38f, 1.0f + ry[i + 2], 0x5E4228, 0);
    for (int sg = -1; sg <= 1; sg += 2) { /* a flagpole at each corner of the lip: up from the ground along the side, two iron bands hold it */
        f32 x = sg * (W + 0.42f), z = zl - 0.6f;
        turned_at(mb, v3(x, base - 1.0f, z), 7, 0.42f, 0.34f, yl - base, 0x4A3826, 0);
        pirate_flag(mb, x, z, yl - 1.0f, 0.9f);
        for (int k = 0; k < 2; k++) {
            f32 y = yl - 1.2f - 3.4f * k;
            mb_box(mb, v3(x - 0.52f, y, z - 0.52f), v3(x + 0.52f, y + 0.35f, z + 0.52f), 0x3A3C3E);
        }
    }
}

/* round 62: the barracks where Redbeard designs his own soldiers - where a town house stood at ~(-1466, 181).
 * An RTS-style barracks: a long hall (stone below, planks above, red roof), two square corner towers with battlements and
 * Jolly Rogers, a big double door under a KASERNE sign; in the yard a straw target dummy and a sword rack. The recruiter
 * (POST_RECRUITER) stands at the door and opens the designer (designer.c). Front = -z (the road). */
static f32 g_town_lx = 1e9f, g_town_lz = 1e9f; /* round 69: the house that becomes the tall town tower (gen/bridges.c) */
static f32 g_witch_lx = 1e9f, g_witch_lz = 1e9f; /* round 69: the house that made room for the witch's tree (set by worldgen) */
static f32 g_barr_lx = 1e9f, g_barr_lz = 1e9f; /* the site (local), set by worldgen */
#define BARR_LOOK_X -1405.0f /* Redbeard's base (its palisade's south side) */
#define BARR_LOOK_Z -10.0f
static void barracks(MeshBuilder *mb) {
    f32 by = g_by;
    const f32 X = 13.0f, Z0 = -5.0f, Z1 = 10.0f, H = 9.0f;
    if (t_cobble) { /* round 67: a grey cobbled yard round it ('not grass - a shop is there') - follows the ground,
                     * stops at the road */
        const f32 C = 2.6f;
        mb_texture(mb, t_cobble);
        for (f32 z = -30.0f; z < 18.0f - 0.01f; z += C)
            for (f32 x = -26.0f; x < 26.0f - 0.01f; x += C) {
                Vec3 wc = m4_point(g_cxf, v3(x + C * 0.5f, 0, z + C * 0.5f));
                if (near_road_w(wc)) continue;
                f32 xs[4] = {x, x, x + C, x + C}, zs[4] = {z, z + C, z + C, z};
                Vec3 q[4];
                f32 uv[8];
                u32 c[4];
                for (int k = 0; k < 4; k++) {
                    q[k] = v3(xs[k], site_ground(xs[k], zs[k]) + 0.15f, zs[k]);
                    uv[k * 2] = xs[k] / 4.0f, uv[k * 2 + 1] = zs[k] / 4.0f;
                    c[k] = 0xb4b0a8;
                }
                mb_quad4(mb, q, uv, c);
            }
        mb_texture(mb, 0);
    }
    tbox(mb, t_stone, v3(-X, by, Z0), v3(X, by + 3.4f, Z1), 0x8f897c, 4.0f);
    tbox(mb, t_planks, v3(-X + 0.2f, by + 3.4f, Z0 + 0.2f), v3(X - 0.2f, by + H, Z1 - 0.2f), 0x9a6a3c, 6.0f);
    cbox(v3(-X, by, Z0), v3(X, by + H, Z1));
    for (f32 x = -X + 0.4f; x <= X - 0.4f; x += 5.2f) /* dark beams on the front */
        mb_box(mb, v3(x - 0.3f, by + 3.4f, Z0 - 0.15f), v3(x + 0.3f, by + H, Z0 + 0.1f), 0x4a3018);
    mb_box(mb, v3(-X, by + H - 0.5f, Z0 - 0.15f), v3(X, by + H, Z0 + 0.1f), 0x4a3018);
    { /* the roof: ridge along x */
        f32 ov = 1.2f, top = by + H, ridge = top + 6.5f, zm = (Z0 + Z1) * 0.5f;
        Vec3 a0 = v3(-X - ov, top - 0.4f, Z0 - ov), a1 = v3(X + ov, top - 0.4f, Z0 - ov), b0 = v3(-X - ov, ridge, zm), b1 = v3(X + ov, ridge, zm);
        Vec3 c0 = v3(-X - ov, top - 0.4f, Z1 + ov), c1 = v3(X + ov, top - 0.4f, Z1 + ov);
        if (art_tex(ART_ROOF)) {
            mb_texture(mb, art_tex(ART_ROOF));
            mb_quad_uv(mb, a0, b0, b1, a1, 0, 0, 4, 1.7f, 0x9C3A28, 1.0f);
            mb_quad_uv(mb, c1, b1, b0, c0, 0, 0, 4, 1.7f, 0x9C3A28, 0.75f);
            mb_texture(mb, 0);
        } else {
            mb_quad(mb, a0, b0, b1, a1, 0x8E3020, 0.95f);
            mb_quad(mb, c1, b1, b0, c0, 0x8E3020, 0.7f);
        }
        mb_quad(mb, v3(-X, top, Z0), v3(-X, ridge, zm), v3(-X, ridge, zm), v3(-X, top, Z1), 0x9a6a3c, 0.62f);
        mb_quad(mb, v3(X, top, Z1), v3(X, ridge, zm), v3(X, ridge, zm), v3(X, top, Z0), 0x9a6a3c, 0.82f);
        roof_coll(a0, a1, b0, b1, c0, c1, -X, X, top, Z0, Z1, zm); /* (22-12: stood on) */
    }
    /* the big double door, iron bands, the KASERNE sign over it */
    art_box(mb, ART_FENCE, v3(-4.2f, by, Z0 - 0.35f), v3(4.2f, by + 6.2f, Z0 + 0.05f), 0xA88A64, 4.2f);
    for (int sd = -1; sd <= 1; sd += 2) mb_box(mb, v3(sd * 4.6f - 0.4f, by, Z0 - 0.6f), v3(sd * 4.6f + 0.4f, by + 6.3f, Z0), 0x9C988C), house_frame(mb, ART_HOUSEWIN, sd * 7.3f - 1.1f, sd * 7.3f + 1.1f, by + 4.2f, by + 7.0f, Z0 + 0.2f, -1);
    mb_box(mb, v3(-0.12f, by, Z0 - 0.45f), v3(0.12f, by + 6.2f, Z0 - 0.3f), 0x241408);
    for (int k = 0; k < 2; k++) mb_box(mb, v3(-4.0f, by + 1.4f + k * 3.2f, Z0 - 0.5f), v3(4.0f, by + 1.9f + k * 3.2f, Z0 - 0.3f), 0x3a3a40);
    for (int sd = -1; sd <= 1; sd += 2) mb_box(mb, v3(sd * 1.2f - 0.3f, by + 3.3f, Z0 - 0.7f), v3(sd * 1.2f + 0.3f, by + 3.9f, Z0 - 0.4f), 0xD8B040);
    mb_box(mb, v3(-5.6f, by + 6.3f, Z0 - 0.6f), v3(5.6f, by + 8.1f, Z0 - 0.1f), 0x6a3a18); /* (under the eaves) */
    sign_letters(mb, "BARRACKS", 0.0f, by + 6.55f, Z0 - 0.6f, 0.26f, 0xD9A52B);
    for (int sd = -1; sd <= 1; sd += 2) { /* the corner towers */
        f32 cx = sd * X, cz = Z0 - 0.5f, r = 3.4f, th = by + 15.0f;
        tbox(mb, t_stone, v3(cx - r, by, cz - r), v3(cx + r, th, cz + r), 0x9a948a, 4.0f);
        cbox(v3(cx - r, by, cz - r), v3(cx + r, th, cz + r));
        for (int m = 0; m < 4; m++) { /* battlements: a merlon on each corner, one in each side's middle */
            f32 mx = (m & 1) ? r - 0.6f : -r, mz = (m & 2) ? r - 0.6f : -r;
            mb_box(mb, v3(cx + mx, th, cz + mz), v3(cx + mx + 0.6f + ((m & 1) ? 0 : 0.6f), th + 1.4f, cz + mz + 0.6f + ((m & 2) ? 0 : 0.6f)), 0x9a948a);
        }
        mb_box(mb, v3(cx - 0.4f, th, cz - r), v3(cx + 0.4f, th + 1.4f, cz - r + 0.6f), 0x9a948a);
        house_quoins(mb, cx - r, cz - r, cx + r, cz + r, by, th - 0.6f, 0xB4AFA2);
        face_box(mb, 15, v3(cx - r - 0.4f, th - 0.8f, cz - r - 0.4f), v3(cx + r + 0.4f, th, cz + r + 0.4f), 0x8A867A);
        mb_box(mb, v3(cx - 0.6f, by + 9.0f, cz - r - 0.1f), v3(cx + 0.6f, by + 11.2f, cz - r + 0.05f), 0x141414); /* arrow slit */
        pirate_flag(mb, cx, cz, th + 1.4f, 0.75f);
    }
    /* the yard: a straw target dummy, a rack of swords, crates */
    {
        f32 dx = 8.5f, dz = -10.0f;
        static const f32 br[7] = {0.42f, 0.95f, 1.2f, 1.22f, 1.08f, 0.72f, 0.36f}, bh[7] = {1.35f, 1.6f, 2.1f, 2.7f, 3.25f, 3.65f, 3.9f};
        static const f32 hr[6] = {0.36f, 0.66f, 0.82f, 0.8f, 0.55f, 0.12f}, hh[6] = {3.85f, 4.05f, 4.4f, 4.8f, 5.15f, 5.3f};
        turned_at(mb, v3(dx, by, dz), 7, 0.32f, 0.28f, 1.5f, 0x5E4A32, 0);
        pic_turn(mb, PIC_STRAW, v3(dx, by, dz), 10, br, bh, 7, 1.0f, 0xFFFFFF), pic_turn(mb, PIC_STRAW, v3(dx, by, dz), 10, hr, hh, 6, 1.0f, 0xFFF4DC);
        rod(mb, v3(dx - 2.5f, by + 3.3f, dz), v3(dx + 2.5f, by + 3.3f, dz), 0.2f, 0.2f, 6, 0x5E4A32);
        mb_plain_kind(PLAIN_CLOTH);
        for (int s = -1; s <= 1; s += 2) { /* stuffed sleeves on the cross bar, tied at the wrist */
            rod(mb, v3(dx + s * 0.7f, by + 3.25f, dz), v3(dx + s * 1.95f, by + 3.3f, dz), 0.42f, 0.32f, 8, 0xB89A62);
            rod(mb, v3(dx + s * 1.95f, by + 3.3f, dz), v3(dx + s * 2.3f, by + 3.3f, dz), 0.2f, 0.38f, 8, 0xD0B060);
        }
        mb_plain_kind(-1);
        turned_at(mb, v3(dx, by + 4.95f, dz), 10, 1.15f, 1.05f, 0.14f, 0x6E7276, 1), turned_at(mb, v3(dx, by + 5.05f, dz), 10, 0.78f, 0.3f, 0.55f, 0x7C8084, 1); /* an old helmet */
        pic_puff(mb, PIC_TARGET, v3(dx, by + 2.55f, dz - 1.12f), v3(-0.95f, 0, 0), v3(0, 0.95f, 0), 0.16f, 1, 0xFFFFFF);
        cbox(v3(dx - 1.0f, by, dz - 0.8f), v3(dx + 1.0f, by + 5.2f, dz + 0.8f));
        f32 rx = -8.5f, rz = -10.0f;
        for (int sd = -1; sd <= 1; sd += 2) { /* the rack: turned posts with knobs on feet, two rails */
            f32 x = rx + sd * 2.5f;
            turned_at(mb, v3(x, by, rz), 8, 0.27f, 0.22f, 3.1f, 0x5E3F26, 0), sh_ball(mb, v3(x, by + 3.3f, rz), 0.32f, 0.3f, 8, 0x6E4A2C);
            beam(mb, v3(x, by + 0.2f, rz - 1.0f), v3(x, by + 0.2f, rz + 1.0f), 0.2f, 0x5E3F26);
        }
        beam(mb, v3(rx - 2.5f, by + 2.6f, rz), v3(rx + 2.5f, by + 2.6f, rz), 0.17f, 0x7E6444), beam(mb, v3(rx - 2.5f, by + 0.7f, rz), v3(rx + 2.5f, by + 0.7f, rz), 0.17f, 0x7E6444);
        for (int k = 0; k < 4; k++) /* cutlasses hanging on it, the point down */
            pic_puff(mb, PIC_CUTLASS, v3(rx - 1.65f + k * 1.1f, by + 2.35f, rz - 0.4f), v3(-0.52f, 0, 0), v3(0, 2.05f, 0.12f), 0.07f, 2, 0xFFFFFF);
        cbox(v3(rx - 2.7f, by, rz - 0.5f), v3(rx + 2.7f, by + 3.2f, rz + 0.4f));
        for (int k = 0; k < 2; k++) { /* crates by the wall */
            f32 x = X + 1.2f + k * 0.2f, z = 3.0f + k * 3.0f, y = by + (k ? 0 : 0);
            crate_at(mb, v3(x + 1.3f, y, z), 1.25f, 2.6f, 1.25f);
            cbox(v3(x, y, z - 1.3f), v3(x + 2.6f, y + 2.6f, z + 1.3f));
        }
    }
    add_post(v3(0.0f, by + 0.2f, Z0 - 4.0f), 0, -1, POST_RECRUITER, shop_group(), 0); /* (own group: not the market's) */ /* the recruiter at the door */
}

/* round 65: the town house at ~(-1808, -56) is a clothes shop - the same house (its colour and storeys, the same
 * 3 rnd()), but the ground floor open: a door in the front, a TØJ sign, rails of shirts, legs on a shelf, a mirror, and the
 * tailor (POST_TAILOR) behind the counter - he dresses Redbeard (designer.c in its outfit mode: hat, shirt, trousers) */
static f32 g_tail_lx = 1e9f, g_tail_lz = 1e9f; /* the site (local), set by worldgen */
static void clothes_shop(MeshBuilder *mb, u32 rgb, int fl) {
    const f32 X = 16, Z = 11, H = 11, T = 0.8f, D = 4.0f;
    f32 by = g_by;
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(D, by, -Z), v3(X, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-D, by + 8.5f, -Z), v3(D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z - T), v3(X, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-X + T, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, -Z), v3(X, by + H, Z), rgb, H);
    for (int sd = -1; sd <= 1; sd += 2) { /* shop windows with a shirt on show in each */
        f32 x0 = sd < 0 ? -X + 3 : D + 2, x1 = sd < 0 ? -D - 2 : X - 3, xm = (x0 + x1) * 0.5f;
        u32 sh = sd < 0 ? 0xA8261C : 0x24508C;
        mb_box(mb, v3(xm - 1.6f, by + 3.6f, -Z - 0.25f), v3(xm + 1.6f, by + 6.6f, -Z - 0.15f), sh); /* the shirt */
        mb_box(mb, v3(xm - 2.6f, by + 5.6f, -Z - 0.25f), v3(xm + 2.6f, by + 6.6f, -Z - 0.15f), sh); /* its sleeves */
    }
    store_front(mb, X, Z, D, by, H, "WEAR", ART_CLOTHES, 7.0f, 0xE4E0D2, 0xA8261C, 0xC2A878, 0x6E1A14, 0x6E1A14);
    /* inside: wooden floor, ceiling, counter, rails of shirts, folded trousers, a mirror */
    mb_texture(mb, t_planks);
    mb_box_tiled(mb, v3(-X + T, by, -Z + T), v3(X - T, by + 0.15f, Z - T), 0xffffff, 8.0f);
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, Z), v3(-X, by + H - 0.05f, Z), 0xd8ccb0, 0.7f);
    mb_box(mb, v3(-6, by, 3), v3(6, by + 3.4f, 5.5f), 0x8a6038);
    cbox(v3(-6, by, 3), v3(6, by + 3.4f, 5.5f));
    mb_box(mb, v3(-6.2f, by + 3.4f, 2.8f), v3(6.2f, by + 3.7f, 5.7f), 0xc8a070);
    for (int sd = -1; sd <= 1; sd += 2) { /* two clothes rails along the side walls */
        f32 x = sd * (X - 3.0f);
        for (int e = -1; e <= 1; e += 2) mb_box(mb, v3(x - 0.15f, by, e * 6.0f - 0.15f), v3(x + 0.15f, by + 6.0f, e * 6.0f + 0.15f), 0x8a8a90);
        mb_box(mb, v3(x - 0.12f, by + 5.8f, -6.0f), v3(x + 0.12f, by + 6.05f, 6.0f), 0x8a8a90);
        for (int k = 0; k < 8; k++) { /* shirts hanging side by side, all colours */
            f32 z = -5.2f + k * 1.5f;
            mb_box(mb, v3(x - 1.3f, by + 2.6f, z - 0.25f), v3(x + 1.3f, by + 5.6f, z + 0.25f), g_colors[(k + (sd > 0 ? 5 : 0)) % 10]);
        }
        cbox(v3(x - 1.4f, by, -6.2f), v3(x + 1.4f, by + 6.0f, 6.2f));
    }
    for (int sh = 0; sh < 2; sh++) { /* folded trousers and hats on the back wall */
        f32 y = by + 2.2f + sh * 2.8f;
        mb_box(mb, v3(-X + 2, y, Z - T - 2.2f), v3(X - 2, y + 0.3f, Z - T), 0x6a4a28);
        for (int g = 0; g < 9; g++)
            mb_box(mb, v3(-X + 3 + g * 3.3f, y + 0.3f, Z - T - 1.9f), v3(-X + 5.4f + g * 3.3f, y + 0.9f + (g & 1) * 0.3f, Z - T - 0.4f),
                   g_colors[(g * 3 + sh * 4) % 10]);
    }
    mb_quad(mb, v3(-X + T + 0.05f, by + 1.0f, 7.5f), v3(-X + T + 0.05f, by + 8.0f, 7.5f), v3(-X + T + 0.05f, by + 8.0f, 9.5f), v3(-X + T + 0.05f, by + 1.0f, 9.5f),
            0xB8D4E8, 1.0f); /* the mirror */
    g_by = by + H;
    g_front = FRONT_SHOP;
    colonial(mb, v3(0, 0, 0), -X, -Z, X, Z, fl > 1 ? fl - 1 : 1, rgb, 0); /* the floors above, as the house had them */
    g_front = FRONT_PORCH;
    g_by = by;
    { /* round 69: big signs so a child who can't read finds it - a red shirt is the picture for clothes:
       * a billboard on the roof (TØJBUTIK + a big shirt, shirts on the back too) and a hanging sign out from the facade
       * that is seen along the street from both sides */
        int ufl = fl > 1 ? fl - 1 : 1;
        f32 ridge = by + H + ufl * 11.0f + 2 * Z * 0.45f, y0 = ridge + 1.0f, BW = 10.0f, BH = 9.5f;
        for (int k = -1; k <= 1; k += 2) /* two posts down into the roof */
            mb_box(mb, v3(k * (BW - 2.0f) - 0.4f, ridge - 3.0f, -0.4f), v3(k * (BW - 2.0f) + 0.4f, y0 + 0.5f, 0.4f), 0x5a3a20);
        mb_box(mb, v3(-BW - 0.5f, y0, -0.35f), v3(BW + 0.5f, y0 + BH + 0.5f, 0.35f), 0xE8E6DC); /* white frame */
        mb_box(mb, v3(-BW, y0 + 0.5f, -0.45f), v3(BW, y0 + BH, 0.45f), 0x6E1A14);              /* pink board (the awning's colour) */
        sign_letters(mb, "CLOTHES", 0.0f, y0 + BH - 3.2f, -0.5f, 0.55f, 0xE8E6DC);
        for (int f = -1; f <= 1; f += 2) art_decal(mb, ART_CLOTHES, v3(0, y0 + 3.5f, f * 0.5f), v3((f32)f, 0, 0), 11.0f, 5.5f);
        /* the hanging sign: an iron arm out from the right of the front, the board across it (faces +x and -x) */
        f32 hy = by + H + 1.5f, hx = X - 2.5f, za = -Z - 0.2f, zb = -Z - 7.0f;
        mb_box(mb, v3(hx - 0.2f, hy + 6.2f, zb - 0.3f), v3(hx + 0.2f, hy + 6.6f, za), 0x2a2a2a);
        mb_box(mb, v3(hx - 0.2f, hy + 5.0f, za - 0.4f), v3(hx + 0.2f, hy + 6.6f, za), 0x2a2a2a);
        mb_box(mb, v3(hx - 0.25f, hy, zb), v3(hx + 0.25f, hy + 6.0f, za - 0.8f), 0xE8E6DC);
        mb_box(mb, v3(hx - 0.35f, hy + 0.3f, zb + 0.3f), v3(hx + 0.35f, hy + 5.7f, za - 1.1f), 0x6E1A14);
        for (int f = -1; f <= 1; f += 2) art_decal(mb, ART_CLOTHES, v3(hx + f * 0.4f, hy + 3.0f, (za - 0.8f + zb) * 0.5f), v3(0, 0, (f32)-f), 5.0f, 2.5f);
    }
    { /* a stone ramp from the ground up to the door (the plinth stood ~0.5 over the slope: the player had to jump in) */
        f32 z0 = -Z - 1.0f, z1 = -Z - 6.5f, y0 = by + 0.12f, y1 = MIN(site_ground(0, z1), y0) - 0.05f, hw = D + 1.0f;
        if (y0 - y1 > 0.1f) {
            Vec3 q[4] = {v3(-hw, y1, z1), v3(-hw, y0, z0), v3(hw, y0, z0), v3(hw, y1, z1)};
            f32 uv[8] = {0, 0, 0, 1.2f, 2, 1.2f, 2, 0};
            u32 c[4] = {0xa8a49a, 0xa8a49a, 0xa8a49a, 0xa8a49a};
            mb_texture(mb, t_stone);
            mb_quad4(mb, q, uv, c);
            mb_texture(mb, 0);
            mb_quad(mb, v3(-hw, y1 - 0.8f, z0), v3(-hw, y0, z0), v3(-hw, y1, z1), v3(-hw, y1 - 0.8f, z1), 0x8a867c, 0.7f);
            mb_quad(mb, v3(hw, y1 - 0.8f, z1), v3(hw, y1, z1), v3(hw, y0, z0), v3(hw, y1 - 0.8f, z0), 0x8a867c, 0.8f);
            cquad(q[0], q[1], q[2], q[3], S_ROAD);
        }
    }
    add_post(v3(0, by + 0.15f, 8), 0, -1, POST_TAILOR, shop_group(), 0);
    customers(CUST_CLOTHES, -Z, 0.0f, 1.0f, 0.0f, 8.0f);
}

/* round 73: the town house at ~(-2176, -15) is the clockmaker's - he sells the slow-time power-up (PU_SLOW,
 * 20 gold). The same house (its colour and storeys, the same 3 rnd()) with an open ground floor: a door, shop windows with
 * clocks, grandfather clocks and hourglasses inside, the clockmaker (POST_CLOCKMAKER) behind his counter. For the player who
 * can't read: a big clock face on the roof and an hourglass hanging out from the facade. */
static f32 g_clock_lx = 1e9f, g_clock_lz = 1e9f; /* the site (local), set by worldgen */
/* a clock face in the plane z (seen from -z if f < 0, from +z if f > 0): white disc, dark rim, 12 ticks, two hands */
static void clock_face(MeshBuilder *mb, f32 cx, f32 cy, f32 z, f32 r, int f, f32 hour, f32 minute) {
    const f32 uv[6] = {0, 0, 0, 0, 0, 0};
    int bucket = mb->bucket;
    mb->bucket = 0; /* (mb_tri draws with the current texture: the roof's showed through the face) */
    f32 zr = z + f * 0.02f, zt = z + f * 0.05f, zh = z + f * 0.08f;
    for (int k = 0; k < 24; k++) {
        f32 a0 = k * 6.2831853f / 24, a1 = (k + 1) * 6.2831853f / 24;
        Vec3 rim[3] = {v3(cx + cosf(a0) * r * 1.12f, cy + sinf(a0) * r * 1.12f, z), v3(cx + cosf(a1) * r * 1.12f, cy + sinf(a1) * r * 1.12f, z), v3(cx, cy, z)};
        u32 rc[3] = {0x2a2a30, 0x2a2a30, 0x2a2a30};
        mb_tri(mb, rim, uv, rc);
        Vec3 p[3] = {v3(cx + cosf(a0) * r, cy + sinf(a0) * r, zr), v3(cx + cosf(a1) * r, cy + sinf(a1) * r, zr), v3(cx, cy, zr)};
        u32 c[3] = {0xF6F2E4, 0xF6F2E4, 0xF6F2E4};
        mb_tri(mb, p, uv, c);
    }
    for (int k = 0; k < 12; k++) { /* the ticks (12, 3, 6, 9 bigger) */
        f32 a = k * 6.2831853f / 12, l = (k % 3 == 0 ? 0.22f : 0.12f) * r, w = (k % 3 == 0 ? 0.06f : 0.035f) * r;
        Vec3 d = v3(cosf(a), sinf(a), 0), s = v3(-sinf(a) * w, cosf(a) * w, 0), o = v3(cx + d.x * (r * 0.92f - l), cy + d.y * (r * 0.92f - l), zt);
        Vec3 e = v3_add(o, v3_scale(d, l));
        mb_quad(mb, v3_sub(o, s), v3_add(o, s), v3_add(e, s), v3_sub(e, s), 0x101014, 1.0f);
    }
    for (int h = 0; h < 2; h++) { /* the hands: hour (short, wide), minute (long) */
        f32 a = 1.5707963f - (h ? minute : hour), l = (h ? 0.8f : 0.52f) * r, w = (h ? 0.045f : 0.07f) * r;
        Vec3 d = v3(cosf(a), sinf(a), 0), s = v3(-sinf(a) * w, cosf(a) * w, 0), o = v3(cx - d.x * r * 0.1f, cy - d.y * r * 0.1f, zh + f * 0.02f * h);
        Vec3 e = v3(cx + d.x * l, cy + d.y * l, o.z);
        mb_quad(mb, v3_sub(o, s), v3_add(o, s), v3_add(e, s), v3_sub(e, s), 0x101014, 1.0f);
    }
    mb_box(mb, v3(cx - 0.08f * r, cy - 0.08f * r, f < 0 ? zh - 0.1f : zh), v3(cx + 0.08f * r, cy + 0.08f * r, f < 0 ? zh : zh + 0.1f), 0xd8a830);
    mb->bucket = bucket;
}
/* an hourglass standing on y0: gold ends, glass bulbs (pale), sand in the lower one */
static void hourglass(MeshBuilder *mb, f32 x, f32 y0, f32 z, f32 s) {
    for (int k = 0; k < 2; k++) turned_at(mb, v3(x, y0 + 2.75f * s * k, z), 8, 0.72f * s, 0.72f * s, 0.25f * s, 0x744C28, 1);
    turned_at(mb, v3(x, y0 + 0.25f * s, z), 8, 0.5f * s, 0.46f * s, 0.5f * s, 0xD8B468, 0); /* sand below, in a heap */
    turned_at(mb, v3(x, y0 + 0.75f * s, z), 8, 0.46f * s, 0.1f * s, 0.55f * s, 0xE4C480, 0);
    turned_at(mb, v3(x, y0 + 1.3f * s, z), 6, 0.1f * s, 0.12f * s, 0.35f * s, 0xBCD4DC, 0);
    turned_at(mb, v3(x, y0 + 1.65f * s, z), 8, 0.12f * s, 0.42f * s, 0.45f * s, 0xD8B468, 0); /* the last sand above */
    turned_at(mb, v3(x, y0 + 2.1f * s, z), 8, 0.44f * s, 0.5f * s, 0.65f * s, 0xBCD4DC, 0);
    for (int k = 0; k < 3; k++) { /* brass posts */
        f32 a = 2.0944f * k + 0.5f;
        rod(mb, v3(x + cosf(a) * 0.6f * s, y0 + 0.2f * s, z + sinf(a) * 0.6f * s), v3(x + cosf(a) * 0.6f * s, y0 + 2.8f * s, z + sinf(a) * 0.6f * s), 0.07f * s, 0.07f * s, 5, 0xC79A3A);
    }
}
static void clock_shop(MeshBuilder *mb, u32 rgb, int fl) {
    const f32 X = 16, Z = 11, H = 11, T = 0.8f, D = 4.0f;
    f32 by = g_by;
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(D, by, -Z), v3(X, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-D, by + 8.5f, -Z), v3(D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z - T), v3(X, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-X + T, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, -Z), v3(X, by + H, Z), rgb, H);
    for (int sd = -1; sd <= 1; sd += 2) { /* shop windows, a clock on show in each */
        f32 x0 = sd < 0 ? -X + 3 : D + 2, x1 = sd < 0 ? -D - 2 : X - 3, xm = (x0 + x1) * 0.5f;
        clock_face(mb, xm, by + 5.2f, -Z - 0.15f, 1.9f, -1, sd < 0 ? 2.6f : 5.2f, sd < 0 ? 0.0f : 3.1f);
    }
    store_front(mb, X, Z, D, by, H, NULL, -1, 0, 0x5E3F26, 0x24508C, 0x9A8E78, 0x5E3F26, 0);
    /* inside: wooden floor, ceiling, the counter, grandfather clocks on the back wall, wall clocks, shelves of hourglasses */
    mb_texture(mb, t_planks);
    mb_box_tiled(mb, v3(-X + T, by, -Z + T), v3(X - T, by + 0.15f, Z - T), 0xffffff, 8.0f);
    mb_texture(mb, 0);
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, Z), v3(-X, by + H - 0.05f, Z), 0xd8ccb0, 0.7f);
    mb_box(mb, v3(-6, by, 3), v3(6, by + 3.4f, 5.5f), 0x5a3a22);
    cbox(v3(-6, by, 3), v3(6, by + 3.4f, 5.5f));
    mb_box(mb, v3(-6.2f, by + 3.4f, 2.8f), v3(6.2f, by + 3.7f, 5.7f), 0x8a6038);
    hourglass(mb, -4.0f, by + 3.7f, 4.2f, 0.6f); /* on the counter */
    hourglass(mb, 4.2f, by + 3.7f, 4.2f, 0.45f);
    for (int k = 0; k < 4; k++) { /* grandfather clocks along the back wall (either side of the clockmaker) */
        f32 x = (k < 2 ? -13.0f : 8.0f) + (k & 1) * 4.5f, z1 = Z - T, z0 = z1 - 2.2f;
        mb_box(mb, v3(x - 1.4f, by, z0), v3(x + 1.4f, by + 8.6f, z1), 0x4a2a18);
        mb_box(mb, v3(x - 1.6f, by + 8.6f, z0 - 0.2f), v3(x + 1.6f, by + 9.4f, z1), 0x6a4026);
        mb_quad(mb, v3(x - 0.8f, by + 1.6f, z0 - 0.05f), v3(x - 0.8f, by + 5.8f, z0 - 0.05f), v3(x + 0.8f, by + 5.8f, z0 - 0.05f), v3(x + 0.8f, by + 1.6f, z0 - 0.05f), 0x1c1410, 1.0f);
        mb_box(mb, v3(x - 0.08f, by + 2.6f, z0 - 0.15f), v3(x + 0.08f, by + 5.6f, z0 - 0.1f), 0xd8a830); /* the pendulum */
        mb_box(mb, v3(x - 0.45f, by + 2.2f, z0 - 0.2f), v3(x + 0.45f, by + 3.0f, z0 - 0.1f), 0xd8a830);
        clock_face(mb, x, by + 7.2f, z0, 1.05f, -1, 1.0f + k * 1.7f, k * 2.3f);
        cbox(v3(x - 1.4f, by, z0), v3(x + 1.4f, by + 8.6f, z1));
    }
    for (int sd = -1; sd <= 1; sd += 2) { /* the side walls: three wall clocks and a shelf of hourglasses */
        f32 xw = sd * (X - T - 0.02f);
        for (int k = 0; k < 3; k++) {
            f32 z = -6.0f + k * 5.0f;
            Vec3 c = v3(xw, by + 7.4f, z);
            /* (a face in the wall's plane: build it in z and turn it - simpler as a box ring) */
            mb_box(mb, v3(c.x - 0.15f, c.y - 1.3f, c.z - 1.3f), v3(c.x + 0.15f, c.y + 1.3f, c.z + 1.3f), 0x2a2a30);
            mb_box(mb, v3(c.x - 0.22f * sd - 0.02f, c.y - 1.05f, c.z - 1.05f), v3(c.x - 0.22f * sd + 0.02f, c.y + 1.05f, c.z + 1.05f), 0xF6F2E4);
            mb_box(mb, v3(c.x - 0.3f * sd - 0.02f, c.y - 0.05f, c.z - 0.06f), v3(c.x - 0.3f * sd + 0.02f, c.y + 0.85f, c.z + 0.06f), 0x101014);
            mb_box(mb, v3(c.x - 0.3f * sd - 0.02f, c.y - 0.05f, c.z - 0.05f), v3(c.x - 0.3f * sd + 0.02f, c.y + 0.05f, c.z + 0.6f * (k & 1 ? 1 : -1)), 0x101014);
        }
        f32 xs = sd * (X - T - 1.2f);
        mb_box(mb, v3(xs - 1.2f, by + 3.0f, -7.5f), v3(xs + 1.2f, by + 3.3f, 7.5f), 0x6a4a28);
        cbox(v3(xs - 1.2f, by, -7.5f), v3(xs + 1.2f, by + 3.3f, 7.5f));
        for (int k = 0; k < 5; k++) hourglass(mb, xs, by + 3.3f, -6.0f + k * 3.0f, 0.5f);
    }
    g_by = by + H;
    g_front = FRONT_SHOP;
    colonial(mb, v3(0, 0, 0), -X, -Z, X, Z, fl > 1 ? fl - 1 : 1, rgb, 0); /* the floors above, as the house had them */
    g_front = FRONT_PORCH;
    g_by = by;
    { /* the roof: a big clock on a dark blue board in a gold frame (a clock on the back too); over the door a small one,
       * and an hourglass hanging out from the facade's right side (seen along the street) */
        int ufl = fl > 1 ? fl - 1 : 1;
        f32 ridge = by + H + ufl * 11.0f + 2 * Z * 0.45f, y0 = ridge + 1.0f, BW = 8.0f, BH = 14.0f;
        for (int k = -1; k <= 1; k += 2)
            mb_box(mb, v3(k * (BW - 2.0f) - 0.4f, ridge - 3.0f, -0.4f), v3(k * (BW - 2.0f) + 0.4f, y0 + 0.5f, 0.4f), 0x5a3a20);
        mb_box(mb, v3(-BW - 0.5f, y0, -0.35f), v3(BW + 0.5f, y0 + BH + 0.5f, 0.35f), 0xd8a830);
        mb_box(mb, v3(-BW, y0 + 0.5f, -0.45f), v3(BW, y0 + BH, 0.45f), 0x1a2a5a);
        clock_face(mb, 0.0f, y0 + BH * 0.5f + 0.25f, -0.45f, 6.4f, -1, 10.17f * 0.5236f, 2.0f * 0.5236f);
        clock_face(mb, 0.0f, y0 + BH * 0.5f + 0.25f, 0.45f, 6.4f, 1, 10.17f * 0.5236f, 2.0f * 0.5236f);
        f32 hy = by + H + 1.5f, hx = X - 2.5f, za = -Z - 0.2f, zb = -Z - 7.0f; /* the hanging hourglass */
        mb_box(mb, v3(hx - 0.2f, hy + 6.2f, zb - 0.3f), v3(hx + 0.2f, hy + 6.6f, za), 0x2a2a2a);
        mb_box(mb, v3(hx - 0.2f, hy + 5.0f, za - 0.4f), v3(hx + 0.2f, hy + 6.6f, za), 0x2a2a2a);
        mb_box(mb, v3(hx - 0.05f, hy + 5.4f, (za + zb) * 0.5f - 0.05f), v3(hx + 0.05f, hy + 6.2f, (za + zb) * 0.5f + 0.05f), 0x2a2a2a);
        hourglass(mb, hx, hy + 0.2f, (za - 0.8f + zb) * 0.5f, 1.7f);
    }
    { /* a stone ramp from the ground up to the door (as the clothes shop's) */
        f32 z0 = -Z - 1.0f, z1 = -Z - 6.5f, y0 = by + 0.12f, y1 = MIN(site_ground(0, z1), y0) - 0.05f, hw = D + 1.0f;
        if (y0 - y1 > 0.1f) {
            Vec3 q[4] = {v3(-hw, y1, z1), v3(-hw, y0, z0), v3(hw, y0, z0), v3(hw, y1, z1)};
            f32 uv[8] = {0, 0, 0, 1.2f, 2, 1.2f, 2, 0};
            u32 c[4] = {0xa8a49a, 0xa8a49a, 0xa8a49a, 0xa8a49a};
            mb_texture(mb, t_stone);
            mb_quad4(mb, q, uv, c);
            mb_texture(mb, 0);
            mb_quad(mb, v3(-hw, y1 - 0.8f, z0), v3(-hw, y0, z0), v3(-hw, y1, z1), v3(-hw, y1 - 0.8f, z1), 0x8a867c, 0.7f);
            mb_quad(mb, v3(hw, y1 - 0.8f, z1), v3(hw, y1, z1), v3(hw, y0, z0), v3(hw, y1 - 0.8f, z0), 0x8a867c, 0.8f);
            cquad(q[0], q[1], q[2], q[3], S_ROAD);
        }
    }
    add_post(v3(0, by + 0.15f, 8), 0, -1, POST_CLOCKMAKER, shop_group(), 0);
}

/* a whirlwind of stacked bands, standing on y0: narrow at the foot, wide and leaning at the top (n sides a band) */
static void twister(MeshBuilder *mb, f32 x, f32 y0, f32 z, f32 h, f32 r, int bands, int n) {
    static const u32 col[3] = {0xf4f8fc, 0xa8bccc, 0xd0dce8};
    int bucket = mb->bucket;
    mb->bucket = 0;
    for (int k = 0; k < bands; k++) {
        f32 t0 = (f32)k / bands, t1 = (f32)(k + 1) / bands, r0 = r * (0.14f + 0.72f * t0 * t0 + 0.06f * t0), r1 = r * (0.22f + 0.78f * t1 * t1);
        f32 x0 = x + sinf(k * 1.3f) * r * 0.10f, z0 = z + cosf(k * 1.3f) * r * 0.10f, ya = y0 + h * t0, yb = y0 + h * t1;
        for (int i = 0; i < n; i++) {
            f32 a0 = 6.2831853f * i / n, a1 = 6.2831853f * (i + 1) / n;
            u32 c = col[(i + k * 2) % 3]; /* (the streaks wind upwards) */
            mb_quad(mb, v3(x0 + cosf(a0) * r0, ya, z0 + sinf(a0) * r0), v3(x0 + cosf(a0) * r1, yb, z0 + sinf(a0) * r1),
                    v3(x0 + cosf(a1) * r1, yb, z0 + sinf(a1) * r1), v3(x0 + cosf(a1) * r0, ya, z0 + sinf(a1) * r0), c, 1.0f);
            const f32 uv[6] = {0};
            Vec3 lid[3] = {v3(x0, yb, z0), v3(x0 + cosf(a1) * r1, yb, z0 + sinf(a1) * r1), v3(x0 + cosf(a0) * r1, yb, z0 + sinf(a0) * r1)};
            u32 lc[3] = {0x6a7a8a, c, c};
            mb_tri(mb, lid, uv, lc);
        }
    }
    mb->bucket = bucket;
}
/* a toy windmill (pinwheel) in the plane z, seen from -z */
static void pinwheel(MeshBuilder *mb, f32 x, f32 y, f32 z, f32 r) {
    static const u32 col[4] = {0xA8261C, 0xD9A52B, 0x2a8ad8, 0x3aa04a};
    int bucket = mb->bucket;
    mb->bucket = 0; /* (mb_tri draws with the current texture) */
    for (int k = 0; k < 4; k++) {
        f32 a = k * 1.5707963f + 0.35f, b = a + 0.85f;
        const f32 uv[6] = {0};
        Vec3 p[3] = {v3(x, y, z), v3(x + cosf(a) * r, y + sinf(a) * r, z), v3(x + cosf(b) * r * 0.72f, y + sinf(b) * r * 0.72f, z)};
        Vec3 q[3] = {p[0], p[2], p[1]};
        u32 c[3] = {col[k], col[k], col[k]};
        mb_tri(mb, p, uv, c), mb_tri(mb, q, uv, c); /* (both sides) */
    }
    mb_box(mb, v3(x - 0.12f * r, y - 0.12f * r, z - 0.12f * r), v3(x + 0.12f * r, y + 0.12f * r, z + 0.02f), 0xf4f4f4);
    mb->bucket = bucket;
}
/* The wind shop: the small town house at ~(-2105, 214), beside the burger bar - it sells the tornado power-up (PU_TORNADO). One
 * hollow storey with a flat roof and a big tornado on it, so it is known from far off without reading; whirlwinds in glass cases and
 * toy windmills inside, the seller (POST_WINDMAN) behind the counter. */
static f32 g_wind_lx = 1e9f, g_wind_lz = 1e9f; /* the site (local), set by worldgen */
static void wind_shop(MeshBuilder *mb, u32 rgb) {
    const f32 X = 16, Z = 11, H = 11, T = 0.8f, D = 4.0f;
    f32 by = g_by;
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(D, by, -Z), v3(X, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-D, by + 8.5f, -Z), v3(D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z - T), v3(X, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-X + T, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, -Z), v3(X, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_stone, v3(-X - 1, by + H, -Z - 1), v3(X + 1, by + H + 1.2f, Z + 1), 0xd0dce8, 9.6f); /* the flat roof */
    for (int sd = -1; sd <= 1; sd += 2) { /* shop windows with toy windmills */
        f32 x0 = sd < 0 ? -X + 3 : D + 2, x1 = sd < 0 ? -D - 2 : X - 3, xm = (x0 + x1) * 0.5f;
        mb_box(mb, v3(xm - 0.12f, by + 2.5f, -Z - 0.35f), v3(xm + 0.12f, by + 5.4f, -Z - 0.2f), 0xe8e8e8);
        pinwheel(mb, xm, by + 5.4f, -Z - 0.5f, 2.2f);
    }
    store_front(mb, X, Z, D, by, H, NULL, -1, 0, 0xE4E0D2, 0x3C7480, 0xE4E0D2, 0x3C7480, 0);
    mb_texture(mb, t_planks);
    mb_box_tiled(mb, v3(-X + T, by, -Z + T), v3(X - T, by + 0.15f, Z - T), 0xffffff, 8.0f);
    mb_texture(mb, 0);
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, Z), v3(-X, by + H - 0.05f, Z), 0xc8dce8, 0.7f);
    mb_box(mb, v3(-6, by, 3), v3(6, by + 3.4f, 5.5f), 0x1a6a78); /* the counter, a small whirlwind on it */
    cbox(v3(-6, by, 3), v3(6, by + 3.4f, 5.5f));
    mb_box(mb, v3(-6.2f, by + 3.4f, 2.8f), v3(6.2f, by + 3.7f, 5.7f), 0xe8eef2);
    twister(mb, -4.2f, by + 3.7f, 4.2f, 2.6f, 1.0f, 4, 6);
    for (int sd = -1; sd <= 1; sd += 2) { /* a whirlwind in a case on either side, windmills along the back wall */
        f32 xc = sd * 11.5f;
        mb_box(mb, v3(xc - 2.0f, by, -2.0f), v3(xc + 2.0f, by + 2.0f, 2.0f), 0x4a3424);
        mb_box(mb, v3(xc - 2.0f, by + 8.0f, -2.0f), v3(xc + 2.0f, by + 8.4f, 2.0f), 0xd8a830);
        for (int k = 0; k < 4; k++) {
            f32 px = xc + (k & 1 ? 1.75f : -2.0f), pz = k & 2 ? 1.75f : -2.0f;
            mb_box(mb, v3(px, by + 2.0f, pz), v3(px + 0.25f, by + 8.0f, pz + 0.25f), 0xd8a830);
        }
        cbox(v3(xc - 2.0f, by, -2.0f), v3(xc + 2.0f, by + 8.4f, 2.0f));
        twister(mb, xc, by + 2.0f, 0, 5.8f, 1.7f, 6, 7);
        for (int k = 0; k < 2; k++) pinwheel(mb, sd * (7.5f + k * 5.0f), by + 6.2f, Z - T - 0.3f, 1.9f);
    }
    { /* the big one on the roof, and what it has caught: a barrel, planks, a wheel, a pirate's hat */
        f32 y0 = by + H + 1.2f;
        twister(mb, 0, y0, 0, 21.0f, 10.0f, 9, 10);
        cbox(v3(-3.0f, y0, -3.0f), v3(3.0f, y0 + 12.0f, 3.0f));
        mb_box(mb, v3(-7.6f, y0 + 9.0f, -4.6f), v3(-5.4f, y0 + 12.0f, -2.4f), 0x8a5a30);
        mb_box(mb, v3(-7.7f, y0 + 9.7f, -4.7f), v3(-5.3f, y0 + 10.1f, -2.3f), 0x2a2a2a);
        mb_box(mb, v3(-7.7f, y0 + 11.0f, -4.7f), v3(-5.3f, y0 + 11.4f, -2.3f), 0x2a2a2a);
        mb_box(mb, v3(3.0f, y0 + 6.0f, -5.4f), v3(8.0f, y0 + 6.5f, -4.4f), 0xb08050);
        mb_box(mb, v3(6.6f, y0 + 12.6f, -6.6f), v3(10.0f, y0 + 13.0f, -5.4f), 0xb08050);
        mb_box(mb, v3(-4.6f, y0 + 14.4f, -9.4f), v3(-0.6f, y0 + 14.8f, -7.4f), 0x18181c);
        mb_box(mb, v3(-3.8f, y0 + 14.8f, -8.9f), v3(-1.4f, y0 + 16.4f, -7.9f), 0x18181c);
        mb_box(mb, v3(-3.0f, y0 + 15.2f, -9.0f), v3(-2.2f, y0 + 16.0f, -8.9f), 0xf4f4f4);
    }
    { /* a stone ramp from the ground up to the door (as the clockmaker's) */
        f32 z0 = -Z - 1.0f, z1 = -Z - 6.5f, y0 = by + 0.12f, y1 = MIN(site_ground(0, z1), y0) - 0.05f, hw = D + 1.0f;
        if (y0 - y1 > 0.1f) {
            Vec3 q[4] = {v3(-hw, y1, z1), v3(-hw, y0, z0), v3(hw, y0, z0), v3(hw, y1, z1)};
            f32 uv[8] = {0, 0, 0, 1.2f, 2, 1.2f, 2, 0};
            u32 c[4] = {0xa8a49a, 0xa8a49a, 0xa8a49a, 0xa8a49a};
            mb_texture(mb, t_stone);
            mb_quad4(mb, q, uv, c);
            mb_texture(mb, 0);
            mb_quad(mb, v3(-hw, y1 - 0.8f, z0), v3(-hw, y0, z0), v3(-hw, y1, z1), v3(-hw, y1 - 0.8f, z1), 0x8a867c, 0.7f);
            mb_quad(mb, v3(hw, y1 - 0.8f, z1), v3(hw, y1, z1), v3(hw, y0, z0), v3(hw, y1 - 0.8f, z0), 0x8a867c, 0.8f);
            cquad(q[0], q[1], q[2], q[3], S_ROAD);
        }
    }
    add_post(v3(0, by + 0.15f, 8), 0, -1, POST_WINDMAN, shop_group(), 0);
    customers(CUST_WIND, -Z, 0.0f, 1.0f, 0.0f, 8.0f);
}

/* The jetpack shop: the town house at ~(-1764, -41), beside the clothes shop - the jetpack (PU_JET) on a pedestal with its price
 * (World.gshop_*: {X} by it buys), a clerk behind the counter, and a huge jetpack on the roof, known from far off without reading. */
#define JET_PRICE 35
static f32 g_jet_lx = 1e9f, g_jet_lz = 1e9f; /* the site (local), set by worldgen */
static void big_jetpack(MeshBuilder *mb, f32 x, f32 y, f32 z, f32 k) { /* seen from -z; y: the flames' tips */
    for (int s = -1; s <= 1; s += 2) {
        f32 tx = x + s * 3.3f * k;
        sh_rod(mb, v3(tx, y, z), v3(tx, y + 4.6f * k, z), 0.1f * k, 1.7f * k, 8, 0xD9702B, 0);        /* the flame, a yellow one in front of it */
        sh_rod(mb, v3(tx, y + 1.8f * k, z - 0.9f * k), v3(tx, y + 4.6f * k, z - 0.9f * k), 0.1f * k, 1.0f * k, 6, 0xD9A52B, 0);
        sh_rod(mb, v3(tx, y + 4.6f * k, z), v3(tx, y + 6.6f * k, z), 2.3f * k, 1.4f * k, 10, 0x4A4D50, 1); /* nozzle */
        sh_rod(mb, v3(tx, y + 6.6f * k, z), v3(tx, y + 15.0f * k, z), 2.6f * k, 2.6f * k, 12, 0xE8E6DC, 1); /* tank, red band and nose */
        sh_rod(mb, v3(tx, y + 11.6f * k, z), v3(tx, y + 12.8f * k, z), 2.7f * k, 2.7f * k, 12, 0xA8261C, 1);
        sh_rod(mb, v3(tx, y + 15.0f * k, z), v3(tx, y + 18.4f * k, z), 2.6f * k, 0.5f * k, 12, 0xA8261C, 1);
    }
    mb_box(mb, v3(x - 2.4f * k, y + 7.6f * k, z - 0.9f * k), v3(x + 2.4f * k, y + 14.0f * k, z + 1.6f * k), 0x4A4D50); /* the plate between them */
    mb_box(mb, v3(x - 1.1f * k, y + 9.4f * k, z - 1.5f * k), v3(x + 1.1f * k, y + 12.0f * k, z - 0.8f * k), 0x24508C);
}
static void jet_shop(MeshBuilder *mb, u32 rgb) {
    const f32 X = 16, Z = 11, H = 11, T = 0.8f, D = 4.0f;
    f32 by = g_by;
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(D, by, -Z), v3(X, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-D, by + 8.5f, -Z), v3(D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z - T), v3(X, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-X + T, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, -Z), v3(X, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_stone, v3(-X - 1, by + H, -Z - 1), v3(X + 1, by + H + 1.2f, Z + 1), 0xC8C6BC, 9.6f); /* the flat roof */
    store_front(mb, X, Z, D, by, H, NULL, -1, 0, 0xE4E0D2, 0xA8261C, 0xE4E0D2, 0x4A4D50, 0);
    mb_texture(mb, t_planks);
    mb_box_tiled(mb, v3(-X + T, by, -Z + T), v3(X - T, by + 0.15f, Z - T), 0xffffff, 8.0f);
    mb_texture(mb, 0);
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, Z), v3(-X, by + H - 0.05f, Z), 0xE4E0D2, 0.7f);
    solid(mb, v3(0, 0, 0), t_planks, v3(4, by, 3), v3(13, by + 3.2f, 5.5f), 0xB08A60, 8.0f); /* the counter, the clerk on a stool behind it */
    mb_box(mb, v3(3.8f, by + 3.2f, 2.8f), v3(13.2f, by + 3.5f, 5.7f), 0xA8261C);
    mb_box(mb, v3(10.4f, by + 3.5f, 3.4f), v3(12.2f, by + 4.8f, 4.8f), 0x4A4D50); /* the till */
    turned_at(mb, v3(8.5f, by, 8.0f), 8, 0.9f, 0.7f, 1.6f, 0x4A4D50, 1);
    add_post(v3(8.5f, by + 1.8f, 8.0f), 0, -1, POST_SEAT, shop_group(), 0);
    { /* the pedestal: a grey drum with a red rim, the price on its front */
        const f32 px = -6.5f, pz = 2.0f;
        sh_rod(mb, v3(px, by, pz), v3(px, by + 2.4f, pz), 2.3f, 2.1f, 12, 0x8C8E8C, 0);
        sh_rod(mb, v3(px, by + 2.4f, pz), v3(px, by + 2.8f, pz), 2.4f, 2.4f, 12, 0xA8261C, 1);
        cbox(v3(px - 1.8f, by, pz - 1.8f), v3(px + 1.8f, by + 2.8f, pz + 1.8f));
        mb_box(mb, v3(px - 1.9f, by + 0.4f, pz - 2.5f), v3(px + 1.9f, by + 2.2f, pz - 2.3f), 0x1c1c22);
        mb_box(mb, v3(px + 0.4f, by + 0.7f, pz - 2.58f), v3(px + 1.6f, by + 1.9f, pz - 2.5f), 0xD9A52B); /* (read from -z: x mirrored) */
        sign_letters(mb, "35", px - 0.8f, by + 0.8f, pz - 2.5f, 0.24f, 0xD9A52B);
        if (g_cxf && g_w->ngshop < MAX_GSHOP) {
            int n = g_w->ngshop++;
            g_w->gshop_p[n] = m4_point(g_cxf, v3(px, by + 5.6f, pz));
            g_w->jet_desk = m4_point(g_cxf, v3(8.5f, by + 2.0f, 2.0f));
            g_w->gshop_wpn[n] = 109, g_w->gshop_price[n] = JET_PRICE; /* (100 + PU_JET) */
        }
    }
    for (int k = 0; k < 3; k++) { /* fuel drums along the wall */
        f32 x = -13.0f + k * 3.4f;
        sh_rod(mb, v3(x, by, Z - 2.8f), v3(x, by + 3.6f, Z - 2.8f), 1.4f, 1.4f, 10, k == 1 ? 0xA8261C : 0x24508C, 1);
        sh_rod(mb, v3(x, by + 1.6f, Z - 2.8f), v3(x, by + 2.0f, Z - 2.8f), 1.5f, 1.5f, 10, 0xE4E0D2, 0);
    }
    cbox(v3(-14.4f, by, Z - 4.2f), v3(-4.8f, by + 3.6f, Z - T));
    { /* the big one on the roof, on a dark stand */
        f32 y0 = by + H + 1.2f;
        for (int s = -1; s <= 1; s += 2) mb_box(mb, v3(s * 1.5f - 0.4f, y0, 0.6f), v3(s * 1.5f + 0.4f, y0 + 9.6f, 1.6f), 0x3A3C3E);
        big_jetpack(mb, 0, y0 + 0.6f, 0, 1.05f);
        cbox(v3(-6.4f, y0, -2.8f), v3(6.4f, y0 + 18.0f, 2.8f));
    }
    { /* a stone ramp from the ground up to the door */
        f32 z0 = -Z - 1.0f, z1 = -Z - 6.5f, y0 = by + 0.12f, y1 = MIN(site_ground(0, z1), y0) - 0.05f, hw = D + 1.0f;
        if (y0 - y1 > 0.1f) {
            Vec3 q[4] = {v3(-hw, y1, z1), v3(-hw, y0, z0), v3(hw, y0, z0), v3(hw, y1, z1)};
            f32 uv[8] = {0, 0, 0, 1.2f, 2, 1.2f, 2, 0};
            u32 c[4] = {0xa8a49a, 0xa8a49a, 0xa8a49a, 0xa8a49a};
            mb_texture(mb, t_stone);
            mb_quad4(mb, q, uv, c);
            mb_texture(mb, 0);
            mb_quad(mb, v3(-hw, y1 - 0.8f, z0), v3(-hw, y0, z0), v3(-hw, y1, z1), v3(-hw, y1 - 0.8f, z1), 0x8a867c, 0.7f);
            mb_quad(mb, v3(hw, y1 - 0.8f, z1), v3(hw, y1, z1), v3(hw, y0, z0), v3(hw, y1 - 0.8f, z0), 0x8a867c, 0.8f);
            cquad(q[0], q[1], q[2], q[3], S_ROAD);
        }
    }
}

/* 16-12: Radio Bricks' studio - the town house at ~(-1773, -456). A hollow ground floor with a door to the street, the
 * host at a desk with a microphone (ON AIR over him), monitor speakers, two technicians at computers in the back corners, foam on
 * the walls, RADIO KLODS on the roof and an antenna mast. The microphone, speakers and computers are breakable props; a steel grate
 * over the door and planks over the windows are the barricade (hidden until the second time, game/radiostation.c). */
static f32 g_radio_lx = 1e9f, g_radio_lz = 1e9f; /* the site (local), set by worldgen */
/* 16-12: the gun shop - a town house you walk into (the door at -z, like Radio Bricks): every weapon on two display
 * tables facing the door, a gold price sign on the table's front under each (the game draws the weapons, World.gshop_*), a clerk
 * behind a supermarket checkout by the door. Walk up to a weapon and press X: bought (combat_gunshop_buy). */
static f32 g_gshop_lx = 1e9f, g_gshop_lz = 1e9f; /* the site (local), set by worldgen */
static f32 g_pushop_lx = 1e9f, g_pushop_lz = 1e9f; /* 20-12: the old shop at ~(-2006, 197) is the power-up shop */
static f32 g_gshop2_lx = 1e9f, g_gshop2_lz = 1e9f; /* 20-12: the old shop at ~(-2066, 258) is a second gun shop */
static f32 g_gshop3_lx = 1e9f, g_gshop3_lz = 1e9f; /* 22-12: the town house at ~(-1378, 88) is a third */
static f32 g_pol_lx, g_pol_lz; /* 18-12: the police station's site (gen/police.c) */
static f32 g_gym_lx, g_gym_lz; /* 18-12: PIRATFITNESS (gen/fitness.c) */
static f32 g_bank_lx, g_bank_lz; /* 19-12: Rødskæg Bank (gen/bank.c) */
static void bank(MeshBuilder *mb);
static void crusher_yard(MeshBuilder *mb); /* 21-12: gen/crusher.c */
static f32 g_crush_lx = 1e9f, g_crush_lz = 1e9f; /* 21-12: the hideout that is the car crusher (local) */
static f32 g_kg_lx, g_kg_lz; /* 19-12: Rødskæg Børnehave (gen/kindergarten.c) */
static f32 g_statue_lx, g_statue_lz; /* 20-12: the gold statue's plinth (gen/statue.c) */
static void statue_plinth(MeshBuilder *mb);
static void kindergarten(MeshBuilder *mb);
static void fitness(MeshBuilder *mb);
static void police_station(MeshBuilder *mb);
static const struct { u8 wpn, price; } k_gshop[NGUN_WARES] = GUN_WARES;
/* 16-12: MC PIRAT - a burger bar (a town house you walk into, door at -z): red and yellow, a big burger on the roof
 * and the name on the roof and the front, a counter at the back with the seller (sitting behind it) and a menu board, four
 * tables with people sitting at them. In front of the counter: X buys a burger (1 gold) - burger.c */
static f32 g_burger_lx = 1e9f, g_burger_lz = 1e9f; /* the site (local), set by worldgen */
/* 16-12: the corner house at ~(-1974, -33) is gone - a low grey concrete platform with a ramp at each end, and on
 * two steel legs a huge billboard (the board itself with its text is signboard.c's board 1: World.bill_*, lit at night) */
static f32 g_bill_lx = 1e9f, g_bill_lz = 1e9f;
static void bill_ramp(MeshBuilder *mb, f32 x0, f32 x1, f32 y0, f32 y1, f32 hz) { /* along x, from (x0, y0) up to (x1, y1) */
    const u32 CON = 0xA4A4A0;
    Vec3 p[4] = {v3(x0, y0, -hz), v3(x0, y0, hz), v3(x1, y1, hz), v3(x1, y1, -hz)};
    if (x1 < x0) { Vec3 q = p[1]; p[1] = p[3], p[3] = q; }
    mb_quad(mb, p[0], p[1], p[2], p[3], CON, 1.0f);
    for (int sd = -1; sd <= 1; sd += 2) { /* the sides down into the ground */
        Vec3 a = v3(x0, y0 - 3.0f, sd * hz), b = v3(x0, y0, sd * hz), c = v3(x1, y1, sd * hz), d = v3(x1, y1 - 3.0f, sd * hz);
        if ((sd > 0) == (x1 > x0)) mb_quad(mb, a, b, c, d, 0x84847f, 0.9f);
        else mb_quad(mb, d, c, b, a, 0x84847f, 0.9f);
    }
    for (f32 t = 0.0f; t < 0.99f; t += 0.2f) { /* yellow and black stripes across it (a proper ramp) */
        f32 xa = x0 + (x1 - x0) * t, xb = x0 + (x1 - x0) * (t + 0.1f), ya = y0 + (y1 - y0) * t + 0.03f, yb = y0 + (y1 - y0) * (t + 0.1f) + 0.03f;
        Vec3 q[4] = {v3(xa, ya, -hz), v3(xa, ya, hz), v3(xb, yb, hz), v3(xb, yb, -hz)};
        if (x1 < x0) { Vec3 r = q[1]; q[1] = q[3], q[3] = r; }
        mb_quad(mb, q[0], q[1], q[2], q[3], 0xD9A52B, 1.0f);
    }
    cquad(p[0], p[1], p[2], p[3], S_ROAD);
}
static void billboard(MeshBuilder *mb) {
    const f32 X = 12.0f, Z = 7.0f, PH = 1.1f, RL = 6.0f, RW = 3.2f;
    const f32 by = g_by, top = by + PH, bb = top + 8.0f; /* the board's bottom */
    const u32 CON = 0xA4A4A0, STEEL = 0x50545c;
    mb_box(mb, v3(-X, by - 10.0f, -Z), v3(X, top, Z), CON); /* the platform (down into the ground: slopes) */
    for (int k = 0; k < 4; k++) { /* a darker kerb round the top */
        f32 x0 = k == 1 ? X - 0.5f : -X, x1 = k == 0 ? -X + 0.5f : X, z0 = k == 3 ? Z - 0.5f : -Z, z1 = k == 2 ? -Z + 0.5f : Z;
        mb_box(mb, v3(x0, top, z0), v3(x1, top + 0.12f, z1), 0x7c7c78);
    }
    cbox(v3(-X, by - 10.0f, -Z), v3(X, top, Z));
    cquad(v3(-X, top + 0.01f, -Z), v3(-X, top + 0.01f, Z), v3(X, top + 0.01f, Z), v3(X, top + 0.01f, -Z), S_ROAD);
    bill_ramp(mb, -X - RL, -X, by, top, RW); /* a ramp at each end */
    bill_ramp(mb, X + RL, X, by, top, RW);
    for (int sd = -1; sd <= 1; sd += 2) { /* two steel legs with cross braces */
        f32 x = sd * 7.0f;
        mb_box(mb, v3(x - 0.5f, top, -0.5f), v3(x + 0.5f, bb + 0.2f, 0.5f), STEEL);
        mb_box(mb, v3(x - 1.2f, top, -1.2f), v3(x + 1.2f, top + 0.5f, 1.2f), 0x3a3c42); /* (foot plate) */
        cbox(v3(x - 0.5f, top, -0.5f), v3(x + 0.5f, bb, 0.5f));
    }
    for (f32 y = top + 1.5f; y < bb - 1.0f; y += 3.0f) mb_box(mb, v3(-7.0f, y, -0.25f), v3(7.0f, y + 0.4f, 0.25f), STEEL);
    const f32 bt = bb + 11.6f; /* the board's top (with its frame) */
    for (int sd = -1; sd <= 1; sd += 2) { /* a catwalk under the board; 3 lamps on arms over the top shining down on it, both sides */
        mb_box(mb, v3(-12.0f, bb - 0.9f, sd > 0 ? 0.6f : -2.2f), v3(12.0f, bb - 0.7f, sd > 0 ? 2.2f : -0.6f), 0x3a3c42);
        for (int k = 0; k < 3; k++) {
            f32 x = -8.0f + k * 8.0f, z = sd * 3.0f;
            mb_box(mb, v3(x - 0.15f, bt, -0.15f), v3(x + 0.15f, bt + 1.2f, 0.15f), STEEL);
            mb_box(mb, v3(x - 0.12f, bt + 1.0f, sd > 0 ? 0.0f : z), v3(x + 0.12f, bt + 1.25f, sd > 0 ? z : 0.0f), STEEL);
            mb_box(mb, v3(x - 0.7f, bt + 0.6f, z - 0.35f), v3(x + 0.7f, bt + 1.1f, z + 0.35f), 0x2a2a30);
            mb_box(mb, v3(x - 0.55f, bt + 0.52f, z - 0.25f), v3(x + 0.55f, bt + 0.6f, z + 0.25f), 0xfff4c0);
            g_w->bill_lamp[(sd > 0) * 3 + k] = m4_point(g_cxf, v3(x, bt + 0.4f, z));
        }
    }
    g_w->bill_at = m4_point(g_cxf, v3(0, bb, 0));
    g_w->bill_p = m4_point(g_cxf, v3(0, top, 0));
    g_w->bill_yaw = atan2f(-g_cxf->m[2], g_cxf->m[0]);
    if (g_cxf->m[8] * 0.81f - g_cxf->m[10] * 0.59f < 0) g_w->bill_yaw += 3.14159265f; /* (the board's front - its text - to the street corner) */
    g_w->bill_on = 1;
}
static void big_burger(MeshBuilder *mb, f32 x, f32 y, f32 z, f32 r) { /* bottom at y, r = half width */
    sh_burger(mb, v3(x, y, z), r);
}
static void big_taco(MeshBuilder *mb, f32 x, f32 y, f32 z, f32 r) { /* standing on its fold (bottom at y), r = half its length */
    pic_puff(mb, PIC_TACO, v3(x, y + r * 0.52f, z), v3(-r, 0, 0), v3(0, r * 0.52f, 0), r * 0.3f, 2, 0xFFFFFF);
}
/* what makes an open kiosk more than a box: a round post with foot and collar at every corner, log ends under the roof's edge, a round
 * front edge on the counter */
static void kiosk_frame(MeshBuilder *mb, f32 X, f32 Z0, f32 Z1, f32 by, f32 H, u32 post, u32 trim) {
    for (int c = 0; c < 4; c++) {
        f32 x = c & 1 ? X + 0.05f : -X - 0.05f, z = c & 2 ? Z1 + 0.05f : Z0 - 0.05f;
        turned_at(mb, v3(x, by, z), 8, 0.8f, 0.52f, 0.7f, trim, 0), turned_at(mb, v3(x, by + 0.7f, z), 8, 0.52f, 0.44f, H - 1.3f, post, 0);
        turned_at(mb, v3(x, by + H - 0.75f, z), 8, 0.48f, 0.8f, 0.75f, trim, 0);
    }
    for (int k = 0; k < 4; k++) { /* the logs that carry the roof, out through both side walls */
        f32 z = Z0 + 1.6f + (Z1 - Z0 - 2.4f) * (f32)k / 3.0f;
        for (int s = -1; s <= 1; s += 2) rod(mb, v3(s * (X - 0.2f), by + H - 0.45f, z), v3(s * (X + 1.15f), by + H - 0.5f, z), 0.36f, 0.32f, 7, post);
    }
    rod(mb, v3(-X, by + 3.12f, Z0 - 0.5f), v3(X, by + 3.12f, Z0 - 0.5f), 0.22f, 0.22f, 6, post);
}
/* a signboard cut to an outline (n convex points x, y anticlockwise round 0, 0): a frame and, a little smaller, the board on its front (-z) */
static void cut_board(MeshBuilder *mb, const f32 (*o)[2], int n, f32 cy, f32 z0, f32 z1, f32 edge, u32 frame, u32 board) {
    f32 a[8][2], b[8][2];
    for (int k = 0; k < n; k++) {
        f32 l = sqrtf(o[k][0] * o[k][0] + o[k][1] * o[k][1]);
        a[k][0] = b[k][0] = o[k][0], a[k][1] = o[k][1] + cy;
        b[k][0] -= o[k][0] / l * edge, b[k][1] = o[k][1] * (1.0f - edge / l * 1.6f) + cy;
    }
    sh_prof(mb, (const f32 (*)[2])a, n, z0, z1, frame, 0), sh_prof(mb, (const f32 (*)[2])b, n, z0 - 0.1f, z0, board, 0);
}
static void taco_cactus(MeshBuilder *mb, f32 x, f32 y, f32 z, f32 h) { /* in a clay pot */
    const f32 q = h - 1.35f, r[7] = {0.42f, 0.56f, 0.62f, 0.6f, 0.52f, 0.34f, 0.04f}, t[7] = {0, q * 0.25f, q * 0.55f, q * 0.8f, q * 0.91f, q * 0.97f, q};
    static const f32 ar[6] = {0.12f, 0.3f, 0.36f, 0.34f, 0.24f, 0.03f};
    mb_plain_kind(PLAIN_STONE); /* the clay pot: a body, a thick rim, earth */
    turned_at(mb, v3(x, y, z), 10, 0.62f, 0.9f, 1.15f, 0xB0623A, 0);
    turned_at(mb, v3(x, y + 1.1f, z), 10, 0.98f, 1.04f, 0.35f, 0xC07448, 0), turned_at(mb, v3(x, y + 1.3f, z), 10, 0.96f, 0.9f, 0.05f, 0x4A3424, 1);
    mb_plain_kind(-1);
    pic_turn(mb, PIC_CACTUS, v3(x, y + 1.3f, z), 10, r, t, 7, 1.0f, 0xFFFFFF);
    for (int d = -1; d <= 1; d += 2) { /* an arm on each side: out of the trunk, a round elbow, up */
        f32 a = h * (d > 0 ? 0.48f : 0.6f), l = h * (d > 0 ? 0.38f : 0.34f), ay[6] = {-0.32f, -0.1f, 0.3f, l * 0.75f, l * 0.94f, l};
        mb_plain_kind(PLAIN_CLOTH), rod(mb, v3(x + 0.4f * d, y + a - 0.12f, z), v3(x + 1.2f * d, y + a + 0.02f, z), 0.26f, 0.31f, 8, 0x5E8A48), mb_plain_kind(-1);
        pic_turn(mb, PIC_CACTUS, v3(x + 1.24f * d, y + a, z), 8, ar, ay, 6, 1.0f, 0xF0F0F0);
    }
    for (int k = 0; k < 5; k++) { /* a flower on top */
        f32 a = 1.2566f * k;
        sh_ball(mb, v3(x + cosf(a) * 0.17f, y + h + 0.12f, z + sinf(a) * 0.17f), 0.13f, 0.08f, 5, 0xD070A0);
    }
    cbox(v3(x - 0.9f, y, z - 0.9f), v3(x + 0.9f, y + h, z + 0.9f));
}
/* the SPICY TACO stand: an open kiosk with a counter to the street, a striped awning, a giant taco on its roof, cactuses. The queue
 * stands along the counter (World.taco_*, taco.c) */
static f32 g_taco_lx = 1e9f, g_taco_lz = 1e9f; /* the site (local), set by worldgen */
static void taco_stand(MeshBuilder *mb) {
    const f32 X = 10.0f, Z0 = -1.0f, Z1 = 8.0f, H = 9.5f, T = 0.7f;
    const u32 WALL = 0xF29A2E, RED = 0xA8261C, GRN = 0x2A8A3A;
    f32 by = g_by + 0.12f;
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z1 - T), v3(X, by + H, Z1), WALL, 8.0f); /* the back and the sides, open to the street */
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z0), v3(-X + T, by + H, Z1 - T), WALL, 8.0f);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, Z0), v3(X, by + H, Z1 - T), WALL, 8.0f);
    solid(mb, v3(0, 0, 0), t_house, v3(-X + T, by, Z0), v3(X - T, by + 3.0f, Z0 + 1.6f), RED, 8.0f); /* the counter */
    mb_box(mb, v3(-X, by + 3.0f, Z0 - 0.5f), v3(X, by + 3.3f, Z0 + 1.9f), 0xD9A52B);
    mb_plain_kind(PLAIN_STONE); /* a band of glazed tiles, two rows */
    for (int k = 0; k < 40; k++) {
        f32 x = -X + T + (f32)(k / 2) * 0.93f, y = by + 0.9f + 0.85f * (f32)(k & 1);
        static const u32 tile[4] = {0xE8E6DC, 0x2A8A3A, 0xD9A52B, 0xE8E6DC};
        face_box(mb, 4, v3(x + 0.04f, y, Z0 - 0.07f), v3(x + 0.89f, y + 0.8f, Z0), tile[(k / 2 + 2 * (k & 1)) & 3]);
    }
    mb_plain_kind(-1);
    solid(mb, v3(0, 0, 0), t_house, v3(-X - 0.6f, by + H, Z0 - 0.6f), v3(X + 0.6f, by + H + 0.6f, Z1 + 0.6f), 0x9a5a28, 8.0f);
    static const u32 cloth_c[3] = {0x2A8A3A, 0xE8E6DC, 0xA8261C};
    awning(mb, v3(-X - 0.6f, by + H, Z0 - 0.6f), v3(2 * X + 1.2f, 0, 0), v3(0, -1.5f, -4.0f), 11, cloth_c, 3);
    static const f32 arch[7][2] = {{-10.0f, -2.5f}, {10.0f, -2.5f}, {10.6f, 1.2f}, {6.2f, 2.5f}, {0.0f, 3.1f}, {-6.2f, 2.5f}, {-10.6f, 1.2f}};
    kiosk_frame(mb, X, Z0, Z1, by, H, 0x7E5A34, 0xC07848);
    cut_board(mb, arch, 7, by + H + 3.1f, Z0 - 0.35f, Z0 + 0.15f, 0.4f, GRN, 0xD9A52B); /* the name on the roof's edge, the taco over it */
    sign_letters(mb, "SPICY TACO", 0.0f, by + H + 1.45f, Z0 - 0.45f, 0.44f, RED);
    big_taco(mb, 0.0f, by + H + 0.6f, 4.2f, 6.2f);
    for (int k = 0; k < 2; k++) mb_box(mb, v3(-3.0f + k * 5.4f, by + H + 0.6f, 3.0f), v3(-2.4f + k * 5.4f, by + H + 2.2f, 5.4f), 0x5a3418); /* (what it rests in) */
    for (int k = 0; k < 4; k++) { /* on the counter: tacos on plates, two bottles of sauce */
        f32 x = 0.3f + k * 2.3f;
        turned_at(mb, v3(x, by + 3.3f, Z0 + 0.6f), 10, 0.55f, 0.95f, 0.14f, 0xE8E6DC, 1), big_taco(mb, x, by + 3.42f, Z0 + 0.6f, 0.95f);
    }
    for (int k = 0; k < 2; k++) pic_puff(mb, PIC_SAUCE, v3(-8.0f + k * 1.1f, by + 4.2f, Z0 + 0.5f + 0.3f * k), v3(-0.45f, 0, 0), v3(0, 0.9f, 0), 0.3f, 2, k ? 0xC8E0A0 : 0xFFFFFF);
    mb_box(mb, v3(-7.0f, by + 5.0f, Z1 - T - 0.12f), v3(7.0f, by + 8.0f, Z1 - T), 0x5E3F26); /* a board with bunches of dried chillies */
    for (int k = 0; k < 6; k++) pic_puff(mb, PIC_CHILLI, v3(-5.6f + k * 2.24f, by + 6.4f, Z1 - T - 0.3f), v3(-0.8f, 0, 0), v3(0, 1.6f, 0), 0.25f, 1, 0xFFFFFF);
    taco_cactus(mb, -13.2f, by, 1.0f, 5.6f), taco_cactus(mb, 13.2f, by, 1.0f, 6.6f);
    add_post(v3(-6.0f, by, Z0 + 3.6f), 0, -1, POST_CUSTOMER, shop_group(), 0); /* he who sells them */
    if (g_cxf) {
        g_w->taco_p = m4_point(g_cxf, v3(-6.0f, by, Z0 - 2.4f));
        g_w->taco_q = v3_sub(m4_point(g_cxf, v3(-5.0f, by, Z0 - 2.4f)), g_w->taco_p);
        g_w->taco_on = 1;
        if (plat_getenv("BRW_SITES")) LOG("taco stand: buy at %.1f %.1f %.1f, the queue goes %.2f %.2f", g_w->taco_p.x, g_w->taco_p.y, g_w->taco_p.z, g_w->taco_q.x, g_w->taco_q.z);
    }
}
/* the ROTTEN FISH stand: a crooked shed of sea-green boards with a counter to the street, a huge sign with a dead red fish on its
 * roof, more of them on the counter and in barrels. The queue stands along the counter (World.fish_*, fish.c) */
static void dead_fish(MeshBuilder *mb, f32 x, f32 y, f32 z, f32 r, int up) { /* r = half its length; up: tail up, out of a barrel */
    if (up) pic_puff(mb, PIC_RED_FISH, v3(x, y, z), v3(0, r, 0), v3(r * 0.5f, 0, 0), r * 0.26f, 2, 0xF0F4D8);
    else pic_puff(mb, PIC_RED_FISH, v3(x, y + r * 0.46f, z), v3(-r, 0, 0), v3(0, r * 0.5f, 0), r * 0.26f, 2, 0xF0F4D8);
}
static f32 g_fish_lx = 1e9f, g_fish_lz = 1e9f; /* the site (local), set by worldgen */
static void fish_stand(MeshBuilder *mb) {
    const f32 X = 10.0f, Z0 = -1.0f, Z1 = 8.0f, H = 9.5f, T = 0.7f;
    const u32 WALL = 0x4f8f86, DARK = 0x2f5a58, WOOD = 0x6a4a2a, RED = 0xA8261C;
    f32 by = g_by + 0.12f;
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z1 - T), v3(X, by + H, Z1), WALL, 8.0f); /* the back and the sides, open to the street */
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z0), v3(-X + T, by + H, Z1 - T), WALL, 8.0f);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, Z0), v3(X, by + H, Z1 - T), WALL, 8.0f);
    solid(mb, v3(0, 0, 0), t_house, v3(-X + T, by, Z0), v3(X - T, by + 3.0f, Z0 + 1.6f), DARK, 8.0f); /* the counter, ice on it */
    mb_box(mb, v3(-X, by + 3.0f, Z0 - 0.5f), v3(X, by + 3.3f, Z0 + 1.9f), WOOD);
    mb_box(mb, v3(-3.2f, by + 3.3f, Z0 - 0.3f), v3(X - 1.0f, by + 3.5f, Z0 + 1.75f), 0x8C8E8C); /* a tray of crushed ice */
    for (int k = 0; k < 4; k++) {
        f32 xa = -3.0f + 3.0f * k, xb = xa + 2.95f;
        Vec3 ice[4] = {v3(xb, by + 3.8f, Z0 + 1.7f), v3(xb, by + 3.52f, Z0 - 0.25f), v3(xa, by + 3.52f, Z0 - 0.25f), v3(xa, by + 3.8f, Z0 + 1.7f)};
        pic_quad(mb, PIC_ICE, ice, 0, k & 1 ? 0.35f : 0.0f, 1, k & 1 ? 1.0f : 0.65f, 0xF0F8F0, 1.0f, 0);
    }
    solid(mb, v3(0, 0, 0), t_house, v3(-X - 0.6f, by + H, Z0 - 0.6f), v3(X + 0.6f, by + H + 0.6f, Z1 + 0.6f), WOOD, 8.0f);
    static const u32 cloth_c[2] = {0x4f8f86, 0xE4E8DC};
    awning(mb, v3(-X - 0.6f, by + H, Z0 - 0.6f), v3(2 * X + 1.2f, 0, 0), v3(0, -1.5f, -4.0f), 11, cloth_c, 2);
    for (int k = 0; k < 4; k++) { /* slime dripping off its front edge, every piece another length */
        f32 xa = -X - 0.6f + k * 5.3f, xb = xa + 5.3f, y = by + H - 1.35f, l = k & 1 ? 2.3f : 3.0f, z = Z0 - 4.72f;
        Vec3 s[4] = {v3(xb, y, z), v3(xb, y - l, z), v3(xa, y - l, z), v3(xa, y, z)};
        pic_quad(mb, PIC_SLIME, s, k & 1 ? 1.0f : 0.0f, 0, k & 1 ? 0.0f : 1.0f, 1, 0xFFFFFF, 0.95f, 1);
    }
    f32 sy = by + H + 0.6f; /* the huge sign: the fish over its name */
    static const f32 crooked[6][2] = {{-11.5f, -7.5f}, {11.1f, -7.2f}, {11.8f, 6.3f}, {4.2f, 7.8f}, {-6.0f, 7.4f}, {-11.2f, 6.6f}};
    kiosk_frame(mb, X, Z0, Z1, by, H, WOOD, 0x4A3826);
    for (int s = -1; s <= 1; s += 2) { /* two spars behind it, braced back to the roof */
        rod(mb, v3(s * 8.0f, sy - 0.2f, Z0 + 0.75f), v3(s * 7.6f, sy + 14.2f, Z0 + 0.7f), 0.5f, 0.34f, 7, WOOD);
        rod(mb, v3(s * 7.8f, sy + 9.0f, Z0 + 0.8f), v3(s * 7.8f, sy, Z1 - 1.0f), 0.28f, 0.32f, 6, WOOD);
    }
    cut_board(mb, crooked, 6, sy + 7.8f, Z0 - 0.3f, Z0 + 0.3f, 0.45f, WOOD, 0xD8ECE4);
    art_decal(mb, ART_FISH, v3(0, sy + 9.6f, Z0 - 0.5f), v3(-1, 0, 0), 20.0f, 10.0f);
    sign_letters(mb, "ROTTEN FISH", 0.0f, sy + 1.5f, Z0 - 0.4f, 0.46f, RED);
    for (int k = 0; k < 4; k++) pic_puff(mb, PIC_RED_FISH, v3(-1.5f + k * 2.95f, by + 3.75f, Z0 + 0.55f), v3(-1.35f, 0, 0.12f * (f32)((k & 1) * 2 - 1)), v3(0, 0.3f, 0.62f), 0.36f, 1, 0xF0F4D8);
    for (int k = 0; k < 2; k++) { /* a barrel at either end, tails sticking out */
        f32 x = k ? 12.4f : -12.4f;
        barrel_at(mb, v3(x, by, 1.5f), 1.25f), cbox(v3(x - 1.4f, by, 0.1f), v3(x + 1.4f, by + 3.4f, 2.9f));
        dead_fish(mb, x - 0.45f, by + 3.9f, 1.1f, 1.3f, 1), dead_fish(mb, x + 0.5f, by + 3.6f, 1.9f, 1.3f, 1);
    }
    for (int k = 0; k < 3; k++) dead_fish(mb, -5.0f + k * 5.0f, by + 5.9f, Z1 - T - 0.35f, 1.7f, 0); /* on the wall */
    add_post(v3(-6.0f, by, Z0 + 3.6f), 0, -1, POST_CUSTOMER, shop_group(), 0); /* he who sells them */
    if (g_cxf) {
        g_w->fish_p = m4_point(g_cxf, v3(-6.0f, by, Z0 - 2.4f));
        g_w->fish_q = v3_sub(m4_point(g_cxf, v3(-5.0f, by, Z0 - 2.4f)), g_w->fish_p);
        g_w->fish_on = 1;
        if (plat_getenv("BRW_SITES")) LOG("fish stand: buy at %.1f %.1f %.1f, the queue goes %.2f %.2f", g_w->fish_p.x, g_w->fish_p.y, g_w->fish_p.z, g_w->fish_q.x, g_w->fish_q.z);
    }
}
static void burger_bar(MeshBuilder *mb, u32 rgb) {
    (void)rgb;
    const f32 X = 16, Z = 11, H = 15, T = 0.8f, D = 4.0f; /* (16-12: H 11 -> 15, the camera went through the roof) */
    const u32 RED = 0x9E2A1E, YEL = 0xD9A52B;
    f32 by = g_by;
    solid(mb, v3(0, 0, 0), 0, v3(-X, by, -Z), v3(-D, by + H, -Z + T), RED, H); /* red walls, an open door at -z */
    solid(mb, v3(0, 0, 0), 0, v3(D, by, -Z), v3(X, by + H, -Z + T), RED, H);
    solid(mb, v3(0, 0, 0), 0, v3(-D, by + 8.5f, -Z), v3(D, by + H, -Z + T), RED, H);
    solid(mb, v3(0, 0, 0), 0, v3(-X, by, Z - T), v3(X, by + H, Z), RED, H);
    solid(mb, v3(0, 0, 0), 0, v3(-X, by, -Z), v3(-X + T, by + H, Z), RED, H);
    solid(mb, v3(0, 0, 0), 0, v3(X - T, by, -Z), v3(X, by + H, Z), RED, H);
    for (int sd = -1; sd <= 1; sd += 2) {
        f32 x0 = sd < 0 ? -X + 2.6f : D + 1.6f, x1 = sd < 0 ? -D - 1.6f : X - 2.6f;
        front_window(mb, x0, x1, by + 2.3f, by + 7.0f, -Z, 0xE4E0D2, 0x6E1A14);
        front_awning(mb, x0 - 0.8f, x1 + 0.8f, by + 9.0f, -Z, 3.0f, 0xA8261C, 0xE4E0D2);
    }
    front_awning(mb, -D - 0.6f, D + 0.6f, by + 10.0f, -Z, 3.6f, 0xD9A52B, 0xE4E0D2);
    front_frame(mb, X, Z, by, H, 0xE4E0D2, 0xD9A52B);
    front_board(mb, "MC PIRATE", ART_BURGERS, 11.0f, by + 10.7f, by + 13.3f, -Z, 0x6E1A14, 0xE4E0D2, 0xD9A52B);
    solid(mb, v3(0, 0, 0), 0, v3(-X, by + H, -Z), v3(X, by + H + 0.5f, Z), 0x5a5a60, 1.0f);
    for (int sd = -1; sd <= 1; sd += 2) mb_box(mb, v3(sd * 11.0f - 0.4f, by + H + 0.5f, -Z + 1.6f), v3(sd * 11.0f + 0.4f, by + H + 3.0f, -Z + 2.4f), 0x2a2a30);
    mb_box(mb, v3(-15.0f, by + H + 3.0f, -Z + 1.6f), v3(15.0f, by + H + 8.5f, -Z + 2.4f), YEL);
    mb_box(mb, v3(-14.4f, by + H + 3.5f, -Z + 1.5f), v3(14.4f, by + H + 8.0f, -Z + 1.6f), RED);
    sign_letters(mb, "MC PIRATE", 0.0f, by + H + 4.4f, -Z + 1.5f, 0.6f, YEL);
    big_burger(mb, 0.0f, by + H + 8.5f, -Z + 2.0f, 2.6f); /* (on top of the sign: seen from the street) */
    /* inside: red and white floor tiles, a light ceiling, lamps */
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < 5; j++)
            mb_box(mb, v3(-X + T + i * 3.8f, by, -Z + T + j * 4.08f), v3(-X + T + (i + 1) * 3.8f, by + 0.15f, -Z + T + (j + 1) * 4.08f), (i + j) & 1 ? 0xE8E6DC : 0xA8261C);
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, Z), v3(-X, by + H - 0.05f, Z), 0xF4F0E0, 0.7f);
    for (int k = 0; k < 3; k++) mb_box(mb, v3(-10.0f + k * 10.0f - 2.0f, by + H - 0.4f, -1.0f), v3(-10.0f + k * 10.0f + 2.0f, by + H - 0.05f, 1.0f), 0xfff4d0);
    /* the counter at the back (yellow top, red front), the till, a menu board with burgers on the wall behind */
    mb_box(mb, v3(-8.0f, by, 4.6f), v3(8.0f, by + 2.9f, 6.4f), RED);
    mb_box(mb, v3(-8.2f, by + 2.9f, 4.4f), v3(8.2f, by + 3.15f, 6.6f), YEL);
    cbox(v3(-8.2f, by, 4.4f), v3(8.2f, by + 3.15f, 6.6f));
    mb_box(mb, v3(3.0f, by + 3.15f, 5.0f), v3(4.6f, by + 4.3f, 6.2f), 0x3a3a44);
    mb_box(mb, v3(3.2f, by + 4.3f, 5.2f), v3(4.4f, by + 5.0f, 5.5f), 0x40c060);
    big_burger(mb, -3.5f, by + 3.15f, 5.5f, 0.55f); /* (one ready on the counter) */
    mb_box(mb, v3(-6.4f, by + 5.3f, Z - T - 0.3f), v3(6.4f, by + 11.7f, Z - T), 0x1c1c22); /* 19-12: the menu board is a picture */
    art_decal(mb, ART_BURGER, v3(0.0f, by + 8.5f, Z - T - 0.34f), v3(-1, 0, 0), 12.0f, 6.0f);
    mb_box(mb, v3(-1.0f, by, 7.2f), v3(1.0f, by + 1.55f, 9.0f), 0x2a2a30); /* the seller's stool behind the counter */
    add_post(v3(0.0f, by + 1.8f, 8.1f), 0, -1, POST_SEAT, shop_group(), 0);
    g_w->burger_p = m4_point(g_cxf, v3(0.0f, by + 0.2f, 3.0f));
    g_w->burger_on = 1;
    customers(CUST_BURGER, -Z, 3.0f, 1.8f, 0.0f, 8.1f);
    /* four tables (yellow tops on a red leg) with two stools each - people sit there */
    static const f32 tc[4][2] = {{-10.5f, -6.0f}, {-10.5f, 0.5f}, {10.5f, -6.0f}, {10.5f, 0.5f}};
    for (int k = 0; k < 4; k++) {
        f32 cx = tc[k][0], cz = tc[k][1];
        mb_box(mb, v3(cx - 0.3f, by, cz - 0.3f), v3(cx + 0.3f, by + 2.4f, cz + 0.3f), RED);
        mb_box(mb, v3(cx - 1.6f, by + 2.4f, cz - 1.4f), v3(cx + 1.6f, by + 2.65f, cz + 1.4f), YEL);
        cbox(v3(cx - 1.6f, by, cz - 1.4f), v3(cx + 1.6f, by + 2.65f, cz + 1.4f));
        big_burger(mb, cx - 0.6f, by + 2.65f, cz, 0.4f);
        for (int sd = -1; sd <= 1; sd += 2) {
            f32 sx = cx + sd * 3.0f;
            mb_box(mb, v3(sx - 0.8f, by, cz - 0.8f), v3(sx + 0.8f, by + 1.55f, cz + 0.8f), 0x2a2a30);
            add_post(v3(sx, by + 1.8f, cz), (f32)-sd, 0, POST_SEAT, 1, 0); /* (facing the table; group 1 like the tavern's guests) */
        }
    }
    if (plat_getenv("BRW_SITES")) LOG("burger bar MC PIRAT: buy at %.1f %.1f %.1f", g_w->burger_p.x, g_w->burger_p.y, g_w->burger_p.z);
}
/* 20-12: the power-up shop is the gun shop's twin - the power-ups you otherwise only find (jump, speed, double ammo,
 * double health, giant) on the back table, 3 gold each (World.gshop_wpn = 100 + PU_*), a clerk at the checkout */
#define PUSHOP_PRICE 3
#define NPUSHOP 6
static const u8 k_pushop[NPUSHOP] = {1, 2, 3, 4, 5, 8}; /* (combat.h PU_JUMP, PU_SPEED, PU_AMMO, PU_METAL, PU_GIANT, PU_TORNADO) */
static void gun_shop(MeshBuilder *mb, u32 rgb, int pu) {
    const f32 X = 20, Z = 14, H = 19, T = 0.8f, D = 4.0f; /* (16-12: H 11 -> 15, the camera went through the roof; 17-12:
                                                          * bigger - 32x22x15 -> 40x28x19, the weapons further apart) */
    f32 by = g_by;
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-D, by + H, -Z + T), rgb, H); /* the walls, an open door at -z */
    solid(mb, v3(0, 0, 0), t_house, v3(D, by, -Z), v3(X, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-D, by + 8.5f, -Z), v3(D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z - T), v3(X, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-X + T, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, -Z), v3(X, by + H, Z), rgb, H);
    for (int sd = -1; sd <= 1; sd += 2) {
        f32 x0 = sd < 0 ? -X + 3.4f : D + 2, x1 = sd < 0 ? -D - 2 : X - 3.4f;
        front_window(mb, x0, x1, by + 2.4f, by + 8.0f, -Z, 0x5E3F26, 0x4A3220);
    }
    front_awning(mb, -D - 1.4f, D + 1.4f, by + 11.0f, -Z, 4.0f, pu ? 0x24508C : 0x2C6238, 0xE4E0D2);
    front_frame(mb, X, Z, by, H, 0x9A8E78, 0x5E3F26);
    front_board(mb, pu ? "POWER-UPS" : "BRICKS + BOOM", pu ? -1 : ART_WEAPONS, 13.0f, by + 11.9f, by + 15.3f, -Z, 0x1B1B1B, 0x5E3F26, 0xD9A52B);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by + H, -Z), v3(X, by + H + 0.5f, Z), 0x5a5a60, 1.0f); /* a flat roof */
    for (int sd = -1; sd <= 1; sd += 2) mb_box(mb, v3(sd * 11.0f - 0.4f, by + H + 0.5f, -Z + 1.6f), v3(sd * 11.0f + 0.4f, by + H + 3.0f, -Z + 2.4f), 0x2a2a30);
    mb_box(mb, v3(-15.0f, by + H + 3.0f, -Z + 1.6f), v3(15.0f, by + H + 8.5f, -Z + 2.4f), 0xA8261C); /* the roof sign: red, gold letters */
    mb_box(mb, v3(-14.4f, by + H + 3.5f, -Z + 1.5f), v3(14.4f, by + H + 8.0f, -Z + 1.6f), 0x8a1008);
    sign_letters(mb, pu ? "POWER-UPS" : "BRICKS + BOOM", 0.0f, by + H + 4.5f, -Z + 1.5f, 0.5f, 0xD9A52B);
    /* inside: a grey tiled floor, a ceiling, lamps */
    mb_box(mb, v3(-X + T, by, -Z + T), v3(X - T, by + 0.15f, Z - T), 0x8a8a90);
    door_ramp(mb, by, -Z - 1.0f, D + 1.0f); /* (17-12: the plinth's edge 1 in front of the door) */
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, Z), v3(-X, by + H - 0.05f, Z), 0xd0d0c8, 0.7f);
    for (int k = 0; k < 3; k++) mb_box(mb, v3(-12.0f + k * 12.0f - 2.0f, by + H - 0.4f, -1.0f), v3(-12.0f + k * 12.0f + 2.0f, by + H - 0.05f, 1.0f), 0xfff4d0);
    /* the two display tables (dark wood, red cloth on top) and the weapons on them */
    static const f32 tz[2][2] = {{9.0f, 11.7f}, {-0.6f, 2.0f}};
    static const f32 tx[2] = {17.5f, 15.0f};
    static const f32 tj[5] = {-12.0f, -5.6f, 5.3f, 9.2f, 13.0f}; /* the weapons on the front table's halves */
    const f32 AISLE = 3.2f;
    for (int t = 0; t < (pu ? 1 : 2); t++) {
        for (int h = 0; h < (t ? 2 : 1); h++) { /* the front table is two, with a way through to the back one in the middle, and round both ends */
            f32 xa = t && h ? AISLE : -tx[t], xb = t && !h ? -AISLE : tx[t];
            mb_box(mb, v3(xa, by, tz[t][0]), v3(xb, by + 2.8f, tz[t][1]), 0x5a3a20);
            mb_box(mb, v3(xa - 0.1f, by + 2.8f, tz[t][0] - 0.1f), v3(xb + 0.1f, by + 3.0f, tz[t][1] + 0.1f), 0x8a1a12);
            cbox(v3(xa, by, tz[t][0]), v3(xb, by + 3.0f, tz[t][1]));
        }
    }
    for (int i = 0; i < (pu ? NPUSHOP : 10) && g_cxf && g_w->ngshop < MAX_GSHOP; i++) { /* (20-12: appended - two shops; World is zeroed per island) */
        int t = pu || i < 5 ? 0 : 1, j = t ? i - 5 : i;
        f32 x = pu ? -14.5f + j * 5.8f : t ? tj[j] : -14.0f + j * 7.0f, z = (tz[t][0] + tz[t][1]) * 0.5f, zf = tz[t][0] - 0.02f;
        /* a gold price sign on the table's front: a coin and the price */
        mb_box(mb, v3(-x - 1.9f, by + 0.6f, zf - 0.12f), v3(-x + 1.9f, by + 2.4f, zf), 0x1c1c22);
        mb_box(mb, v3(-x + 0.4f, by + 0.9f, zf - 0.2f), v3(-x + 1.6f, by + 2.1f, zf - 0.12f), 0xD9A52B); /* (read from -z: x mirrored) */
        char tx2[8];
        snprintf(tx2, sizeof tx2, "%d", pu ? PUSHOP_PRICE : k_gshop[i].price);
        sign_letters(mb, tx2, -x - 0.6f, by + 1.0f, zf - 0.12f, 0.24f, 0xD9A52B);
        int n = g_w->ngshop++;
        g_w->gshop_p[n] = m4_point(g_cxf, v3(-x, by + 4.3f, z));
        g_w->gshop_wpn[n] = pu ? (u8)(100 + k_pushop[i]) : k_gshop[i].wpn;
        g_w->gshop_price[n] = pu ? PUSHOP_PRICE : k_gshop[i].price;
    }
    /* the supermarket checkout by the door (right of it, seen from outside): a counter with a black belt, the till; the clerk sits behind */
    const f32 kz = -3.0f; /* (17-12: the shop is 3 deeper - the checkout as near the door as before) */
    mb_box(mb, v3(-13.0f, by, -7.5f + kz), v3(-6.0f, by + 3.0f, -5.6f + kz), 0xe8e8e4);
    mb_box(mb, v3(-12.8f, by + 3.0f, -7.3f + kz), v3(-8.2f, by + 3.15f, -5.8f + kz), 0x1a1a1a);
    mb_box(mb, v3(-7.8f, by + 3.0f, -7.2f + kz), v3(-6.3f, by + 4.2f, -5.9f + kz), 0x3a3a44);
    mb_box(mb, v3(-7.6f, by + 4.2f, -7.0f + kz), v3(-6.5f, by + 5.0f, -6.6f + kz), 0x40c060);
    cbox(v3(-13.0f, by, -7.5f + kz), v3(-6.0f, by + 3.15f, -5.6f + kz));
    mb_box(mb, v3(-10.6f, by, -4.6f + kz), v3(-8.6f, by + 1.55f, -2.8f + kz), 0x2a2a30); /* his stool */
    add_post(v3(-9.6f, by + 1.8f, -3.7f + kz), 0, -1, POST_SEAT, shop_group(), 0);
    customers(pu ? CUST_POWER : CUST_GUN, -Z, 3.0f, pu ? 6.0f : -1.8f, -9.6f, -3.7f + kz);
    if (plat_getenv("BRW_SITES")) { Vec3 dc = m4_point(g_cxf, v3(0, by, -Z)), cc = m4_point(g_cxf, v3(0, by, 0));
        LOG("gun shop: %d weapons, last at %.0f %.1f %.0f; door %.1f %.1f %.1f, centre %.1f %.1f", g_w->ngshop, g_w->gshop_p[g_w->ngshop - 1].x, g_w->gshop_p[g_w->ngshop - 1].y, g_w->gshop_p[g_w->ngshop - 1].z, dc.x, dc.y, dc.z, cc.x, cc.z); }
}
/* a breakable prop at site-local (x, y, z), its front (-z in the model) turned to (fx, fz); the hit point is hity over y; an
 * optional collision box; returns its brk index (or -1). (Punches reach props whose p is < 2 over his feet, shots aim at p + 1.5) */
static int rs_prop(Model *m, f32 x, f32 y, f32 z, f32 fx, f32 fz, f32 hity, f32 r, Vec3 cb0, Vec3 cb1) {
    if (!m || !g_cxf || g_w->nbrk >= 1590 || g_w->ninst >= MAX_INST - 50) return -1;
    f32 dx = -fz, dz = fx; /* (the model's x axis; its -z goes to (fx, fz)) */
    Mat4 lx = {{dx, 0, dz, 0, 0, 1, 0, 0, -dz, 0, dx, 0, x, y, z, 1}};
    int k = g_w->nbrk;
    brk_begin();
    add_inst(m, m4_mul(g_cxf, &lx), m4_point(g_cxf, v3(x, y + hity - 1.5f, z)), 5.0f); /* (shots aim at p + 1.5) */
    if (cb1.y > cb0.y) cbox(cb0, cb1);
    brk_end(r);
    return g_w->nbrk > k ? k : -1;
}
static void radio_station(MeshBuilder *mb, u32 rgb, int fl) {
    const f32 X = 16, Z = 11, H = 11, T = 0.8f, D = 4.0f;
    f32 by = g_by;
    const Vec3 nob = v3(0, 0, 0);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(D, by, -Z), v3(X, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-D, by + 8.5f, -Z), v3(D, by + H, -Z + T), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z - T), v3(X, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-X + T, by + H, Z), rgb, H);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, -Z), v3(X, by + H, Z), rgb, H);
    for (int sd = -1; sd <= 1; sd += 2) { /* the windows (dark glass) and a blue awning over the door */
        f32 x0 = sd < 0 ? -X + 3 : D + 2, x1 = sd < 0 ? -D - 2 : X - 3;
        front_window(mb, x0, x1, by + 2.5f, by + 7.8f, -Z, 0x3A3C3E, 0x24508C);
    }
    front_awning(mb, -D - 1.0f, D + 1.0f, by + 10.0f, -Z, 3.4f, 0x24508C, 0xE4E0D2);
    front_frame(mb, X, Z, by, H, 0x8C8E8C, 0x24508C);
    /* inside: carpet, ceiling, foam on the walls */
    mb_box(mb, v3(-X + T, by, -Z + T), v3(X - T, by + 0.15f, Z - T), 0x3a3048);
    mb_quad(mb, v3(-X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, -Z), v3(X, by + H - 0.05f, Z), v3(-X, by + H - 0.05f, Z), 0x2a2a34, 0.7f);
    for (int k = 0; k < 10; k++) {
        f32 x = -X + T + 0.3f + k * 2.95f;
        mb_box(mb, v3(x, by + 4.5f, Z - T - 0.25f), v3(x + 2.6f, by + 10.4f, Z - T), (k & 1) ? 0x2a2a34 : 0x3a3a48);
    }
    for (int sd = -1; sd <= 1; sd += 2)
        for (int k = 0; k < 6; k++) {
            f32 z = -Z + T + 0.4f + k * 3.4f, xw = sd * (X - T);
            mb_box(mb, v3(sd < 0 ? xw : xw - 0.25f, by + 5.0f, z), v3(sd < 0 ? xw + 0.25f : xw, by + 10.4f, z + 3.0f), (k & 1) ? 0x3a3a48 : 0x2a2a34);
        }
    /* ON AIR over the host (red, white letters) */
    mb_box(mb, v3(-4.2f, by + 8.1f, Z - T - 0.55f), v3(4.2f, by + 10.3f, Z - T - 0.25f), 0xA8261C);
    sign_letters(mb, "ON AIR", 0.0f, by + 8.45f, Z - T - 0.55f, 0.3f, 0xE8E6DC);
    /* the host's desk (the door is at -z: he faces the door), a mixer, his chair */
    mb_box(mb, v3(-6.0f, by, 2.5f), v3(6.0f, by + 3.3f, 5.0f), 0x2a2a30);
    mb_box(mb, v3(-6.2f, by + 3.3f, 2.3f), v3(6.2f, by + 3.5f, 5.2f), 0x6a4a28);
    cbox(v3(-6.2f, by, 2.3f), v3(6.2f, by + 3.5f, 5.2f));
    mb_box(mb, v3(1.4f, by + 3.5f, 3.4f), v3(3.8f, by + 3.8f, 4.9f), 0x1c1c22);
    for (int k = 0; k < 6; k++) mb_box(mb, v3(1.6f + k * 0.35f, by + 3.8f, 3.7f + (k % 3) * 0.3f), v3(1.78f + k * 0.35f, by + 3.95f, 3.9f + (k % 3) * 0.3f), g_colors[k % 8]);
    mb_box(mb, v3(-1.0f, by + 1.55f, 6.2f), v3(1.0f, by + 1.85f, 7.8f), 0x1c1c22);
    mb_box(mb, v3(-1.0f, by + 1.85f, 7.8f), v3(1.0f, by + 4.4f, 8.1f), 0x1c1c22);
    mb_box(mb, v3(-0.15f, by, 6.85f), v3(0.15f, by + 1.55f, 7.15f), 0x9a9aa2);
    /* the computer desks in the back corners */
    for (int sd = -1; sd <= 1; sd += 2) {
        f32 x0 = sd < 0 ? -X + T : X - T - 3.4f, x1 = x0 + 3.4f;
        mb_box(mb, v3(x0, by, 1.0f), v3(x1, by + 3.0f, 8.5f), 0x6a4a28);
        cbox(v3(x0, by, 1.0f), v3(x1, by + 3.0f, 8.5f));
    }
    /* the props: microphone (first: it is what stops the broadcast), speakers, computers */
    g_w->radio_brk0 = g_w->nbrk;
    int mic = rs_prop(g_rs_mic, 0.0f, by + 3.5f, 3.5f, 0, 1, -0.3f, 2.0f, nob, nob); /* (hit point low: a punch from the floor reaches it) */
    rs_prop(g_rs_spk, -5.0f, by + 3.5f, 3.6f, 0, -1, 0.0f, 1.6f, nob, nob);
    rs_prop(g_rs_spk, 5.0f, by + 3.5f, 3.6f, 0, -1, 0.0f, 1.6f, nob, nob);
    for (int sd = -1; sd <= 1; sd += 2) rs_prop(g_rs_pc, sd * (X - T - 1.7f), by + 3.0f, 4.5f, -sd, 0, 0.0f, 1.8f, nob, nob);
    g_w->radio_nbrk = g_w->nbrk - g_w->radio_brk0;
    /* the barricade (the game hides it until the studio has been smashed once): a grate over the door, planks over the windows */
    g_w->radio_bar0 = g_w->nbrk;
    rs_prop(g_rs_grate, 0.0f, by + 0.15f, -Z - 0.35f, 0, -1, 2.0f, 4.0f, v3(-D, by, -Z - 0.6f), v3(D, by + 8.5f, -Z));
    for (int sd = -1; sd <= 1; sd += 2) rs_prop(g_rs_planks, sd * 9.5f, by + 5.25f, -Z - 0.15f, 0, -1, -2.5f, 3.5f, nob, nob);
    g_w->radio_nbar = g_w->nbrk - g_w->radio_bar0;
    int grp = shop_group();
    int p0 = g_w->nposts;
    add_post(v3(0, by + 1.8f, 7.0f), 0, -1, POST_SEAT, grp, 0);               /* the host at the mic */
    add_post(v3(-(X - T - 5.0f), by + 0.15f, 4.5f), -1, 0, POST_RADIOTECH, grp, 0); /* the technicians at the computers */
    add_post(v3(X - T - 5.0f, by + 0.15f, 4.5f), 1, 0, POST_RADIOTECH, grp, 0);
    if (mic == g_w->radio_brk0 && g_w->nposts == p0 + 3 && g_cxf) {
        g_w->radio_on = 1;
        g_w->radio_post = p0;
        g_w->radio_c = m4_point(g_cxf, v3(0, by + 3.5f, 4.5f));
        /* 16-12: a pirate host to buy on the chair while Radio Bricks is off the air (radiostation.c shows/hides it) */
        Vec3 fw = v3(-g_cxf->m[8], 0, -g_cxf->m[10]); /* (local -z, towards the mic) */
        g_w->radio_build = add_build(BUILD_RADIOHOST, m4_point(g_cxf, v3(0, by + 1.8f, 7.0f)), atan2f(-fw.z, fw.x), v3(0, 0, 0), -1);
        /* and 5 pirate guards outside the door, facing the street (posts[].pad bit 16: manned only with pirate radio on, back
         * 40 s after they die - peds.c) */
        static const f32 G[5][2] = {{-9.0f, -14.0f}, {-4.5f, -15.5f}, {0.0f, -16.5f}, {4.5f, -15.5f}, {9.0f, -14.0f}};
        for (int k = 0; k < 5 && g_w->nposts < MAX_POSTS; k++) {
            add_post(v3(G[k][0], MAX(by, site_ground(G[k][0], G[k][1])) + 0.2f, G[k][1]), 0, -1, POST_GANG, 12, 1); /* (12: the friendly pirates) */
            g_w->posts[g_w->nposts - 1].pad = 16;
        }
        g_w->radio_out = 0;
        if (g_w->nposts + 2 <= MAX_POSTS) { /* two hosts on the grass, half towards each other: they talk to the street (radiostation.c) */
            g_w->radio_out = g_w->nposts;
            for (int k = 0; k < 2; k++) {
                f32 x = k ? 8.5f : 3.5f;
                add_post(v3(x, MAX(by - 1.0f, site_ground(x, -19.5f)) + 0.2f, -19.5f), k ? -0.6f : 0.6f, -0.8f, POST_RADIOTECH, grp, 0);
            }
        }
    }
    g_by = by + H;
    g_no_balcony = 1;
    g_front = FRONT_SHOP;
    colonial(mb, v3(0, 0, 0), -X, -Z, X, Z, fl > 1 ? fl - 1 : 1, rgb, 0); /* the floors above, as the house had them */
    g_front = FRONT_PORCH;
    g_no_balcony = 0;
    g_by = by;
    { /* the roof: RADIO KLODS on a blue board (yellow letters) and a red and white antenna mast with a light on top */
        int ufl = fl > 1 ? fl - 1 : 1;
        f32 ridge = by + H + ufl * 11.0f + 2 * Z * 0.45f, y0 = ridge + 0.5f, BW = 13.5f, BH = 4.6f;
        for (int k = -1; k <= 1; k += 2)
            mb_box(mb, v3(k * (BW - 2.0f) - 0.4f, ridge - 3.0f, -0.4f), v3(k * (BW - 2.0f) + 0.4f, y0 + 0.5f, 0.4f), 0x2a2a30);
        mb_box(mb, v3(-BW - 0.4f, y0, -0.35f), v3(BW + 0.4f, y0 + BH + 0.4f, 0.35f), 0xD9A52B);
        mb_box(mb, v3(-BW, y0 + 0.4f, -0.45f), v3(BW, y0 + BH, 0.45f), 0x24508C);
        sign_letters(mb, "RADIO BRICKS", 0.0f, y0 + 1.1f, -0.45f, 0.62f, 0xD9A52B);
        f32 mx = -X + 4.0f, mz = 3.0f, m0 = ridge - 4.0f;
        for (int k = 0; k < 11; k++)
            mb_box(mb, v3(mx - 0.3f, m0 + k * 2.2f, mz - 0.3f), v3(mx + 0.3f, m0 + (k + 1) * 2.2f, mz + 0.3f), (k & 1) ? 0xE8E6DC : 0xA8261C);
        for (int k = 0; k < 3; k++) /* the cross bars */
            mb_box(mb, v3(mx - 1.6f + k * 0.4f, m0 + 8.0f + k * 5.0f, mz - 0.12f), v3(mx + 1.6f - k * 0.4f, m0 + 8.3f + k * 5.0f, mz + 0.12f), 0xd8d8dc);
        mb_box(mb, v3(mx - 0.5f, m0 + 24.2f, mz - 0.5f), v3(mx + 0.5f, m0 + 25.0f, mz + 0.5f), 0xff2020);
    }
    { /* the big sign over the front, RADIO / BRICKS in letters read from across the street, bulbs all round it */
        int two = fl > 2;
        f32 bw = 15.0f, y0 = by + 9.6f, y1 = y0 + (two ? 19.0f : 10.0f), zb = -Z - 1.0f;
        mb_box(mb, v3(-bw - 0.8f, y0 - 0.8f, zb - 0.2f), v3(bw + 0.8f, y1 + 0.8f, zb + 0.9f), 0xA8261C);
        mb_box(mb, v3(-bw, y0, zb - 0.45f), v3(bw, y1, zb), 0x24508C);
        char a[24];
        snprintf(a, sizeof a, "%s", lang_tr("RADIO BRICKS"));
        char *b = strchr(a, ' ');
        if (two && b && !lang_has_cjk(a)) { /* (one word a line: twice the size) */
            *b++ = 0;
            sign_letters(mb, a, 0.0f, y0 + 10.4f, zb - 0.45f, 1.3f, 0xD9A52B);
            sign_letters(mb, b, 0.0f, y0 + 2.0f, zb - 0.45f, strlen(b) > 5 ? 1.1f : 1.3f, 0xE8E6DC);
        } else sign_letters(mb, "RADIO BRICKS", 0.0f, (y0 + y1) * 0.5f - (lang_has_cjk(a) ? 4.0f : 1.7f), zb - 0.45f, lang_has_cjk(a) ? 1.15f : 0.62f, 0xD9A52B);
        g_w->nradio_lamp = 0;
        for (int k = 0; k < 14; k++) { /* five along the top, five along the bottom, two up each side */
            f32 x = k < 10 ? -bw - 0.4f + (k % 5) * (bw + 0.4f) * 0.5f : (k & 1 ? bw + 0.4f : -bw - 0.4f);
            f32 y = k < 5 ? y1 + 0.4f : k < 10 ? y0 - 0.4f : y0 + (y1 - y0) * (k < 12 ? 0.33f : 0.67f);
            mb_box(mb, v3(x - 0.45f, y - 0.45f, zb - 0.9f), v3(x + 0.45f, y + 0.45f, zb - 0.2f), 0xFFF0A0);
            if (g_cxf) g_w->radio_lamp[g_w->nradio_lamp++] = m4_point(g_cxf, v3(x, y, zb - 1.0f));
        }
    }
    { /* a giant microphone on the roof: seen from every side */
        f32 ridge = by + H + (fl > 1 ? fl - 1 : 1) * 11.0f + 2 * Z * 0.45f, mx = X - 5.0f, y = ridge + 0.5f, z = 5.0f;
        mb_box(mb, v3(mx - 1.3f, y - 5.5f, z - 1.3f), v3(mx + 1.3f, y + 9.0f, z + 1.3f), 0x2a2a30);
        mb_box(mb, v3(mx - 1.7f, y + 8.0f, z - 1.7f), v3(mx + 1.7f, y + 9.2f, z + 1.7f), 0xD9A52B);
        static const f32 R[6] = {2.2f, 3.2f, 3.7f, 3.7f, 3.2f, 2.2f};
        for (int k = 0; k < 6; k++) {
            f32 r = R[k], yk = y + 9.2f + k * 1.25f, c = r * 0.62f;
            u32 g = (k & 1) ? 0x9a9aa2 : 0xc8c8d0;
            mb_box(mb, v3(mx - r, yk, z - c), v3(mx + r, yk + 1.25f, z + c), g); /* (a cross of two boxes: nearly round) */
            mb_box(mb, v3(mx - c, yk, z - r), v3(mx + c, yk + 1.25f, z + r), g);
        }
    }
    { /* a stone ramp from the ground up to the door (as the clockmaker's) */
        f32 z0 = -Z - 1.0f, z1 = -Z - 6.5f, y0 = by + 0.12f, y1 = MIN(site_ground(0, z1), y0) - 0.05f, hw = D + 1.0f;
        if (y0 - y1 > 0.1f) {
            Vec3 q[4] = {v3(-hw, y1, z1), v3(-hw, y0, z0), v3(hw, y0, z0), v3(hw, y1, z1)};
            f32 uv[8] = {0, 0, 0, 1.2f, 2, 1.2f, 2, 0};
            u32 c[4] = {0xa8a49a, 0xa8a49a, 0xa8a49a, 0xa8a49a};
            mb_texture(mb, t_stone);
            mb_quad4(mb, q, uv, c);
            mb_texture(mb, 0);
            mb_quad(mb, v3(-hw, y1 - 0.8f, z0), v3(-hw, y0, z0), v3(-hw, y1, z1), v3(-hw, y1 - 0.8f, z1), 0x8a867c, 0.7f);
            mb_quad(mb, v3(hw, y1 - 0.8f, z1), v3(hw, y1, z1), v3(hw, y0, z0), v3(hw, y1 - 0.8f, z0), 0x8a867c, 0.8f);
            cquad(q[0], q[1], q[2], q[3], S_ROAD);
        }
    }
}

/* round 72: the party house - a purple two-storey house with a door, a disco floor, a DJ booth with a pirate
 * DJ and two big speakers (party.c makes them pump and hop to the music, and turns the disco ball), a ladder through a hole
 * up to the first floor, dancers on both floors (POST_DANCER), PARTY in pink letters over the door. On the first floor
 * the speaker power-up is for sale (BUILD_SPEAKER, 10 gold). party.c: everyone in and round the house dances. */
static f32 g_party_lx = 1e9f, g_party_lz = 1e9f; /* the site (local), set by worldgen */
#define PH_X 16.0f
#define PH_Z 11.0f
#define PH_H1 11.0f /* the ground floor's height (the first floor's level above it) */
#define PH_H2 10.0f
static void party_house(MeshBuilder *mb) {
    const f32 X = PH_X, Z = PH_Z, T = 0.8f, D = 4.0f, H = PH_H1 + PH_H2;
    const u32 wall = 0x6A5080, pink = 0x9A3A5C;
    f32 by = g_by, fy = by + PH_H1; /* fy: the first floor */
    /* walls (both storeys at once), the door in the front (-z) */
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-D, by + H, -Z + T), wall, PH_H1);
    solid(mb, v3(0, 0, 0), t_house, v3(D, by, -Z), v3(X, by + H, -Z + T), wall, PH_H1);
    solid(mb, v3(0, 0, 0), t_house, v3(-D, by + 8.5f, -Z), v3(D, by + H, -Z + T), wall, PH_H1);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z - T), v3(X, by + H, Z), wall, PH_H1);
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, -Z), v3(-X + T, by + H, Z), wall, PH_H1);
    solid(mb, v3(0, 0, 0), t_house, v3(X - T, by, -Z), v3(X, by + H, Z), wall, PH_H1);
    for (int f = 0; f < 2; f++) { /* dark windows glowing in party colours (outside only) */
        f32 y0 = by + f * PH_H1 + 3.0f, y1 = y0 + 5.0f;
        static const u32 glow[4] = {0x3a1a5a, 0x1a3a6a, 0x5a1a4a, 0x1a4a4a};
        for (int k = 0; k < 2; k++) {
            f32 x = k ? 7.0f : -12.0f;
            mb_quad(mb, v3(x, y0, -Z - 0.08f), v3(x, y1, -Z - 0.08f), v3(x + 5, y1, -Z - 0.08f), v3(x + 5, y0, -Z - 0.08f), glow[(f * 2 + k) & 3], 1.0f);
            mb_quad(mb, v3(x + 5, y0, Z + 0.08f), v3(x + 5, y1, Z + 0.08f), v3(x, y1, Z + 0.08f), v3(x, y0, Z + 0.08f), glow[(f * 2 + k + 1) & 3], 1.0f);
        }
        for (int k = 0; k < 2; k++) {
            f32 z = k ? 2.0f : -7.0f;
            mb_quad(mb, v3(-X - 0.08f, y0, z + 5), v3(-X - 0.08f, y1, z + 5), v3(-X - 0.08f, y1, z), v3(-X - 0.08f, y0, z), glow[(f + k) & 3], 1.0f);
            mb_quad(mb, v3(X + 0.08f, y0, z), v3(X + 0.08f, y1, z), v3(X + 0.08f, y1, z + 5), v3(X + 0.08f, y0, z + 5), glow[(f + k + 2) & 3], 1.0f);
        }
    }
    house_quoins(mb, -X, -Z, X, Z, by, by + H - 0.6f, 0xC2A878);
    for (int f = 0; f < 2; f++) for (int k = 0; k < 2; k++) { /* window frames */
        f32 x = k ? 7.0f : -12.0f, y0 = by + f * PH_H1 + 3.0f;
        for (int e = 0; e < 3; e++) mb_box(mb, v3(x + e * 2.5f - 0.2f, y0, -Z - 0.4f), v3(x + e * 2.5f + 0.2f, y0 + 5.0f, -Z), 0xE4E0D2);
        for (int e = 0; e < 3; e++) mb_box(mb, v3(x - 0.5f, y0 + e * 2.5f - 0.2f, -Z - 0.45f), v3(x + 5.5f, y0 + e * 2.5f + 0.2f, -Z), 0xE4E0D2);
    }
    mb_box(mb, v3(-X - 0.2f, by + PH_H1 - 0.4f, -Z - 0.25f), v3(X + 0.2f, by + PH_H1 + 0.2f, -Z), pink); /* pink band between the storeys */
    { /* DISKO over the door: pink letters on a black board, and a door frame in pink */
        /* (19-12 (3: a nicer one): a picture - tools/art/disco_sign.png: the mirror ball, notes, neon - on a black board) */
        mb_box(mb, v3(-2.8f, by + 8.9f, -Z - 0.5f), v3(2.8f, by + 10.4f + 0.2f, -Z), 0x141418);
        art_decal(mb, ART_DISCO, v3(0.0f, by + 9.75f, -Z - 0.54f), v3(-1, 0, 0), 3.4f, 1.7f);
        for (int sd = -1; sd <= 1; sd += 2) art_decal(mb, ART_DISCO, v3(sd * 7.4f, by + 9.6f, -Z - 0.06f), v3(-1, 0, 0), 4.0f, 2.0f);
        mb_box(mb, v3(-D - 0.5f, by, -Z - 0.3f), v3(-D, by + 8.8f, -Z), pink);
        mb_box(mb, v3(D, by, -Z - 0.3f), v3(D + 0.5f, by + 8.8f, -Z), pink);
    }
    { /* something cooler than PARTY - a big neon billboard on the roof: PIRAT (yellow) / DISKO (cyan) on black in a
       * pink frame with a border of light bulbs and a Jolly Roger either side; on the back one big skull */
        static const char *skull[5] = {"01110", "10101", "11111", "01110", "01010"};
        f32 ridge = by + H + 2 * Z * 0.45f, y0 = ridge + 0.5f, BW = 14.0f, BH = 12.0f;
        for (int k = -1; k <= 1; k += 2) /* posts down into the roof */
            mb_box(mb, v3(k * (BW - 3.0f) - 0.4f, ridge - 4.0f, -0.4f), v3(k * (BW - 3.0f) + 0.4f, y0 + 0.5f, 0.4f), 0x2a2a2e);
        mb_box(mb, v3(-BW - 0.6f, y0, -0.35f), v3(BW + 0.6f, y0 + BH + 0.6f, 0.35f), pink);
        mb_box(mb, v3(-BW, y0 + 0.6f, -0.45f), v3(BW, y0 + BH, 0.45f), 0x101014);
        sign_letters(mb, "PIRATE", 0.0f, y0 + BH - 5.4f, -0.5f, 0.9f, 0xD9A52B);
        sign_letters(mb, "DISCO", 0.0f, y0 + 1.4f, -0.5f, 0.9f, 0x8CB8C0);
        if (t_pflag) { /* Jolly Rogers either side of the words, a big one on the back */
            mb_texture(mb, t_pflag);
            for (int k = -1; k <= 1; k += 2) { f32 x = k * 11.4f; mb_quad_uv(mb, v3(x - 1.9f, y0 + 6.8f, -0.55f), v3(x - 1.9f, y0 + 9.4f, -0.55f), v3(x + 1.9f, y0 + 9.4f, -0.55f), v3(x + 1.9f, y0 + 6.8f, -0.55f), 0.93f, 0.07f, 0.07f, 0.93f, 0xffffff, 1.0f); }
            mb_quad_uv(mb, v3(7, y0 + 1.6f, 0.55f), v3(7, y0 + 11.0f, 0.55f), v3(-7, y0 + 11.0f, 0.55f), v3(-7, y0 + 1.6f, 0.55f), 0.93f, 0.07f, 0.07f, 0.93f, 0xffffff, 1.0f);
            mb_texture(mb, 0);
        }
        (void)skull;
        int n = 0; /* light bulbs round the frame, white and yellow by turns */
        for (f32 x = -BW + 0.3f; x <= BW; x += 1.75f, n++)
            for (int e = 0; e < 2; e++) {
                f32 y = e ? y0 + BH + 0.3f : y0 + 0.3f;
                mb_box(mb, v3(x - 0.25f, y - 0.25f, -0.6f), v3(x + 0.25f, y + 0.25f, -0.35f), (n + e) & 1 ? 0xD9A52B : 0xffffff);
            }
        for (f32 y = y0 + 2.0f; y < y0 + BH - 0.5f; y += 1.75f, n++)
            for (int e = -1; e <= 1; e += 2)
                mb_box(mb, v3(e * (BW + 0.3f) - 0.25f, y - 0.25f, -0.6f), v3(e * (BW + 0.3f) + 0.25f, y + 0.25f, -0.35f), n & 1 ? 0xD9A52B : 0xffffff);
    }
    /* the roof: pitched, ridge along x */
    {
        f32 top = by + H, ov = 1.5f, ridge = top + 2 * Z * 0.45f;
        Vec3 a0 = v3(-X - ov, top - 0.5f, -Z - ov), a1 = v3(X + ov, top - 0.5f, -Z - ov), b0 = v3(-X - ov, ridge, 0), b1 = v3(X + ov, ridge, 0);
        Vec3 c0 = v3(-X - ov, top - 0.5f, Z + ov), c1 = v3(X + ov, top - 0.5f, Z + ov);
        mb_quad(mb, a0, b0, b1, a1, 0x2a1a3a, 0.95f);
        mb_quad(mb, c1, b1, b0, c0, 0x2a1a3a, 0.7f);
        mb_quad(mb, v3(-X, top, -Z), v3(-X, ridge, 0), v3(-X, ridge, 0), v3(-X, top, Z), wall, 0.62f);
        mb_quad(mb, v3(X, top, Z), v3(X, ridge, 0), v3(X, ridge, 0), v3(X, top, -Z), wall, 0.82f);
        roof_coll(a0, a1, b0, b1, c0, c1, -X, X, top, -Z, Z, 0); /* (22-12: stood on) */
        mb_quad(mb, v3(-X, top - 0.05f, -Z), v3(X, top - 0.05f, -Z), v3(X, top - 0.05f, Z), v3(-X, top - 0.05f, Z), 0x2a1a3a, 0.5f); /* (the first floor's ceiling) */
    }
    /* the ground floor: a disco floor of coloured tiles */
    {
        static const u32 tile[6] = {0xff50c0, 0x40c0ff, 0xD9A52B, 0x60e070, 0xa060ff, 0xff8030};
        f32 tw = (2 * (X - T)) / 10, td = (2 * (Z - T)) / 7;
        for (int i = 0; i < 10; i++)
            for (int j = 0; j < 7; j++) {
                f32 x0 = -X + T + i * tw, z0 = -Z + T + j * td;
                mb_box(mb, v3(x0 + 0.05f, by, z0 + 0.05f), v3(x0 + tw - 0.05f, by + 0.15f, z0 + td - 0.05f), ((i + j) & 1) ? 0x18181c : tile[(i * 7 + j * 3) % 6]);
            }
    }
    /* the first floor: planks with a hole for the ladder (left wall, out on the dance floor's side) and a railing round it.
     * The ladder stands at the hole's back edge facing the room: walk up to it from the dance floor (towards the back wall),
     * climb, step off onto the floor behind it (in the back corner it was hard to get to and away from) */
    const f32 hx0 = -X + T, hx1 = -X + T + 6.0f, hz0 = -4.0f, hz1 = 2.2f;
    mb_texture(mb, t_planks);
    mb_box_tiled(mb, v3(-X + T, fy - 0.4f, -Z + T), v3(X - T, fy, hz0), 0xffffff, 8.0f);
    mb_box_tiled(mb, v3(hx1, fy - 0.4f, hz0), v3(X - T, fy, hz1), 0xffffff, 8.0f);
    mb_box_tiled(mb, v3(-X + T, fy - 0.4f, hz1), v3(X - T, fy, Z - T), 0xffffff, 8.0f);
    mb_texture(mb, 0);
    cbox(v3(-X + T, fy - 0.4f, -Z + T), v3(X - T, fy, hz0));
    cbox(v3(hx1, fy - 0.4f, hz0), v3(X - T, fy, hz1));
    cbox(v3(-X + T, fy - 0.4f, hz1), v3(X - T, fy, Z - T));
    mb_box(mb, v3(hx1, fy, hz0), v3(hx1 + 0.3f, fy + 2.6f, hz1), 0x6a4a28); /* the railing round the hole's two open sides */
    cbox(v3(hx1, fy, hz0), v3(hx1 + 0.3f, fy + 2.6f, hz1));
    mb_box(mb, v3(hx0, fy, hz0 - 0.3f), v3(hx1 + 0.3f, fy + 2.6f, hz0), 0x6a4a28);
    cbox(v3(hx0, fy, hz0 - 0.3f), v3(hx1 + 0.3f, fy + 2.6f, hz0));
    frame_ladder(mb, (hx0 + hx1) * 0.5f, hz1 - 0.5f, by + 0.15f, fy, 0, -1); /* (stand at -z below, on the dance floor; step off to +z) */
    /* the DJ booth at the back, facing the door: a black desk with a pink front and a skull, two turntables and a mixer */
    {
        f32 z0 = 5.0f, z1 = 7.6f, yt = by + 3.2f;
        mb_box(mb, v3(-5.0f, by, z0), v3(5.0f, yt, z1), 0x18181c);
        cbox(v3(-5.0f, by, z0), v3(5.0f, yt, z1));
        mb_box(mb, v3(-5.0f, by + 0.6f, z0 - 0.12f), v3(5.0f, by + 1.0f, z0), pink);
        mb_box(mb, v3(-5.0f, by + 2.6f, z0 - 0.12f), v3(5.0f, by + 2.9f, z0), pink);
        static const char *skull[5] = {"01110", "10101", "11111", "01110", "01010"}; /* a white Jolly Roger on the front */
        for (int r = 0; r < 5; r++)
            for (int cc = 0; cc < 5; cc++)
                if (skull[r][cc] == '1') mb_box(mb, v3(-1.0f + cc * 0.4f, by + 2.3f - r * 0.3f, z0 - 0.2f), v3(-0.6f + cc * 0.4f, by + 2.6f - r * 0.3f, z0), 0xE8E6DC);
        for (int k = -1; k <= 1; k += 2) /* turntable plinths (party.c spins the records) */
            mb_box(mb, v3(k * 2.6f - 1.5f, yt, z0 + 0.2f), v3(k * 2.6f + 1.5f, yt + 0.25f, z1 - 0.2f), 0x8a8a92);
        mb_box(mb, v3(-0.8f, yt, z0 + 0.4f), v3(0.8f, yt + 0.45f, z1 - 0.4f), 0x2a2a30); /* the mixer */
        for (int k = 0; k < 4; k++) mb_box(mb, v3(-0.6f + k * 0.35f, yt + 0.45f, z0 + 0.7f), v3(-0.45f + k * 0.35f, yt + 0.65f, z0 + 1.0f), g_colors[k * 2]);
    }
    add_post(v3(0, by + 0.15f, 9.0f), 0, -1, POST_DJ, 12, 0); /* (12: the pirates - a friend) */
    post_fixed();
    /* the two big speakers either side of the booth: breakable props (party.c makes them hop and adds the pumping cones) */
    for (int k = 0; k < 2; k++) {
        Vec3 l = v3(k ? 7.8f : -7.8f, by + 0.15f, 7.2f);
        g_w->party_inst[k] = -1;
        g_w->party_spk[k] = g_cxf ? m4_point(g_cxf, l) : l;
        if (!g_cxf || !g_party_cab || g_w->nbrk >= 1590 || g_w->ninst >= MAX_INST - 50) continue;
        Mat4 lx = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, l.x, l.y, l.z, 1}};
        brk_begin();
        add_inst(g_party_cab, m4_mul(g_cxf, &lx), m4_point(g_cxf, v3(l.x, l.y + 1.5f, l.z)), 6.0f);
        g_w->party_inst[k] = g_w->ninst - 1;
        cbox(v3(l.x - 1.9f, l.y, l.z - 1.5f), v3(l.x + 1.9f, l.y + 7.4f, l.z + 1.5f));
        brk_end(2.6f);
    }
    if (g_cxf) {
        g_w->party_on = 1;
        g_w->party_xf = *g_cxf;
        world_add_room(g_w, g_cxf, PH_X, PH_Z, by, by + PH_H1 + PH_H2, 4.0f, 8.5f); /* 18-12: the dancers not drawn from the street */
        g_w->party_c = m4_point(g_cxf, v3(0, by + 0.15f, -2.0f));
        g_w->party_ball = m4_point(g_cxf, v3(0, fy - 2.4f, -2.5f));
        g_w->party_deck = m4_point(g_cxf, v3(0, by + 3.45f, 6.3f));
    }
    { /* dancers: on the disco floor and upstairs (everyone in the house dances anyway - these are the regulars) */
        int grp = shop_group();
        static const f32 g1[][2] = {{-9.0f, -7.0f}, {-3.0f, -8.0f}, {3.0f, -7.5f}, {9.0f, -7.0f}, {-6.0f, -3.0f}, {0.0f, -4.0f},
                                    {6.0f, -3.0f}, {12.5f, -5.0f}, {11.0f, -1.0f}, {-3.0f, 0.5f}, {3.0f, 0.5f}, {12.5f, 3.0f}};
        static const f32 g2[][2] = {{-11.0f, -7.5f}, {-5.0f, -7.5f}, {1.0f, -7.0f}, {-11.0f, 5.5f}, {-2.0f, -2.0f}, {4.0f, -3.0f}, {2.0f, 3.5f}};
        for (int k = 0; k < (int)(sizeof g1 / sizeof *g1); k++) add_post(v3(g1[k][0], by + 0.15f, g1[k][1]), 0, 1, POST_DANCER, grp, 0);
        for (int k = 0; k < (int)(sizeof g2 / sizeof *g2); k++) add_post(v3(g2[k][0], fy + 0.05f, g2[k][1]), 0, 1, POST_DANCER, grp, 0);
    }
    if (g_cxf) /* the speaker power-up for sale upstairs (front right corner, by the window) */
        add_build(BUILD_SPEAKER, m4_point(g_cxf, v3(11.0f, fy, -6.5f)), atan2f(-g_cxf->m[2], g_cxf->m[0]), v3(0, 0, 0), -1);
    { /* a stone ramp up to the door (as the clothes shop's) */
        f32 z0 = -Z - 1.0f, z1 = -Z - 6.5f, y0 = by + 0.12f, y1 = MIN(site_ground(0, z1), y0) - 0.05f, hw = D + 1.0f;
        if (y0 - y1 > 0.1f) {
            Vec3 q[4] = {v3(-hw, y1, z1), v3(-hw, y0, z0), v3(hw, y0, z0), v3(hw, y1, z1)};
            f32 uv[8] = {0, 0, 0, 1.2f, 2, 1.2f, 2, 0};
            u32 c[4] = {0xa8a49a, 0xa8a49a, 0xa8a49a, 0xa8a49a};
            mb_texture(mb, t_stone);
            mb_quad4(mb, q, uv, c);
            mb_texture(mb, 0);
            mb_quad(mb, v3(-hw, y1 - 0.8f, z0), v3(-hw, y0, z0), v3(-hw, y1, z1), v3(-hw, y1 - 0.8f, z1), 0x8a867c, 0.7f);
            mb_quad(mb, v3(hw, y1 - 0.8f, z1), v3(hw, y1, z1), v3(hw, y0, z0), v3(hw, y1 - 0.8f, z0), 0x8a867c, 0.8f);
            cquad(q[0], q[1], q[2], q[3], S_ROAD);
        }
    }
}

/* round 74: DJ Redbeard's club on the volcano's plateau (instead of the pirate shack). Its frame: z = out from the
 * volcano, down the slope. A big black hall (DJ_HX x DJ_Z0..DJ_Z1) on the flattened plateau with a disco floor, the DJ booth at
 * the back (uphill) facing out, speaker towers, doors in both sides and the whole front open onto a deck on stilts out over
 * the slope (DJ_DECK); a crowd (POST_DANCER) stands in the hall and on the deck facing the booth. On the roof a neon sign
 * DJ RØDSKÆG both ways. dj.c: {X} at the booth = Redbeard is the DJ (a list of songs, the crowd loves or boos them). */
static f32 g_dj_lx = 1e9f, g_dj_lz = 1e9f, g_dj_fx, g_dj_fz = 1; /* the site (local) and its out-direction, set by worldgen */
#define DJ_HX 22.0f
#define DJ_Z0 -14.0f
#define DJ_Z1 20.0f
#define DJ_H 13.0f
#define DJ_DECK 42.0f
#define DJ_DX 25.0f /* the deck's half width */
static void dj_sign_text(MeshBuilder *mb, const char *t, f32 y0, f32 zf, int front, f32 px, u32 ink) {
    /* (the club's sign, read from +z (front) or -z: 3x5 letters, Ø and Æ 5 wide - '#' and '&' - or they read as O and E) */
    t = lang_tr(t);
    if (lang_has_cjk(t)) { sign_cjk(mb, t, v3(0, y0 + 2.5f * px, front ? zf + 0.27f : zf - 0.27f), v3(front ? 1.0f : -1.0f, 0, 0), 7.0f * px, ink); return; }
    sign_text(mb, SF_SLAB, t, v3(0, y0 + 2.5f * px, front ? zf + 0.06f : zf - 0.06f), v3(front ? 1.0f : -1.0f, 0, 0), v3(0, 1, 0), 6.0f * px, (f32)strlen(t) * 3.9f * px, ink);
}
/* the mountainside right behind the hall and round its back corners: the heightfield's 6-wide cells cannot stand up straight against a
 * wall (there was a deep notch one fell into and could not get out of), so the slope's own curve is built up to it here */
static void dj_bank(MeshBuilder *mb) {
    const f32 S = 3.0f, ZW = DJ_Z0 - 1.0f, XW = DJ_HX + 1.0f;
    for (int i = 0; i < 26; i++)
        for (int j = 0; j < 11; j++) {
            f32 x0 = -39.0f + i * S, x1 = x0 + S, z0 = ZW - 21.0f + j * S, z1 = z0 + S;
            if (z1 > ZW + 0.01f && x1 > -XW && x0 < XW) { /* (beside the hall only: no rock inside it) */
                if (x0 < -XW) x1 = -XW;
                else if (x1 > XW) x0 = XW;
                else continue;
            }
            f32 cx[4] = {x0, x0, x1, x1}, cz[4] = {z0, z1, z1, z0}, uv[8];
            Vec3 p[4];
            u32 col[4];
            for (int k = 0; k < 4; k++) {
                f32 lx = g_dj_lx + g_dj_fz * cx[k] + g_dj_fx * cz[k], lz = g_dj_lz - g_dj_fx * cx[k] + g_dj_fz * cz[k];
                int rim = (cx[k] < -38.9f || cx[k] > 38.9f || cz[k] < ZW - 20.9f || cz[k] > ZW + 11.9f);
                f32 h = natural_height(lx, lz), e = 1.0f;
                p[k] = v3(cx[k], h + (rim ? -0.6f : 0.12f), cz[k]); /* (its edge goes down into the ground) */
                Vec3 n = v3_norm(v3(natural_height(lx - e, lz) - natural_height(lx + e, lz), 2.0f * e, natural_height(lx, lz - e) - natural_height(lx, lz + e)));
                col[k] = mul_rgb(shade_rgb(n, h, 1.0f), 150, 130, 120);
                uv[k * 2] = (lx + lz) / 20.0f, uv[k * 2 + 1] = -h / 14.0f;
            }
            mb_texture(mb, t_rock);
            mb_quad4(mb, p, uv, col);
            mb_texture(mb, 0);
            cquad(p[0], p[1], p[2], p[3], S_ROAD);
        }
}
static void dj_club(MeshBuilder *mb) {
    dj_bank(mb);
    const f32 X = DJ_HX, Z0 = DJ_Z0, Z1 = DJ_Z1, H = DJ_H, T = 0.8f;
    const u32 wall = 0x3A3048, pink = 0x9A3A5C, cyan = 0x3C7C8C, yel = 0xD9A52B;
    f32 by = g_by;
    /* the foundation under the hall (nothing floats on the plateau's edges) */
    tbox(mb, t_stone, v3(-X - T, by - 12, Z0 - T), v3(X + T, by + 0.12f, Z1 + T), 0x6a6670, 9.6f);
    cbox(v3(-X - T, by - 12, Z0 - T), v3(X + T, by + 0.12f, Z1 + T));
    { /* the disco floor: coloured tiles and black ones */
        static const u32 tile[6] = {0x9A3A5C, 0x24508C, 0xD9A52B, 0x2C6238, 0x5A3A78, 0xB0602C};
        const int NX = 14, NZ = 11;
        f32 tw = 2 * (X - T) / NX, td = (Z1 - Z0 - 2 * T) / NZ;
        for (int i = 0; i < NX; i++)
            for (int j = 0; j < NZ; j++) {
                f32 x0 = -X + T + i * tw, z0 = Z0 + T + j * td;
                mb_box(mb, v3(x0 + 0.05f, by, z0 + 0.05f), v3(x0 + tw - 0.05f, by + 0.15f, z0 + td - 0.05f), ((i + j) & 1) ? 0x141418 : tile[(i * 5 + j * 3) % 6]);
            }
    }
    /* walls: the back (uphill) whole, the sides with a door each, the front open between two pillars */
    solid(mb, v3(0, 0, 0), t_house, v3(-X, by, Z0), v3(X, by + H, Z0 + T), wall, 11.0f);
    for (int sd = -1; sd <= 1; sd += 2) {
        f32 x0 = sd < 0 ? -X : X - T, x1 = x0 + T;
        solid(mb, v3(0, 0, 0), t_house, v3(x0, by, Z0), v3(x1, by + H, -2.0f), wall, 11.0f);
        solid(mb, v3(0, 0, 0), t_house, v3(x0, by, 5.0f), v3(x1, by + H, Z1), wall, 11.0f);
        solid(mb, v3(0, 0, 0), t_house, v3(x0, by + 8.5f, -2.0f), v3(x1, by + H, 5.0f), wall, 11.0f);
        f32 xo = sd < 0 ? -X - 0.3f : X; /* a neon frame round the door + DJ over it */
        mb_box(mb, v3(xo, by, -2.4f), v3(xo + 0.3f, by + 8.9f, -2.0f), pink);
        mb_box(mb, v3(xo, by, 5.0f), v3(xo + 0.3f, by + 8.9f, 5.4f), pink);
        mb_box(mb, v3(xo, by + 8.5f, -2.4f), v3(xo + 0.3f, by + 8.9f, 5.4f), pink);
        mb_box(mb, v3(xo, by + 9.4f, -1.4f), v3(xo + 0.3f, by + 12.2f, 4.4f), 0x101014);
        static const char *dj[5] = {"110001", "101001", "101001", "101101", "110010"}; /* D J (3x5 each, 6 wide) */
        for (int r = 0; r < 5; r++)
            for (int cc = 0; cc < 6; cc++)
                if (dj[r][cc] == '1') {
                    f32 z = 1.5f + (sd < 0 ? (cc - 3) : (2 - cc)) * 0.45f, y = by + 11.6f - r * 0.45f;
                    f32 xx = sd < 0 ? -X - 0.45f : X + 0.3f;
                    mb_box(mb, v3(xx, y, z), v3(xx + 0.15f, y + 0.45f, z + 0.45f), cyan);
                }
    }
    for (int sd = -1; sd <= 1; sd += 2) /* the front's pillars, a beam over the opening */
        solid(mb, v3(0, 0, 0), t_house, v3(sd < 0 ? -X : 15.0f, by, Z1 - T), v3(sd < 0 ? -15.0f : X, by + H, Z1), wall, 11.0f);
    solid(mb, v3(0, 0, 0), t_house, v3(-15.0f, by + 10.0f, Z1 - T), v3(15.0f, by + H, Z1), wall, 11.0f);
    mb_box(mb, v3(-15.0f, by + 9.6f, Z1 - 0.2f), v3(15.0f, by + 10.0f, Z1 + 0.1f), pink);
    for (int sd = -1; sd <= 1; sd += 2) mb_box(mb, v3(sd * 15.0f - 0.2f, by, Z1 - 0.2f), v3(sd * 15.0f + 0.2f, by + 10.0f, Z1 + 0.1f), cyan);
    /* the roof: flat, a pink rim; lamps in party colours under it */
    solid(mb, v3(0, 0, 0), 0, v3(-X - 1.0f, by + H, Z0 - 1.0f), v3(X + 1.0f, by + H + 0.7f, Z1 + 1.0f), 0x1a1424, 1.0f);
    mb_box(mb, v3(-X - 1.1f, by + H + 0.2f, Z0 - 1.1f), v3(X + 1.1f, by + H + 0.5f, Z1 + 1.1f), pink);
    {
        static const u32 lamp[5] = {0x9A3A5C, 0x3C7C8C, 0xD9A52B, 0x60f070, 0xb070ff};
        int n = 0;
        for (f32 z = Z0 + 4.0f; z < Z1 - 2.0f; z += 6.0f)
            for (f32 x = -X + 4.0f; x < X - 2.0f; x += 7.0f, n++) {
                mb_box(mb, v3(x - 0.6f, by + H - 0.7f, z - 0.6f), v3(x + 0.6f, by + H - 0.05f, z + 0.6f), 0x2a2a30);
                mb_box(mb, v3(x - 0.45f, by + H - 0.9f, z - 0.45f), v3(x + 0.45f, by + H - 0.7f, z + 0.45f), lamp[n % 5]);
            }
    } /* (round 74b: the mirror ball is dj.c's - it turns) */
    { /* round 74b: 6 moving-head lights under the ceiling (dj.c shines their cones) */
        static const f32 hx[6] = {-15.0f, -5.0f, 5.0f, 15.0f, -10.0f, 10.0f}, hz[6] = {-2.0f, -2.0f, -2.0f, -2.0f, 12.0f, 12.0f};
        for (int k = 0; k < 6; k++) {
            mb_box(mb, v3(hx[k] - 0.15f, by + 12.9f, hz[k] - 0.15f), v3(hx[k] + 0.15f, by + H, hz[k] + 0.15f), 0x2a2a30);
            mb_box(mb, v3(hx[k] - 0.7f, by + 12.2f, hz[k] - 0.7f), v3(hx[k] + 0.7f, by + 12.9f, hz[k] + 0.7f), 0x18181c);
        }
    }
    /* neon stripes along the inside of the walls */
    mb_box(mb, v3(-X + T, by + 6.0f, Z0 + T), v3(X - T, by + 6.3f, Z0 + T + 0.1f), cyan);
    for (int sd = -1; sd <= 1; sd += 2) {
        f32 xi = sd < 0 ? -X + T : X - T - 0.1f;
        mb_box(mb, v3(xi, by + 6.0f, Z0 + T), v3(xi + 0.1f, by + 6.3f, -2.0f), cyan);
        mb_box(mb, v3(xi, by + 6.0f, 5.0f), v3(xi + 0.1f, by + 6.3f, Z1 - T), cyan);
    }
    /* the DJ booth at the back: a black desk with a pink front and a Jolly Roger, two turntables, a mixer, a laptop; the DJ
     * (Redbeard) stands behind it at z -7.8 and looks out over the crowd */
    static const char *skull[5] = {"01110", "10101", "11111", "01110", "01010"};
    {
        f32 z0 = -6.2f, z1 = -4.0f, yt = by + 3.4f;
        mb_box(mb, v3(-6.5f, by, z0), v3(6.5f, yt, z1), 0x141418);
        cbox(v3(-6.5f, by, z0), v3(6.5f, yt, z1));
        mb_box(mb, v3(-6.5f, by + 0.6f, z1), v3(6.5f, by + 1.0f, z1 + 0.12f), pink);
        mb_box(mb, v3(-6.5f, by + 2.8f, z1), v3(6.5f, by + 3.1f, z1 + 0.12f), cyan);
        for (int r = 0; r < 5; r++)
            for (int cc = 0; cc < 5; cc++)
                if (skull[r][cc] == '1') mb_box(mb, v3(1.0f - cc * 0.4f - 0.4f, by + 2.5f - r * 0.3f, z1), v3(1.0f - cc * 0.4f, by + 2.8f - r * 0.3f, z1 + 0.2f), 0xE8E6DC);
        for (int k = -1; k <= 1; k += 2) { /* turntables: plinth + black record + coloured label */
            mb_box(mb, v3(k * 3.4f - 1.6f, yt, z0 + 0.2f), v3(k * 3.4f + 1.6f, yt + 0.25f, z1 - 0.2f), 0x8a8a92);
            mb_box(mb, v3(k * 3.4f - 1.1f, yt + 0.25f, z0 + 0.0f + 0.3f), v3(k * 3.4f + 1.1f, yt + 0.33f, z1 - 0.3f), 0x101012);
            mb_box(mb, v3(k * 3.4f - 0.35f, yt + 0.33f, -5.45f), v3(k * 3.4f + 0.35f, yt + 0.37f, -4.75f), k < 0 ? pink : yel);
        }
        mb_box(mb, v3(-1.0f, yt, z0 + 0.3f), v3(1.0f, yt + 0.5f, z1 - 0.3f), 0x2a2a30); /* the mixer, its sliders */
        for (int k = 0; k < 5; k++) mb_box(mb, v3(-0.8f + k * 0.38f, yt + 0.5f, -5.5f), v3(-0.62f + k * 0.38f, yt + 0.75f, -5.2f), g_colors[k * 2]);
        mb_box(mb, v3(5.4f, yt, -6.0f), v3(6.3f, yt + 0.12f, -4.8f), 0x606068); /* the laptop */
        mb_box(mb, v3(5.4f, yt + 0.12f, -6.0f), v3(5.5f, yt + 1.0f, -4.8f), 0x404048);
        mb_box(mb, v3(5.5f, yt + 0.25f, -5.9f), v3(5.52f, yt + 0.9f, -4.9f), cyan);
    }
    for (int k = -1; k <= 1; k += 2) { /* speaker towers either side of the booth (3 cabinets each, pink cones) */
        f32 x = k * 10.5f;
        mb_box(mb, v3(x - 2.4f, by, -12.8f), v3(x + 2.4f, by + 10.5f, -9.6f), 0x16161a);
        cbox(v3(x - 2.4f, by, -12.8f), v3(x + 2.4f, by + 10.5f, -9.6f));
        for (int q = 0; q < 3; q++) {
            f32 cy = by + 1.8f + q * 3.4f;
            mb_box(mb, v3(x - 1.5f, cy - 1.4f, -9.6f), v3(x + 1.5f, cy + 1.4f, -9.45f), 0x3a3a42);
            mb_box(mb, v3(x - 1.0f, cy - 0.95f, -9.45f), v3(x + 1.0f, cy + 0.95f, -9.3f), 0x26262a);
            mb_box(mb, v3(x - 0.35f, cy - 0.3f, -9.3f), v3(x + 0.35f, cy + 0.3f, -9.15f), pink);
        }
    }
    { /* a big DJ RØDSKÆG neon sign up on the roof, read from the town below (+z) and from the crater (-z) */
        f32 y0 = by + H + 0.7f, BW = 22.0f, BH = 7.6f, px = 0.92f;
        for (int k = -1; k <= 1; k += 2)
            mb_box(mb, v3(k * 16.0f - 0.4f, y0 - 0.2f, -0.4f), v3(k * 16.0f + 0.4f, y0 + 1.2f, 0.4f), 0x2a2a2e);
        y0 += 1.0f;
        mb_box(mb, v3(-BW - 0.6f, y0, -0.35f), v3(BW + 0.6f, y0 + BH + 0.6f, 0.35f), pink);
        mb_box(mb, v3(-BW, y0 + 0.6f, -0.45f), v3(BW, y0 + BH, 0.45f), 0x101014);
        dj_sign_text(mb, "DJ REDBEARD", y0 + 1.4f, 0.45f, 1, px, yel);
        dj_sign_text(mb, "DJ REDBEARD", y0 + 1.4f, -0.45f, 0, px, yel);
        int n = 0; /* light bulbs along the top and the bottom */
        for (f32 x = -BW + 0.4f; x <= BW; x += 1.75f, n++)
            for (int e = 0; e < 2; e++) {
                f32 y = e ? y0 + BH + 0.3f : y0 + 0.3f;
                u32 c = (n + e) & 1 ? cyan : 0xffffff;
                mb_box(mb, v3(x - 0.25f, y - 0.25f, -0.6f), v3(x + 0.25f, y + 0.25f, 0.6f), c);
            }
    }
    roof_pad(mb, 0, by + H + 0.7f, 10.8f); /* a helicopter pad on the roof in front of the sign, a ladder up from the deck */
    frame_ladder(mb, 18.5f, Z1 + 1.45f, by + 0.15f, by + H + 0.7f, 0, 1);
    { /* the deck: planks on stilts out over the slope, a railing round it */
        mb_texture(mb, t_planks);
        mb_box_tiled(mb, v3(-DJ_DX, by - 0.6f, Z1), v3(DJ_DX, by + 0.15f, DJ_DECK), 0xffffff, 8.0f);
        mb_texture(mb, 0);
        cbox(v3(-DJ_DX, by - 0.6f, Z1), v3(DJ_DX, by + 0.15f, DJ_DECK));
        for (f32 x = -DJ_DX + 1.0f; x <= DJ_DX; x += 8.0f) /* stilts down to the ground, cross beams */
            for (f32 z = Z1 + 4.0f; z <= DJ_DECK; z += 9.0f) {
                f32 g = site_ground(x, z) - 1.0f;
                if (g > by - 1.0f) continue;
                mb_box(mb, v3(x - 0.5f, g, z - 0.5f), v3(x + 0.5f, by - 0.6f, z + 0.5f), 0x5a3a22);
                cbox(v3(x - 0.5f, g, z - 0.5f), v3(x + 0.5f, by - 0.6f, z + 0.5f));
            }
        for (f32 z = Z1 + 4.0f; z <= DJ_DECK; z += 9.0f) mb_box(mb, v3(-DJ_DX, by - 1.4f, z - 0.3f), v3(DJ_DX, by - 0.6f, z + 0.3f), 0x4a3020);
        const f32 RH = 2.4f;
        mb_box(mb, v3(-DJ_DX, by + 0.15f, DJ_DECK - 0.3f), v3(DJ_DX, by + RH, DJ_DECK), 0x6a4a28);
        cbox(v3(-DJ_DX, by + 0.15f, DJ_DECK - 0.3f), v3(DJ_DX, by + RH, DJ_DECK));
        for (int sd = -1; sd <= 1; sd += 2) {
            f32 x0 = sd < 0 ? -DJ_DX : DJ_DX - 0.3f;
            mb_box(mb, v3(x0, by + 0.15f, Z1), v3(x0 + 0.3f, by + RH, DJ_DECK), 0x6a4a28);
            cbox(v3(x0, by + 0.15f, Z1), v3(x0 + 0.3f, by + RH, DJ_DECK));
        }
        for (f32 x = -DJ_DX; x <= DJ_DX + 0.1f; x += 1.5f) /* neon on the railing */
            mb_box(mb, v3(x - 0.15f, by + RH, DJ_DECK - 0.35f), v3(x + 0.15f, by + RH + 0.2f, DJ_DECK + 0.05f), ((int)((x + DJ_DX) / 1.5f) & 1) ? pink : cyan);
    }
    /* the crowd: rows in the hall and on the deck, all facing the booth (dj.c: they stand still, dance or boo) */
    {
        int grp = shop_group();
        static const f32 cx[4] = {-15.0f, -5.0f, 5.0f, 15.0f}, cz[4] = {3.0f, 7.5f, 12.0f, 16.5f};
        int k = 0;
        for (int j = 0; j < 4; j++)
            for (int i = 0; i < 4; i++, k++)
                add_post(v3(cx[i] + ((k * 7) % 5 - 2) * 0.6f, by + 0.15f, cz[j] + ((k * 3) % 5 - 2) * 0.4f), 0, -1, POST_DANCER, grp, 0);
        static const f32 dx[5] = {-18.0f, -9.0f, 0.0f, 9.0f, 18.0f}, dz[2] = {26.0f, 34.0f};
#if (defined(__3DS__) && !defined(BRW_N3DS)) || defined(GEKKO)
        for (int j = 0; j < 1; j++) /* (round 74b: the 3DS/Wii - half the crowd out on the deck: each figure costs CPU) */
#else
        for (int j = 0; j < 2; j++)
#endif
            for (int i = 0; i < 5; i++, k++)
                add_post(v3(dx[i] + ((k * 7) % 5 - 2) * 0.6f, by + 0.15f, dz[j] + ((k * 3) % 5 - 2) * 0.5f), 0, -1, POST_DANCER, grp, 0);
    }
    add_post(v3(-X - 2.6f, by + 0.15f, 9.0f), -1, 0, POST_MERCHANT, 12, 0); /* (the pirate merchant from the old shack, by the door) */
    post_fixed();
    if (g_cxf) {
        g_w->dj_on = 1;
        g_w->dj_xf = *g_cxf;
        g_w->dj_booth = m4_point(g_cxf, v3(0, by + 0.15f, -7.8f));
        g_w->dj_front = m4_point(g_cxf, v3(0, by + 0.15f, -1.6f));
        g_w->dj_c = m4_point(g_cxf, v3(0, by, (Z0 + DJ_DECK) * 0.5f));
        g_w->dj_hx = DJ_DX + 0.5f, g_w->dj_hz = (DJ_DECK - Z0) * 0.5f;
        g_w->dj_eye = m4_point(g_cxf, v3(0, by + 8.4f, -12.9f));
        g_w->dj_look = m4_point(g_cxf, v3(0, by + 0.5f, 26.0f));
    }
}

/* round 70: the Octan workshop - a big white garage in the petrol station's colours (red band, green roof
 * edge, OCTAN over the opening and on a tall pole), with a 22 wide opening to the road (-z) so Redbeard can drive his
 * car in and park it in one of two bays (World.gar_*: kept and saved like the car park) and still walk out past it.
 * Inside: a tool bench, tyre stacks, red cabinets; asphalt out to the road; Octan mechanics stroll about (POST_MECHANIC). */
static f32 g_gar_lx = 1e9f, g_gar_lz = 1e9f; /* the site (local), set by worldgen */
static void octan_workshop(MeshBuilder *mb, const Mat4 *xf) {
    const f32 W = 16.0f, Z0 = -10.0f, Z1 = 16.0f, H = 10.0f, T = 0.8f, OW = 11.0f, OH = 7.6f;
    f32 by = g_by;
    /* a stone foundation under the whole floor (flat inside, nothing floats on a slope) */
    tbox(mb, t_stone, v3(-W - T, by - 12, Z0 - T), v3(W + T, by + 0.12f, Z1 + T), 0x9a968c, 9.6f);
    cbox(v3(-W - T, by - 12, Z0 - T), v3(W + T, by + 0.12f, Z1 + T));
    { /* the forecourt: asphalt from the opening out over the gap to the road (following the ground, like the station's) */
        const int NX = 8, NZ = 6;
        f32 za0 = -36.0f, za1 = Z0 - T;
        for (int i = 0; i < NX; i++)
            for (int j = 0; j < NZ; j++) {
                f32 xa = -W - T + 2 * (W + T) * i / NX, xb = -W - T + 2 * (W + T) * (i + 1) / NX;
                f32 za = za0 + (za1 - za0) * j / NZ, zb = za0 + (za1 - za0) * (j + 1) / NZ;
                f32 h[4] = {site_ground(xa, za), site_ground(xa, zb), site_ground(xb, zb), site_ground(xb, za)};
                for (int k = 0; k < 4; k++) h[k] += fabsf(h[k] - by) > 0.3f ? 0.4f : 0.12f;
                mb_quad(mb, v3(xa, h[0], za), v3(xa, h[1], zb), v3(xb, h[2], zb), v3(xb, h[3], za), ((i + j) & 1) ? 0x505054 : 0x4a4a4e, 1.0f);
            }
    }
    /* the floor inside: steel tread plate (19-12, tools/art/metal_plate.png - was 56 flat quads), the two bays marked in white and yellow */
    if (art_tex(ART_METAL)) {
        mb_texture(mb, art_tex(ART_METAL));
        mb_quad_uv(mb, v3(-W, by + 0.14f, Z0), v3(-W, by + 0.14f, Z1), v3(W, by + 0.14f, Z1), v3(W, by + 0.14f, Z0), 0, 0, 2 * W / 6.0f, (Z1 - Z0) / 6.0f, 0xb4b4b0, 1.0f);
        mb_texture(mb, 0);
    } else mb_quad(mb, v3(-W, by + 0.14f, Z0), v3(-W, by + 0.14f, Z1), v3(W, by + 0.14f, Z1), v3(W, by + 0.14f, Z0), 0xb0b0ac, 1.0f);
    for (int k = -1; k <= 1; k++) /* bay lines */
        mb_box(mb, v3(k * 13.0f - 0.25f, by + 0.15f, Z0 + 1.0f), v3(k * 13.0f + 0.25f, by + 0.18f, 11.0f), k ? 0xE8E6DC : 0xD9A52B);
    /* walls: the back, the two sides, the front either side of the opening + the lintel over it */
    solid(mb, v3(0, 0, 0), 0, v3(-W - T, by, Z1), v3(W + T, by + H, Z1 + T), 0xE8E6DC, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(-W - T, by, Z0 - T), v3(-W, by + H, Z1), 0xE8E6DC, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(W, by, Z0 - T), v3(W + T, by + H, Z1), 0xE8E6DC, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(-W, by, Z0 - T), v3(-OW, by + H, Z0), 0xE8E6DC, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(OW, by, Z0 - T), v3(W, by + H, Z0), 0xE8E6DC, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(-OW, by + OH, Z0 - T), v3(OW, by + H, Z0), 0xE8E6DC, 8.0f);
    for (int k = -1; k <= 1; k += 2) /* yellow/black hazard edges up the opening */
        for (int st = 0; st < 6; st++)
            mb_box(mb, v3(k * OW - 0.35f, by + st * (OH / 6), Z0 - T - 0.05f), v3(k * OW + 0.35f, by + (st + 1) * (OH / 6), Z0 + 0.05f), (st & 1) ? 0x1b1b1b : 0xD9A52B);
    gate_frame(mb, OW + 0.4f, Z0 - T, by, OH, 0xE8E6DC, 0x2C6238);
    for (int sd = 0; sd < 2; sd++) for (int k = 0; k < 3; k++) house_side_window(mb, ART_WIN3, sd ? W + T : -W - T, sd, by + 3.0f, by + 6.6f, Z0 + 5.0f + k * 8.0f);
    /* the red band round the top, the green roof edge, the roof */
    mb_box(mb, v3(-W - T - 0.1f, by + H - 1.6f, Z0 - T - 0.1f), v3(W + T + 0.1f, by + H, Z1 + T + 0.1f), 0xA8261C);
    mb_box(mb, v3(-W - 1.6f, by + H, Z0 - 1.6f), v3(W + 1.6f, by + H + 0.7f, Z1 + 1.6f), 0x2C6238);
    cbox(v3(-W - 1.6f, by + H, Z0 - 1.6f), v3(W + 1.6f, by + H + 0.7f, Z1 + 1.6f));
    mb_box(mb, v3(-W, by + H - 0.3f, Z0), v3(W, by + H - 0.05f, Z1), 0xd8d8d8); /* (the ceiling seen from inside) */
    for (int k = 0; k < 3; k++) /* green stripes inside along the walls */
        mb_box(mb, v3(-W + 0.05f, by + 3.0f + k * 0.01f, Z0 + 0.5f), v3(-W + 0.12f, by + 3.8f, Z1 - 0.2f), 0x2C6238),
        mb_box(mb, v3(W - 0.12f, by + 3.0f, Z0 + 0.5f), v3(W - 0.05f, by + 3.8f, Z1 - 0.2f), 0x2C6238);
    octan_sign(mb, 0, by + H + 0.7f, Z0 - 0.6f, 9.0f, 4.0f, 0.4f);
    roof_pad(mb, 0, by + H + 0.7f, 5.5f); /* a helicopter pad on the roof, a ladder up the back wall (the gym's side) */
    frame_ladder(mb, 8.0f, Z1 + 1.95f, site_ground(8.0f, Z1 + 2.5f), by + H + 0.7f, 0, 1);
    /* the tool bench along the back wall, red cabinets, tyre stacks in the corners */
    mb_box(mb, v3(-10, by, Z1 - 2.6f), v3(10, by + 1.8f, Z1), 0x6a4a28);
    mb_box(mb, v3(-10.2f, by + 1.8f, Z1 - 2.8f), v3(10.2f, by + 2.1f, Z1), 0x9a9a9a);
    cbox(v3(-10.2f, by, Z1 - 2.8f), v3(10.2f, by + 2.1f, Z1));
    mb_box(mb, v3(-9, by + 3.2f, Z1 - 0.15f), v3(9, by + 7.0f, Z1), 0x30343a); /* the tool board */
    for (int k = 0; k < 7; k++) mb_box(mb, v3(-8 + k * 2.6f, by + 4.0f + (k & 1) * 1.2f, Z1 - 0.4f), v3(-7.2f + k * 2.6f, by + 5.8f + (k & 1) * 1.2f, Z1 - 0.15f), k % 3 ? 0xc8c8c8 : 0xA8261C);
    for (int k = -1; k <= 1; k += 2) {
        mb_box(mb, v3(k * W - (k > 0 ? 2.2f : -0.0f), by, Z1 - 7.0f), v3(k * W + (k > 0 ? 0.0f : 2.2f), by + 4.2f, Z1 - 3.0f), 0xA8261C); /* cabinet */
        cbox(v3(k > 0 ? W - 2.2f : -W, by, Z1 - 7.0f), v3(k > 0 ? W : -W + 2.2f, by + 4.2f, Z1 - 3.0f));
        f32 tx = k * (W - 1.6f), tz = Z1 - 1.6f;
        for (int t = 0; t < 4; t++) turned_at(mb, v3(tx, by + t * 0.9f, tz), 10, 1.35f, 1.35f, 0.8f, t & 1 ? 0x262829 : 0x1B1C1D, 1); /* tyres */
        cbox(v3(tx - 1.3f, by, tz - 1.3f), v3(tx + 1.3f, by + 3.6f, tz + 1.3f));
    }
    /* the tall pole with the OCTAN sign at the front corner (by the road, like the station's) */
    f32 ox = W + 4.0f, oz = -26.0f, oy = site_ground(ox, oz);
    for (int k = -1; k <= 1; k += 2) turned_at(mb, v3(ox + k * 3.0f, oy - 1.0f, oz), 8, 0.5f, 0.4f, 21.0f, 0x8C8E8C, 0);
    octan_sign(mb, ox, oy + 20.0f, oz, 6.5f, 4.6f, 0.5f);
    cbox(v3(ox - 0.6f, oy - 1.0f, oz - 0.6f), v3(ox + 0.6f, oy + 20.0f, oz + 0.6f));
    /* the mechanics: two inside, three out on the forecourt - they stroll about (peds.c) */
    int grp = shop_group();
    static const f32 mp[5][2] = {{-7, 8}, {8, 9}, {-12, -18}, {10, -16}, {0, -28}};
    for (int k = 0; k < 5; k++) add_post(v3(mp[k][0], (mp[k][1] > Z0 ? by : site_ground(mp[k][0], mp[k][1])) + 0.2f, mp[k][1]), 0, -1, POST_MECHANIC, grp, 0);
    /* round 70: the car builder (Octan) outside by the opening; the glass door in it (shut: a wall; drive.c opens it for a built car) */
    add_post(v3(OW + 3.5f, site_ground(OW + 3.5f, Z0 - 4.0f) + 0.2f, Z0 - 4.0f), 0, -1, POST_CARBUILDER, grp, 0);
    g_w->gdoor_o = m4_point(xf, v3(0, by + OH, Z0 - T * 0.5f));
    g_w->gdoor_hw = OW, g_w->gdoor_h = OH;
    g_w->gdoor_t0 = g_nct;
    cquad(v3(-OW, by, Z0 - T * 0.5f), v3(-OW, by + OH, Z0 - T * 0.5f), v3(OW, by + OH, Z0 - T * 0.5f), v3(OW, by, Z0 - T * 0.5f), S_WALL);
    g_w->gdoor_nt = g_nct - g_w->gdoor_t0;
    /* the parking room inside (world): a car here is kept at a restart and saved */
    g_w->gar_c = m4_point(xf, v3(0, by, 1.0f));
    g_w->gar_u = v3(xf->m[0], 0, xf->m[2]);
    g_w->gar_hu = W - 1.0f, g_w->gar_hv = 10.5f;
}

/* 16-12: houses taken away (world x, z of the building) - by the harbour, so the ships and the harbour are seen */
static const f32 k_house_gone[][2] = {{-1405.0f, 237.0f}, /* (the café by the beach path; footpaths) */ {-2167.0f, 66.0f}, {-2152.0f, 118.0f}, /* 16-12: for the car park house (parkhouse.c) and the town tower's new place: */
                                      {-1836.0f, 34.0f}, {-1748.0f, 43.0f}, {-1755.0f, 93.0f}, {-1819.0f, 166.0f},
                                      {-1807.0f, 117.0f}, /* (16-12: the town tower's first house - the tower moved on to ~(-1893, 10)) */
                                      {-2025.0f, 308.0f}}; /* (19-12 (3): a shop half in the hillside, in the way) */
static const char *g_bld_what = "";
static void place_building(int kind, f32 lx, f32 lz, int q, f32 hx) {
    g_bld_what = "";
    const u32 stone0 = t_stone; /* (these are built of our own stone) */
    if (art_tex(ART_W_STONE)) t_stone = art_tex(ART_W_STONE);
    int lit = kind == 1 || kind == 4 || kind == 10 || kind == 13 || kind == 16 || kind == 19 || kind == 21 || kind == 22 || kind == 24 || kind == 25 || kind == 2;
    /* (22-12: a lamp over the door at night - shops and the town's special houses; kind 2's plain houses and the like turn it off) */
    int gone = 0, cv0 = g_ncv, ct0 = g_nct, np0 = g_w->nposts, nl0 = g_w->nlamps, ni0 = g_w->ninst, nb0 = g_w->nbrk;
    for (int k = 0; k < (int)(sizeof k_house_gone / sizeof *k_house_gone); k++)
        gone |= fabsf(g_ic.x + lx - k_house_gone[k][0]) < 3.0f && fabsf(g_ic.z + lz - k_house_gone[k][1]) < 3.0f;
    f32 base = isl_h(lx, lz);
    MeshBuilder mb;
    mb_begin(&mb, g_a, 110.0f);
    g_by = base;
    f32 c = (q == 0) ? 1 : (q == 2) ? -1 : 0, s = (q == 1) ? 1 : (q == 3) ? -1 : 0;
    Vec3 p = v3(g_ic.x + lx, 0, g_ic.z + lz);
    if (kind == 2 && fabsf(lx - g_barr_lx) < 1.0f && fabsf(lz - g_barr_lz) < 1.0f) { /* the barracks: its front (-z) turned towards
                                                                                     * Redbeard's base (it was only seen
                                                                                     * coming down from the volcano) */
        f32 dx = BARR_LOOK_X - p.x, dz = BARR_LOOK_Z - p.z, l = sqrtf(dx * dx + dz * dz);
        if (l > 1) { s = -dx / l; c = -dz / l; }
        if (plat_getenv("BRW_SITES")) LOG("barracks: quarter %d, front now %.2f %.2f", q, dx / l, dz / l);
    }
    if (kind == 25) s = g_dj_fx, c = g_dj_fz; /* round 74: the DJ club's front out over the slope */
    if (kind == 2 && fabsf(lx - g_pol_lx) < 1.0f && fabsf(lz - g_pol_lz) < 1.0f) { /* 18-12: the police station's front (-z) straight at the road */
        f32 gx = road_dist(lx + 1, lz) - road_dist(lx - 1, lz), gz = road_dist(lx, lz + 1) - road_dist(lx, lz - 1), gl = sqrtf(gx * gx + gz * gz) + 1e-4f;
        s = gx / gl, c = gz / gl; /* (front (-s, -c) = down the slope of the distance: towards the road) */
    }
    if (kind == 2 && fabsf(lx - g_bill_lx) < 1.0f && fabsf(lz - g_bill_lz) < 1.0f) { /* 16-12: the billboard turned 45 degrees,
        * its face to the street corner (south-east) - whichever way round is the smaller turn */
        const f32 r = 0.70710678f;
        f32 sa = s * r + c * r, ca = c * r - s * r, sb = s * r - c * r, cb = c * r + s * r; /* (+45 / -45) */
        f32 ta = fabsf(sa * 0.81f - ca * 0.59f), tb = fabsf(sb * 0.81f - cb * 0.59f);
        if (ta >= tb) s = sa, c = ca; else s = sb, c = cb;
        /* (18-12 v3: it stays where it stood - the sky ramp winds in behind it, worldgen moved the party house) */
        if (plat_getenv("BRW_SITES"))
            for (f32 fz = -7.0f; fz <= 7.01f; fz += 3.5f)
                for (f32 fx = -18.0f; fx <= 18.01f; fx += 3.0f) {
                    f32 qx = lx + c * fx + s * fz, qz = lz - s * fx + c * fz;
                    if (sky_blocks(qx + g_ic.x, qz + g_ic.z, isl_h(qx, qz) + 32.0f, 0.0f)) LOG("billboard: under the sky ramp at %.0f %.0f", qx + g_ic.x, qz + g_ic.z);
                }
    }
    Mat4 xf = {{c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, p.x, p.y, p.z, 1}};
    g_cxf = &xf;
    /* a foundation block so nothing floats on uneven ground */
    {
        f32 px = kind == 0 ? 63 : kind == 1 ? 27 : (kind == 2 || kind == 10) ? 17 : kind == 4 ? 22 : kind == 7 ? 17 : kind == 13 ? 21 : kind == 16 ? 13 : 0;
        f32 pz = kind == 0 ? 63 : kind == 1 ? 23 : (kind == 2 || kind == 10) ? 12 : kind == 4 ? 22 : kind == 7 ? 13 : kind == 13 ? 12 : kind == 16 ? 10 : 0;
        (void)hx;
        if (kind == 2 && fabsf(lx - g_ramp_lx) < 1.0f && fabsf(lz - g_ramp_lz) < 1.0f) px = 0; /* (the ramp: no stone plinth) */
        if (kind == 2 && fabsf(lx - g_witch_lx) < 1.0f && fabsf(lz - g_witch_lz) < 1.0f) px = 0; /* (the witch's tree: nothing) */
        if (kind == 2 && fabsf(lx - g_town_lx) < 1.0f && fabsf(lz - g_town_lz) < 1.0f) px = 0; /* (the town tower: its own) */
        if (kind == 2 && fabsf(lx - g_gar_lx) < 1.0f && fabsf(lz - g_gar_lz) < 1.0f) px = 0; /* (the workshop: its own) */
        if (kind == 2 && fabsf(lx - g_bill_lx) < 1.0f && fabsf(lz - g_bill_lz) < 1.0f) px = 0; /* (the billboard: its own platform) */
        if (kind == 2 && fabsf(lx - g_art_lx) < 1.0f && fabsf(lz - g_art_lz) < 1.0f) px = 0;
        if (kind == 2 && fabsf(lx - g_plate_lx) < 1.0f && fabsf(lz - g_plate_lz) < 1.0f) px = 0; /* (the plate shop: its own floor) */
        if (kind == 2 && ((fabsf(lx - g_gshop_lx) < 1.0f && fabsf(lz - g_gshop_lz) < 1.0f) || (fabsf(lx - g_gshop3_lx) < 1.0f && fabsf(lz - g_gshop3_lz) < 1.0f))) px = 21, pz = 15; /* (17-12: the bigger gun shop; 22-12: the 3rd) */
        if (kind == 10 && fabsf(lx - g_gshop2_lx) < 1.0f && fabsf(lz - g_gshop2_lz) < 1.0f) px = 21, pz = 15; /* (20-12: the 2nd gun shop) */
        if (kind == 10 && fabsf(lx - g_pushop_lx) < 1.0f && fabsf(lz - g_pushop_lz) < 1.0f) px = 21, pz = 15; /* (20-12: the power-up shop) */
        if (kind == 2 && fabsf(lx - g_pol_lx) < 1.0f && fabsf(lz - g_pol_lz) < 1.0f) px = 0; /* (the police station: its own paving) */
        if (kind == 2 && fabsf(lx - g_bank_lx) < 1.0f && fabsf(lz - g_bank_lz) < 1.0f) px = 18, pz = 15; /* (19-12: the bank is deeper) */
        if (kind == 2 && fabsf(lx - g_kg_lx) < 1.0f && fabsf(lz - g_kg_lz) < 1.0f) px = 18, pz = 13; /* (19-12: the kindergarten) */
        if (px > 0) {
            tbox(&mb, t_stone, v3(-px, base - 12, -pz), v3(px, base + 0.12f, pz), 0x9a968c, 9.6f);
            cbox(v3(-px, base - 12, -pz), v3(px, base + 0.12f, pz));
        }
    }
    switch (kind) {
    case 0: admiral_fort(&mb); break;
    case 1: math_school(&mb); g_bld_what = "math school"; break; /* 16-12: the trading post is the pirate maths school */
    case 2: {
        if ((fabsf(lx - g_witch_lx) < 1.0f && fabsf(lz - g_witch_lz) < 1.0f) || (fabsf(lx - g_town_lx) < 1.0f && fabsf(lz - g_town_lz) < 1.0f)) { /* round 69: gone -
                                                     * the witch's tree (islets.c) / the town tower (bridges.c) */
            rnd(), rnd(), rnd(); /* (the house's own 3: the rest of the island stays as it was) */
            lit = 0;
            break;
        }
        if (fabsf(lx - g_bill_lx) < 1.0f && fabsf(lz - g_bill_lz) < 1.0f) { /* 16-12: the billboard (the same 3 rnd() as a house) */
            rnd(), rnd(), rnd();
            billboard(&mb), lit = 0;
            if (plat_getenv("BRW_SITES")) LOG("billboard at %.0f %.1f %.0f, platform %.1f %.1f %.1f", p.x, base, p.z, g_w->bill_p.x, g_w->bill_p.y, g_w->bill_p.z);
            break;
        }
        if ((fabsf(lx - g_wc_lx) < 1.0f && fabsf(lz - g_wc_lz) < 1.0f) || (fabsf(lx - g_wc2_lx) < 1.0f && fabsf(lz - g_wc2_lz) < 1.0f)) { /* 16-12: the public toilet (the same 3 rnd() as a house) */
            rnd(), rnd(), rnd();
            public_toilet(&mb); g_bld_what = "toilet";
            break;
        }
        if (fabsf(lx - g_plate_lx) < 1.0f && fabsf(lz - g_plate_lz) < 1.0f) { /* 16-12: the number plate shop (the same 3 rnd() as a house) */
            rnd(), rnd(), rnd();
            plate_shop(&mb);
            if (plat_getenv("BRW_SITES")) LOG("plate shop at %.0f %.1f %.0f, garage %.1f %.1f %.1f", p.x, base, p.z, g_w->plate_c.x, g_w->plate_c.y, g_w->plate_c.z);
            break;
        }
        if (fabsf(lx - g_barr_lx) < 1.0f && fabsf(lz - g_barr_lz) < 1.0f) { /* round 62: the barracks (the same 3 rnd() as a house) */
            rnd(), rnd(), rnd();
            barracks(&mb);
            if (plat_getenv("BRW_SITES")) LOG("barracks at %.0f %.1f %.0f", p.x, base, p.z);
            break;
        }
        if (fabsf(lx - g_tail_lx) < 1.0f && fabsf(lz - g_tail_lz) < 1.0f) { /* round 65: the clothes shop (the house's own 3 rnd()) */
            int fl = 1 + (int)(rnd() % 3);
            u32 rgb = T->wall_rgb[rnd() % 3];
            rnd();
            clothes_shop(&mb, rgb, fl);
            if (plat_getenv("BRW_SITES")) LOG("clothes shop at %.0f %.1f %.0f (%d storeys)", p.x, base, p.z, fl);
            break;
        }
        if (fabsf(lx - g_clock_lx) < 1.0f && fabsf(lz - g_clock_lz) < 1.0f) { /* round 73: the clockmaker's (the house's own 3 rnd()) */
            int fl = 1 + (int)(rnd() % 3);
            u32 rgb = T->wall_rgb[rnd() % 3];
            rnd();
            clock_shop(&mb, rgb, fl);
            if (plat_getenv("BRW_SITES")) LOG("clockmaker at %.0f %.1f %.0f (%d storeys)", p.x, base, p.z, fl);
            break;
        }
        if (fabsf(lx - g_wind_lx) < 1.0f && fabsf(lz - g_wind_lz) < 1.0f) { /* the wind shop (the house's own 3 rnd()) */
            rnd();
            u32 rgb = T->wall_rgb[rnd() % 3];
            rnd();
            wind_shop(&mb, rgb);
            g_bld_what = "wind shop";
            break;
        }
        if (fabsf(lx - g_jet_lx) < 1.0f && fabsf(lz - g_jet_lz) < 1.0f) { /* the jetpack shop (the house's own 3 rnd()) */
            rnd();
            u32 rgb = T->wall_rgb[rnd() % 3];
            rnd();
            jet_shop(&mb, rgb);
            g_bld_what = "jetpack shop";
            break;
        }
        if (fabsf(lx - g_art_lx) < 1.0f && fabsf(lz - g_art_lz) < 1.0f) { /* the second paint shop (the house's own 3 rnd()) */
            rnd(), rnd(), rnd();
            paint_shop(&mb, 11.0f, 1);
            g_bld_what = "pattern paint shop";
            break;
        }
        if (fabsf(lx - g_taco_lx) < 1.0f && fabsf(lz - g_taco_lz) < 1.0f) { /* the taco stand (the house's own 3 rnd()) */
            rnd(), rnd(), rnd();
            taco_stand(&mb);
            g_bld_what = "taco stand";
            break;
        }
        if (fabsf(lx - g_fish_lx) < 1.0f && fabsf(lz - g_fish_lz) < 1.0f) { /* the ROTTEN FISH stand (the house's own 3 rnd()) */
            rnd(), rnd(), rnd();
            fish_stand(&mb);
            g_bld_what = "fish stand";
            break;
        }
        if (fabsf(lx - g_radio_lx) < 1.0f && fabsf(lz - g_radio_lz) < 1.0f) { /* 16-12: Radio Bricks (the house's own 3 rnd()) */
            int fl = 1 + (int)(rnd() % 3);
            u32 rgb = T->wall_rgb[rnd() % 3];
            rnd();
            radio_station(&mb, rgb, fl);
            if (plat_getenv("BRW_SITES")) LOG("radio station at %.0f %.1f %.0f (%d storeys), mic %.1f %.1f %.1f", p.x, base, p.z, fl, g_w->radio_c.x, g_w->radio_c.y, g_w->radio_c.z);
            break;
        }
        if (fabsf(lx - g_burger_lx) < 1.0f && fabsf(lz - g_burger_lz) < 1.0f) { /* 16-12: MC PIRAT (the house's own 3 rnd()) */
            rnd();
            u32 rgb = T->wall_rgb[rnd() % 3];
            rnd();
            burger_bar(&mb, rgb); g_bld_what = "burger bar";
            break;
        }
        if ((fabsf(lx - g_gshop_lx) < 1.0f && fabsf(lz - g_gshop_lz) < 1.0f) || (fabsf(lx - g_gshop3_lx) < 1.0f && fabsf(lz - g_gshop3_lz) < 1.0f)) { /* 16-12: the gun shop
                                                                                                                                                  * (22-12: and the 3rd; the house's own 3 rnd()) */
            rnd();
            u32 rgb = T->wall_rgb[rnd() % 3];
            rnd();
            gun_shop(&mb, rgb, 0);
            if (fabsf(lx - g_gshop3_lx) < 1.0f) g_bld_what = "gun shop 3";
            break;
        }
        if (fabsf(lx - g_gym_lx) < 1.0f && fabsf(lz - g_gym_lz) < 1.0f) { /* 18-12: PIRATFITNESS (the house's own 3 rnd()) */
            rnd(), rnd(), rnd();
            fitness(&mb);
            break;
        }
        if (fabsf(lx - g_kg_lx) < 1.0f && fabsf(lz - g_kg_lz) < 1.0f) { /* 19-12: Rødskæg Børnehave (the house's own 3 rnd()) */
            rnd(), rnd(), rnd();
            kindergarten(&mb);
            break;
        }
        if (fabsf(lx - g_statue_lx) < 1.0f && fabsf(lz - g_statue_lz) < 1.0f) { /* 20-12: the gold statue's plinth (the house's own 3 rnd()) */
            rnd(), rnd(), rnd();
            statue_plinth(&mb);
            g_bld_what = "gold statue";
            break;
        }
        if (fabsf(lx - g_bank_lx) < 1.0f && fabsf(lz - g_bank_lz) < 1.0f) { /* 19-12: Rødskæg Bank (the house's own 3 rnd()) */
            rnd(), rnd(), rnd();
            bank(&mb);
            break;
        }
        if (fabsf(lx - g_pol_lx) < 1.0f && fabsf(lz - g_pol_lz) < 1.0f) { /* 18-12: the police station (the house's own 3 rnd()) */
            rnd(), rnd(), rnd();
            police_station(&mb);
            break;
        }
        if (fabsf(lx - g_party_lx) < 1.0f && fabsf(lz - g_party_lz) < 1.0f) { /* round 72: the party house (the house's own 3 rnd()) */
            rnd(), rnd(), rnd();
            party_house(&mb);
            if (plat_getenv("BRW_SITES")) LOG("party house at %.0f %.1f %.0f, dance floor %.0f %.1f %.0f", p.x, base, p.z, g_w->party_c.x, g_w->party_c.y, g_w->party_c.z);
            break;
        }
        if (fabsf(lx - g_gar_lx) < 1.0f && fabsf(lz - g_gar_lz) < 1.0f) { /* round 70: the Octan workshop (the house's own 3 rnd()) */
            rnd(), rnd(), rnd();
            octan_workshop(&mb, &xf); g_bld_what = "octan workshop";
            if (plat_getenv("BRW_SITES")) LOG("octan workshop at %.0f %.1f %.0f, parking %.0f %.0f", p.x, base, p.z, g_w->gar_c.x, g_w->gar_c.z);
            break;
        }
        if (fabsf(lx - g_ramp_lx) < 1.0f && fabsf(lz - g_ramp_lz) < 1.0f) { /* round 60: the jump ramp (the same 3 rnd() as a house:
                                                                              * the rest of the island stays as it was) */
            rnd(), rnd(), rnd();
            jump_ramp(&mb, base), lit = 0;
            if (g_w->npu_spot < 32) /* a power-up at the top of the leap (the car picks it up in the air) */
                g_w->pu_spot[g_w->npu_spot++] = m4_point(&xf, v3(0, base + k_ramp_y[RAMP_N - 1] + 10.5f, k_ramp_z[RAMP_N - 1] + 22.0f));
            if (plat_getenv("BRW_SITES"))
                LOG("jump ramp: foot %.0f %.0f, lip %.0f %.1f %.0f", m4_point(&xf, v3(0, 0, k_ramp_z[0])).x, m4_point(&xf, v3(0, 0, k_ramp_z[0])).z,
                    m4_point(&xf, v3(0, 0, k_ramp_z[RAMP_N - 1])).x, base + k_ramp_y[RAMP_N - 1], m4_point(&xf, v3(0, 0, k_ramp_z[RAMP_N - 1])).z);
            break;
        }
        int fl = 1 + (int)(rnd() % 3);
        lit = 0; /* (a plain town house) */
        colonial(&mb, v3(0, 0, 0), -16, -11, 16, 11, fl, T->wall_rgb[rnd() % 3], 0);
        if (rnd() % 3 != 0) pirate_flag(&mb, -10, 0, base + fl * 11.0f + 22 * 0.45f - 1.0f, 0.8f); /* on the roof ridge */
        /* 21-12: LR's white flag (bricks.bpl sFlag) at the other end of every town house's ridge (breakable) */
        if (!gone) bpl_prop_at(&xf, "sFlag", "white", v3(10, base + fl * 11.0f + 22 * 0.45f - 1.0f, 0), v3(0, 0, -1), 1.3f, 0);
        break;
    }
    case 3:
        if (fabsf(lx - g_crush_lx) < 1.0f && fabsf(lz - g_crush_lz) < 1.0f) { crusher_yard(&mb); g_bld_what = "car crusher"; break; } /* (21-12) */
        hideout(&mb);
        break;
    case 25: dj_club(&mb); break; /* round 74 */
    case 4:
        market(&mb);
        add_post(v3(-10, g_by + 0.3f, -14.5f), 0, -1, POST_VENDOR, 1, 0); /* the weapon seller at the first stall */
        break;
    case 7: /* round 55f: the guard house is the admirals' fort's alone - here a plain two-storey house instead
             * (no rnd(): the rest of the island's buildings stay as they were) */
        colonial(&mb, v3(0, 0, 0), -16, -11, 16, 11, 2, T->wall_rgb[2], 0);
        break;
    case 10:
        if (fabsf(lx - g_gshop2_lx) < 1.0f && fabsf(lz - g_gshop2_lz) < 1.0f) { /* 20-12: the second gun shop (the shop's own 1 rnd()) */
            gun_shop(&mb, T->wall_rgb[rnd() % 3], 0);
            g_bld_what = "gun shop 2";
            break;
        }
        if (fabsf(lx - g_pushop_lx) < 1.0f && fabsf(lz - g_pushop_lz) < 1.0f) { /* 20-12: the power-up shop (the shop's own 1 rnd()) */
            gun_shop(&mb, T->wall_rgb[rnd() % 3], 1);
            g_bld_what = "power-up shop";
            break;
        }
        shop(&mb, T->wall_rgb[rnd() % 3]);
        break;
    case 11: islander_camp(&mb); break;
    case 12: sabre_tower(&mb); break;
    case 13: tavern(&mb); break;
    case 14: lighthouse(&mb); break;
    case 15: windmill(&mb); break;
    case 16: forge(&mb); break;
    case 17: shipyard(&mb); break;
    case 18: watchtower(&mb); break;
    case 19: fish_market(&mb); break;
    case 20: chapel(&mb); break;
    case 21: restaurant(&mb); break;
    case 22: octan_station(&mb, hx); break;
    case 24: paint_shop(&mb, hx, 0); break;
    }
    g_cxf = NULL;
    t_stone = stone0;
    Model *m = mb_finish(&mb, "building");
    if (gone) { /* (built as usual - the same rnd() drawn, the rest of the island stays as it was - then nothing of it kept) */
        g_ncv = cv0, g_nct = ct0, g_w->nposts = np0, g_w->nlamps = nl0, g_w->ninst = ni0, g_w->nbrk = nb0;
        if (plat_getenv("BRW_SITES")) LOG("house at %.0f %.0f taken away", p.x, p.z);
        g_by = CURB;
        return;
    }
    if (m) add_inst(m, xf, v3(p.x, base + 10, p.z), 60.0f);
    if (!strcmp(g_bld_what, "gold statue")) lit = 0;
    else if (m && g_w->nhouse < (int)(sizeof g_w->house / sizeof *g_w->house)) g_w->house[g_w->nhouse] = v3(p.x, base, p.z), g_w->house_top[g_w->nhouse++] = m->h->bmax[1];
    if (m && lit && g_w->nflamp < (int)(sizeof g_w->flamp / sizeof *g_w->flamp)) { /* 22-12: the door lamp - on the front (local -z) */
        f32 fz = MAX(m->h->bmin[2], -40.0f);
        g_w->flamp[g_w->nflamp] = m4_point(&xf, v3(0, base + 9.0f, fz - 0.8f));
        g_w->flamp_pool[g_w->nflamp++] = m4_point(&xf, v3(0, base, fz - 4.5f));
    }
    if (!strcmp(g_bld_what, "toilet") && !g_w->wc_room) wc_mirror_models(); /* 19-12 (3) */
    if (plat_getenv("BRW_SITES")) LOG("building kind %d at %.0f %.0f, door towards %.2f %.2f (%s)%s", kind, p.x, p.z, -xf.m[8], -xf.m[10], g_bld_what, m ? "" : " NO MODEL"); /* (19-12: where to test) */
    g_by = CURB;
}

/* The pirates' car park inside the palisade (in the base's frame: ax = its x axis, bz = its z axis, u/v the lot's
 * corners): asphalt that follows the ground, white bays along both long sides and a big white P in the middle.
 * The game keeps the cars Redbeard parks here when he dies or starts again (World.park_*). */
/* gu0..gu1: the driveway in from the gate (on the -v side): no bays in that row there */
static void parking_lot(f32 sx, f32 sz, Vec3 ax, Vec3 bz, f32 u0, f32 u1, f32 v0, f32 v1, f32 gu0, f32 gu1) {
    f32 uc = (u0 + u1) * 0.5f, vc = (v0 + v1) * 0.5f, hu = (u1 - u0) * 0.5f, hv = (v1 - v0) * 0.5f;
    f32 cx = sx + ax.x * uc + bz.x * vc, cz = sz + ax.z * uc + bz.z * vc; /* island-local centre */
    Vec3 o = v3(g_ic.x + cx, 0, g_ic.z + cz);
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, MAX(hu, hv) + 6.0f)) return;
#define LP(U, V, DY) v3(ax.x * (U) + bz.x * (V), isl_h(cx + ax.x * (U) + bz.x * (V), cz + ax.z * (U) + bz.z * (V)) + (DY), ax.z * (U) + bz.z * (V))
    const int NU = 22, NV = 7;
    for (int i = 0; i < NU; i++) /* the asphalt, a little chequered so it reads as a surface */
        for (int j = 0; j < NV; j++) {
            f32 ua = -hu + 2 * hu * i / NU, ub = -hu + 2 * hu * (i + 1) / NU, va = -hv + 2 * hv * j / NV, vb = -hv + 2 * hv * (j + 1) / NV;
            mb_quad(&mb, LP(ua, va, 0.15f), LP(ua, vb, 0.15f), LP(ub, vb, 0.15f), LP(ub, va, 0.15f), ((i + j) & 1) ? 0x4e4e52 : 0x48484c, 1.0f);
        }
    for (int sd = -1; sd <= 1; sd += 2) /* the bays: white lines in from both long sides (cars ~8 long, 4 wide), none in the driveway */
        for (f32 u = -hu + 1.0f; u <= hu - 1.0f; u += 8.0f) {
            if (sd < 0 && u + uc > gu0 - 1.0f && u + uc < gu1 + 1.0f) { u = gu1 + 1.0f - uc - 8.0f; continue; } /* (gate row: next line just past it) */
            f32 va = sd * hv, vb = sd * (hv - 11.0f), w = 0.25f;
            mb_quad(&mb, LP(u - w, sd < 0 ? va : vb, 0.2f), LP(u - w, sd < 0 ? vb : va, 0.2f), LP(u + w, sd < 0 ? vb : va, 0.2f),
                    LP(u + w, sd < 0 ? va : vb, 0.2f), 0xE8E6DC, 1.0f);
        }
    { /* the big P (4x5, read from the gate side: column 0 at +u) */
        static const char *P = "11101001111010001000";
        const f32 px = 3.2f;
        for (int r = 0; r < 5; r++)
            for (int c = 0; c < 4; c++) {
                if (P[r * 4 + c] != '1') continue;
                f32 ua = (2.0f - c) * px - px, ub = ua + px, va = (2.5f - r) * px - px, vb = va + px;
                mb_quad(&mb, LP(ua, va, 0.24f), LP(ua, vb, 0.24f), LP(ub, vb, 0.24f), LP(ub, va, 0.24f), 0xE8E6DC, 1.0f);
            }
    }
#undef LP
    Model *m = mb_finish(&mb, "car park");
    if (m) add_inst(m, m4_translate(o), v3(o.x, isl_h(cx, cz), o.z), MAX(hu, hv) + 4.0f);
    g_w->park_c = v3(o.x, isl_h(cx, cz), o.z);
    g_w->park_u = ax;
    g_w->park_hu = hu;
    g_w->park_hv = hv;
    if (plat_getenv("BRW_SITES")) LOG("car park at %.0f %.1f %.0f, %.0f x %.0f", o.x, g_w->park_c.y, o.z, hu * 2, hv * 2);
}

/* footpaths (cobbles) between the buildings of a cluster and out to the road - also lanes for the pedestrians */
static struct { f32 ax, az, bx, bz; } g_fp[64];
static int g_nfp;
static f32 fp_dist(f32 x, f32 z) { /* distance (island-local) to the nearest footpath */
    f32 best = 1e9f;
    for (int k = 0; k < g_nfp; k++) {
        f32 sx = g_fp[k].bx - g_fp[k].ax, sz = g_fp[k].bz - g_fp[k].az, l2 = sx * sx + sz * sz + 1e-4f;
        f32 t = CLAMP(((x - g_fp[k].ax) * sx + (z - g_fp[k].az) * sz) / l2, 0.0f, 1.0f);
        f32 dx = g_fp[k].ax + sx * t - x, dz = g_fp[k].az + sz * t - z;
        best = MIN(best, sqrtf(dx * dx + dz * dz));
    }
    return best;
}
#define FP_HW 2.2f
static void footpath(MeshBuilder *mb, Vec3 o, f32 ax, f32 az, f32 bx, f32 bz) {
    if (g_nfp >= 64) return;
    g_fp[g_nfp].ax = ax; g_fp[g_nfp].az = az; g_fp[g_nfp].bx = bx; g_fp[g_nfp].bz = bz; g_nfp++;
    f32 dx = bx - ax, dz = bz - az, len = sqrtf(dx * dx + dz * dz);
    if (plat_getenv("BRW_SITES")) LOG("footpath: %.0f %.0f to %.0f %.0f", g_ic.x + ax, g_ic.z + az, g_ic.x + bx, g_ic.z + bz);
    if (len < 1.0f) return;
    f32 ux = dx / len, uz = dz / len, sx = -uz * FP_HW, sz = ux * FP_HW;
    int n = (int)(len / 4.0f) + 1;
    mb_texture(mb, t_cobble);
    for (int k = 0; k < n; k++) { /* 4-long pieces following the ground */
        f32 t0 = len * k / n, t1 = len * (k + 1) / n;
        f32 x0 = ax + ux * t0, z0 = az + uz * t0, x1 = ax + ux * t1, z1 = az + uz * t1;
        Vec3 q[4] = {v3(x0 - sx - o.x, isl_h(x0 - sx, z0 - sz) + 0.16f, z0 - sz - o.z), v3(x1 - sx - o.x, isl_h(x1 - sx, z1 - sz) + 0.16f, z1 - sz - o.z),
                     v3(x1 + sx - o.x, isl_h(x1 + sx, z1 + sz) + 0.16f, z1 + sz - o.z), v3(x0 + sx - o.x, isl_h(x0 + sx, z0 + sz) + 0.16f, z0 + sz - o.z)};
        f32 uv[8] = {0, t0 / 4, 0, t1 / 4, 1, t1 / 4, 1, t0 / 4};
        u32 c4[4] = {0xd8d4c8, 0xd8d4c8, 0xd8d4c8, 0xd8d4c8};
        mb_quad4(mb, q, uv, c4);
        Vec3 qb[4] = {q[3], q[2], q[1], q[0]}; /* (both faces: the winding of a path in any direction) */
        f32 ub[8] = {1, t0 / 4, 1, t1 / 4, 0, t1 / 4, 0, t0 / 4};
        mb_quad4(mb, qb, ub, c4);
    }
    if (g_w->walk && g_w->walk_brk && g_w->nwalk + n + 2 < MAX_WALK) { /* people walk them too */
        for (int k = 0; k <= n; k++) {
            f32 t = len * k / n, x = ax + ux * t, z = az + uz * t;
            g_w->walk[g_w->nwalk] = v3(g_ic.x + x, isl_h(x, z) + 0.3f, g_ic.z + z);
            g_w->walk_brk[g_w->nwalk++] = k == n;
        }
    }
}
/* every building within R of (cx, cz) (island-local) joined up: from the road to the nearest building, then each one to the
 * nearest one already joined (a little tree of paths) */
static void footpaths(const Site *s, int ns, f32 cx, f32 cz, f32 R) {
    int idx[24], n = 0, joined[24] = {0};
    for (int i = 0; i < ns && n < 24; i++)
        if ((s[i].x - cx) * (s[i].x - cx) + (s[i].z - cz) * (s[i].z - cz) < R * R) idx[n++] = i;
    if (!n) return;
    MeshBuilder mb;
    Vec3 o = v3(cx, isl_h(cx, cz), cz);
    if (!mb_begin(&mb, g_a, R + 80.0f)) return;
    /* the road: the pavement's edge nearest the first building */
    int first = 0, rs = 0;
    f32 bd = 1e30f;
    for (int k = 0; k < n; k++) {
        f32 d = road_dist(s[idx[k]].x, s[idx[k]].z);
        if (d < bd) { bd = d; first = k; }
    }
    bd = 1e30f;
    for (int p = 0; p < g_npath; p++) {
        if (g_path[p].tunnel || g_path[p].board) continue;
        f32 dx = g_path[p].x - s[idx[first]].x, dz = g_path[p].z - s[idx[first]].z;
        if (dx * dx + dz * dz < bd) { bd = dx * dx + dz * dz; rs = p; }
    }
    f32 dl = sqrtf(bd) + 1e-3f, ex = (s[idx[first]].x - g_path[rs].x) / dl, ez = (s[idx[first]].z - g_path[rs].z) / dl;
    f32 rx = g_path[rs].x + ex * (ROAD_HW - 1.0f), rz = g_path[rs].z + ez * (ROAD_HW - 1.0f);
    #define EDGE_OF(k, tx, tz, OX, OZ) do { f32 qx = (tx) - s[idx[k]].x, qz = (tz) - s[idx[k]].z, ql = sqrtf(qx * qx + qz * qz) + 1e-3f;         f32 rr = MAX(s[idx[k]].hx, s[idx[k]].hz) * 0.75f; OX = s[idx[k]].x + qx / ql * rr; OZ = s[idx[k]].z + qz / ql * rr; } while (0)
    f32 fx, fz;
    EDGE_OF(first, rx, rz, fx, fz);
    footpath(&mb, o, rx, rz, fx, fz);
    joined[first] = 1;
    for (int it = 1; it < n; it++) { /* the next nearest building to any joined one */
        int bi = -1, bj = -1;
        f32 b2 = 1e30f;
        for (int i = 0; i < n; i++) {
            if (joined[i]) continue;
            for (int j = 0; j < n; j++) {
                if (!joined[j]) continue;
                f32 dx = s[idx[i]].x - s[idx[j]].x, dz = s[idx[i]].z - s[idx[j]].z;
                if (dx * dx + dz * dz < b2) { b2 = dx * dx + dz * dz; bi = i; bj = j; }
            }
        }
        if (bi < 0) break;
        f32 ax, az, bx, bz;
        EDGE_OF(bj, s[idx[bi]].x, s[idx[bi]].z, ax, az);
        EDGE_OF(bi, s[idx[bj]].x, s[idx[bj]].z, bx, bz);
        if (fabsf(g_ic.x + s[idx[bj]].x + 1405.0f) < 3.0f && fabsf(g_ic.z + s[idx[bj]].z - 237.0f) < 3.0f) ax = -1436.3f - g_ic.x, az = 213.0f - g_ic.z; /* (that café is gone: from the
                                                                                                                                      * beach path instead, k_bpath) */
        if ((bx - ax) * (bx - ax) + (bz - az) * (bz - az) > 30.0f * 30.0f) footpath(&mb, o, ax, az, bx, bz);
        else if (g_nfp < 64) g_fp[g_nfp].ax = ax, g_fp[g_nfp].az = az, g_fp[g_nfp].bx = bx, g_fp[g_nfp].bz = bz, g_nfp++; /* (houses this close: a stump on the grass that leads nowhere - only kept clear) */
        joined[bi] = 1;
    }
    #undef EDGE_OF
    Model *m = mb_finish(&mb, "footpaths");
    if (m) add_inst(m, m4_translate(v3(g_ic.x + o.x, 0, g_ic.z + o.z)), v3(g_ic.x + o.x, o.y, g_ic.z + o.z), R + 60.0f);
    if (plat_getenv("BRW_SITES")) LOG("footpaths: %d buildings, %d paths (road at %.0f %.0f)", n, g_nfp, g_ic.x + rx, g_ic.z + rz);
}

/* 16-12: a cobbled promenade along the south-east coast, just above the beach - from the pyramid's side round to
 * the east, below the knights' island - and the footpaths that ended near the water joined to it (coast_links, later).
 * Found by marching in from the sea along rays from the island's centre (CW_A0 .. CW_A1) to where the ground is CW_LEVEL high,
 * smoothed; no cobbles over roads (the lane goes on), a break round buildings and where it would be in the water. */
#define CW_A0 (115.0f * 0.0174533f)
#define CW_A1 (12.0f * 0.0174533f)
#define CW_LEVEL 3.4f
#define CW_HW 2.8f
#define CW_MAX 400
static Vec3 g_cw[CW_MAX]; /* island-local x, ground, z; y < -999: no promenade here */
static int g_ncw;
static void cw_quad(MeshBuilder *mb, Vec3 o, f32 ax, f32 az, f32 bx, f32 bz, f32 hw, f32 v0) {
    f32 dx = bx - ax, dz = bz - az, len = sqrtf(dx * dx + dz * dz);
    if (len < 0.05f) return;
    f32 sx = -dz / len * hw, sz = dx / len * hw;
    Vec3 q[4] = {v3(ax - sx - o.x, isl_h(ax - sx, az - sz) + 0.17f, az - sz - o.z), v3(bx - sx - o.x, isl_h(bx - sx, bz - sz) + 0.17f, bz - sz - o.z),
                 v3(bx + sx - o.x, isl_h(bx + sx, bz + sz) + 0.17f, bz + sz - o.z), v3(ax + sx - o.x, isl_h(ax + sx, az + sz) + 0.17f, az + sz - o.z)};
    f32 v1 = v0 + len / 4.0f, uv[8] = {0, v0, 0, v1, hw / 2.2f, v1, hw / 2.2f, v0};
    u32 c4[4] = {0xd8d4c8, 0xd8d4c8, 0xd8d4c8, 0xd8d4c8};
    mb_quad4(mb, q, uv, c4);
    Vec3 qb[4] = {q[3], q[2], q[1], q[0]};
    f32 ub[8] = {uv[6], uv[7], uv[4], uv[5], uv[2], uv[3], uv[0], uv[1]};
    mb_quad4(mb, qb, ub, c4);
}
static int cw_blocked(const Site *s, int ns, f32 x, f32 z) {
    for (int i = 0; i < ns; i++)
        if (fabsf(s[i].x - x) < s[i].hx + CW_HW + 2.0f && fabsf(s[i].z - z) < s[i].hz + CW_HW + 2.0f) return 1;
    return isl_h(x, z) < CW_LEVEL - 1.2f;
}
static void coast_walk(const Site *s, int ns) {
    const int N = (int)((CW_A0 - CW_A1) / 0.0075f);
    static f32 rr[CW_MAX];
    int n = MIN(N, CW_MAX);
    for (int i = 0; i < n; i++) { /* the coast along each ray: from the sea inwards to the first ground CW_LEVEL high */
        f32 a = CW_A0 + (CW_A1 - CW_A0) * i / (n - 1), ca = cosf(a), sa = sinf(a), r = ISL_HALF * 1.4f;
        while (r > 50.0f && isl_h(ca * r, sa * r) < CW_LEVEL) r -= 1.0f;
        rr[i] = r - 8.0f; /* (on the grass, a little in from the beach) */
    }
    g_ncw = 0;
    for (int i = 0; i < n; i++) { /* smoothed (the coast is wiggly) */
        f32 sum = 0, wsum = 0;
        for (int k = -6; k <= 6; k++) {
            int j = CLAMP(i + k, 0, n - 1);
            f32 wgt = 7.0f - fabsf((f32)k);
            sum += rr[j] * wgt, wsum += wgt;
        }
        f32 a = CW_A0 + (CW_A1 - CW_A0) * i / (n - 1), r = MIN(sum / wsum, rr[i]); /* (never out on the beach where it bulges in) */
        f32 x = cosf(a) * r, z = sinf(a) * r;
        g_cw[g_ncw++] = v3(x, cw_blocked(s, ns, x, z) ? -1000.0f : isl_h(x, z), z);
    }
    for (int i = 1; i + 1 < g_ncw; i++) /* (a lone point between two gaps: a gap) */
        if (g_cw[i - 1].y < -999.0f && g_cw[i + 1].y < -999.0f) g_cw[i].y = -1000.0f;
    Vec3 o = v3(g_cw[g_ncw / 2].x, 0, g_cw[g_ncw / 2].z);
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, 900.0f)) return;
    mb_texture(&mb, t_cobble);
    f32 v = 0;
    int quads = 0, lane = 0;
    for (int i = 0; i + 1 < g_ncw; i++) {
        Vec3 a = g_cw[i], b = g_cw[i + 1];
        int ok = a.y > -999.0f && b.y > -999.0f;
        int road = ok && (road_dist(a.x, a.z) < ROAD_HW + CW_HW || road_dist(b.x, b.z) < ROAD_HW + CW_HW);
        if (ok && !road) { cw_quad(&mb, o, a.x, a.z, b.x, b.z, CW_HW, v); quads++; }
        v = fmodf(v + 1.0f, 8.0f); /* (small texture coordinates: the model stores them as 16-bit fixed point) */
        if (g_w->walk && g_w->walk_brk && g_w->nwalk + 2 < MAX_WALK) { /* people walk along it (over the roads too) */
            if (a.y > -999.0f) {
                g_w->walk[g_w->nwalk] = v3(g_ic.x + a.x, isl_h(a.x, a.z) + 0.3f, g_ic.z + a.z);
                g_w->walk_brk[g_w->nwalk++] = !ok;
                lane++;
            }
        }
    }
    if (g_w->walk_brk && g_w->nwalk) g_w->walk_brk[g_w->nwalk - 1] = 1;
    int e = g_ncw - 1; /* its end in the east: on to the nearest road's pavement */
    while (e > 0 && g_cw[e].y < -999.0f) e--;
    int rs = -1;
    f32 bd = 110.0f * 110.0f;
    for (int p = 0; p < g_npath; p++) {
        f32 dx = g_path[p].x - g_cw[e].x, dz = g_path[p].z - g_cw[e].z, d = dx * dx + dz * dz;
        if (d >= bd || g_path[p].tunnel || g_path[p].board) continue;
        int free_way = 1;
        for (f32 t = 0.1f; t < 0.95f && free_way; t += 0.1f) free_way = !cw_blocked(s, ns, g_cw[e].x + dx * t, g_cw[e].z + dz * t);
        if (free_way) bd = d, rs = p;
    }
    if (rs >= 0 && bd > ROAD_HW * ROAD_HW) {
        f32 l = sqrtf(bd), ux = (g_path[rs].x - g_cw[e].x) / l, uz = (g_path[rs].z - g_cw[e].z) / l, len = l - ROAD_LANE - ROAD_WALK * 0.5f;
        int steps = (int)(len / 4.0f) + 1;
        if (g_w->walk && g_w->walk_brk && g_w->nwalk + steps + 2 < MAX_WALK) {
            if (g_w->nwalk && e == g_ncw - 1) g_w->walk_brk[g_w->nwalk - 1] = 0;
            for (int k = 0; k <= steps; k++) {
                f32 x = g_cw[e].x + ux * len * k / steps, z = g_cw[e].z + uz * len * k / steps;
                g_w->walk[g_w->nwalk] = v3(g_ic.x + x, isl_h(x, z) + 0.3f, g_ic.z + z);
                g_w->walk_brk[g_w->nwalk++] = k == steps;
            }
        }
        len = l - ROAD_HW + 0.5f; /* (the cobbles: to the pavement's edge) */
        for (int k = 0; k < steps; k++)
            cw_quad(&mb, o, g_cw[e].x + ux * len * k / steps, g_cw[e].z + uz * len * k / steps, g_cw[e].x + ux * len * (k + 1) / steps, g_cw[e].z + uz * len * (k + 1) / steps, CW_HW, fmodf(k * len / steps / 4.0f, 8.0f));
        if (plat_getenv("BRW_SITES")) LOG("coast promenade: its end %.0f %.0f joined to the road at %.0f %.0f", g_ic.x + g_cw[e].x, g_ic.z + g_cw[e].z, g_ic.x + g_path[rs].x, g_ic.z + g_path[rs].z);
    }
    Model *m = mb_finish(&mb, "coast promenade");
    if (m) add_inst(m, m4_translate(v3(g_ic.x + o.x, 0, g_ic.z + o.z)), v3(g_ic.x + o.x, 4.0f, g_ic.z + o.z), 700.0f);
    if (plat_getenv("BRW_SITES")) LOG("coast promenade: %d points, %d pieces, %d lane points, from %.0f %.0f to %.0f %.0f", g_ncw, quads, lane,
                                      g_ic.x + g_cw[0].x, g_ic.z + g_cw[0].z, g_ic.x + g_cw[g_ncw - 1].x, g_ic.z + g_cw[g_ncw - 1].z);
}
/* k_bpath as one band of cobbles with a lane along it, its last point on the promenade */
static void beach_path(void) {
    Vec3 pt[160];
    int n = 0;
    f32 ex = k_bpath[N_BPATH - 1][0] - g_ic.x, ez = k_bpath[N_BPATH - 1][1] - g_ic.z, bd = 25.0f * 25.0f;
    int e = -1;
    for (int i = 0; i < g_ncw; i++) {
        f32 dx = g_cw[i].x - ex, dz = g_cw[i].z - ez, d = dx * dx + dz * dz;
        if (g_cw[i].y > -999.0f && d < bd) bd = d, e = i;
    }
    if (e >= 0) ex = g_cw[e].x, ez = g_cw[e].z;
    for (int k = 0; k + 1 < N_BPATH; k++) {
        f32 ax = k_bpath[k][0] - g_ic.x, az = k_bpath[k][1] - g_ic.z, bx = k + 2 < N_BPATH ? k_bpath[k + 1][0] - g_ic.x : ex, bz = k + 2 < N_BPATH ? k_bpath[k + 1][1] - g_ic.z : ez;
        int m = (int)(sqrtf((bx - ax) * (bx - ax) + (bz - az) * (bz - az)) / 4.0f) + 1;
        for (int i = 0; i < m && n < 159; i++) pt[n++] = v3(ax + (bx - ax) * i / m, 0, az + (bz - az) * i / m);
    }
    pt[n++] = v3(ex, 0, ez);
    MeshBuilder mb;
    Vec3 o = pt[n / 2];
    if (!mb_begin(&mb, g_a, 400.0f)) return;
    mb_texture(&mb, t_cobble);
    Vec3 l0 = o, r0 = o;
    for (int i = 0; i < n; i++) {
        Vec3 a = pt[MAX(i - 1, 0)], b = pt[MIN(i + 1, n - 1)], d = v3_norm(v3_sub(b, a));
        f32 sx = -d.z * CW_HW, sz = d.x * CW_HW, x = pt[i].x, z = pt[i].z;
        Vec3 l = v3(x - sx - o.x, isl_h(x - sx, z - sz) + 0.18f, z - sz - o.z), r = v3(x + sx - o.x, isl_h(x + sx, z + sz) + 0.18f, z + sz - o.z);
        if (i > 0 && road_dist(x, z) > ROAD_HW - 3.0f) {
            f32 v = (f32)((i - 1) & 7), uv[8] = {0, v, 0, v + 1, CW_HW / 2.2f, v + 1, CW_HW / 2.2f, v}, ub[8] = {uv[6], uv[7], uv[4], uv[5], uv[2], uv[3], uv[0], uv[1]};
            u32 c4[4] = {0xd8d4c8, 0xd8d4c8, 0xd8d4c8, 0xd8d4c8};
            Vec3 q[4] = {l0, l, r, r0}, qb[4] = {r0, r, l, l0};
            mb_quad4(&mb, q, uv, c4), mb_quad4(&mb, qb, ub, c4);
        }
        l0 = l, r0 = r;
        if (g_w->walk && g_w->walk_brk && g_w->nwalk + 2 < MAX_WALK) {
            g_w->walk[g_w->nwalk] = v3(g_ic.x + x, isl_h(x, z) + 0.3f, g_ic.z + z);
            g_w->walk_brk[g_w->nwalk++] = i == n - 1;
        }
    }
    footpath(&mb, o, k_bpath2[0][0] - g_ic.x, k_bpath2[0][1] - g_ic.z, k_bpath2[1][0] - g_ic.x, k_bpath2[1][1] - g_ic.z);
    Model *m = mb_finish(&mb, "beach path");
    if (m) add_inst(m, m4_translate(v3(g_ic.x + o.x, 0, g_ic.z + o.z)), v3(g_ic.x + o.x, 7.0f, g_ic.z + o.z), 170.0f);
    if (plat_getenv("BRW_SITES")) LOG("beach path: %d points, ends on the promenade at %.0f %.0f", n, g_ic.x + ex, g_ic.z + ez);
}
/* the footpaths (and lanes) that end near the promenade (dead ends: no other lane's point near) joined to it by a short cobbled path */
static void coast_links(void) {
    if (!g_ncw || !g_w->walk || !g_w->walk_brk) return;
    MeshBuilder mb;
    Vec3 o = v3(g_cw[g_ncw / 2].x, 0, g_cw[g_ncw / 2].z);
    if (!mb_begin(&mb, g_a, 900.0f)) return;
    mb_texture(&mb, t_cobble);
    int nl = 0, nw0 = g_w->nwalk;
    for (int i = 0; i < nw0 && nl < 16; i++) {
        int first = i == 0 || g_w->walk_brk[i - 1], last = g_w->walk_brk[i];
        if (!first && !last) continue;
        Vec3 e = g_w->walk[i];
        f32 ex = e.x - g_ic.x, ez = e.z - g_ic.z;
        int dead = 1; /* (another lane's point near it: it joins something already) */
        int l0 = i, l1 = i;
        while (l0 > 0 && !g_w->walk_brk[l0 - 1]) l0--;
        while (l1 < nw0 - 1 && !g_w->walk_brk[l1]) l1++;
        for (int j = 0; j < nw0 && dead; j++) {
            if (j >= l0 && j <= l1) continue;
            f32 dx = g_w->walk[j].x - e.x, dz = g_w->walk[j].z - e.z;
            if (dx * dx + dz * dz < 6.0f * 6.0f) dead = 0;
        }
        if (!dead) continue;
        int bj = -1;
        f32 bd = 40.0f * 40.0f; /* (a path down to the water: short) */
        for (int j = 0; j < g_ncw; j++) {
            if (g_cw[j].y < -999.0f) continue;
            f32 dx = g_cw[j].x - ex, dz = g_cw[j].z - ez, d = dx * dx + dz * dz;
            if (d < bd) { bd = d; bj = j; }
        }
        if (bj < 0 || bd < 5.0f * 5.0f) continue;
        f32 bx = g_cw[bj].x, bz = g_cw[bj].z, len = sqrtf(bd);
        int steps = (int)(len / 4.0f) + 1;
        for (int k = 0; k < steps; k++) {
            f32 t0 = (f32)k / steps, t1 = (f32)(k + 1) / steps;
            cw_quad(&mb, o, ex + (bx - ex) * t0, ez + (bz - ez) * t0, ex + (bx - ex) * t1, ez + (bz - ez) * t1, FP_HW, k * len / steps / 4.0f);
        }
        if (g_w->nwalk + steps + 2 < MAX_WALK) {
            for (int k = 0; k <= steps; k++) {
                f32 t = (f32)k / steps, x = ex + (bx - ex) * t, z = ez + (bz - ez) * t;
                g_w->walk[g_w->nwalk] = v3(g_ic.x + x, isl_h(x, z) + 0.3f, g_ic.z + z);
                g_w->walk_brk[g_w->nwalk++] = k == steps;
            }
        }
        nl++;
        if (plat_getenv("BRW_SITES")) LOG("coast promenade: a path from %.0f %.0f joined to it (%.0f long)", e.x, e.z, len);
    }
    Model *m = mb_finish(&mb, "coast links");
    if (m) add_inst(m, m4_translate(v3(g_ic.x + o.x, 0, g_ic.z + o.z)), v3(g_ic.x + o.x, 4.0f, g_ic.z + o.z), 700.0f);
}

/* Paths in and round the admiral's fort (round 36): a ring just inside the white fence, a spoke from every opening in
 * to the ring, and from the road (pavement) to each opening that has a road near it - so people walk in, round the
 * courtyard and out again (the fort is square and symmetric, so its rotation doesn't matter). */
static void fort_paths(const Site *s, int ns) {
    const Site *f = NULL;
    for (int i = 0; i < ns && !f; i++) if (s[i].kind == 0) f = &s[i];
    if (!f) return;
    const f32 S = 60.0f, RING = 54.0f; /* the fence (admiral_fort S) and the ring inside it (the barracks end at 48) */
    MeshBuilder mb;
    Vec3 o = v3(f->x, isl_h(f->x, f->z), f->z);
    if (!mb_begin(&mb, g_a, S + 120.0f)) return;
    static const f32 cn[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    for (int k = 0; k < 4; k++) /* the ring: four sides, corner to corner */
        footpath(&mb, o, f->x + cn[k][0] * RING, f->z + cn[k][1] * RING, f->x + cn[(k + 1) & 3][0] * RING, f->z + cn[(k + 1) & 3][1] * RING);
    int roads = 0;
    for (int g = 0; g < 4; g++) { /* the openings: in to the ring, and out to a road if one is near */
        f32 dx = g == 0 ? 1.0f : g == 1 ? -1.0f : 0.0f, dz = g == 2 ? 1.0f : g == 3 ? -1.0f : 0.0f;
        f32 gx = f->x + dx * (S + 3.0f), gz = f->z + dz * (S + 3.0f);
        footpath(&mb, o, gx, gz, f->x + dx * RING, f->z + dz * RING);
        int rs = -1;
        f32 bd = 110.0f * 110.0f;
        for (int p = 0; p < g_npath; p++) {
            if (g_path[p].tunnel || g_path[p].board) continue;
            f32 ex = g_path[p].x - gx, ez = g_path[p].z - gz;
            if (ex * ex + ez * ez < bd) bd = ex * ex + ez * ez, rs = p;
        }
        if (rs < 0) continue;
        f32 dl = sqrtf(bd) + 1e-3f, ux = (gx - g_path[rs].x) / dl, uz = (gz - g_path[rs].z) / dl;
        if (dl > ROAD_HW + 3.0f) /* (from the pavement's outer edge to the opening) */
            footpath(&mb, o, g_path[rs].x + ux * (ROAD_HW - 1.0f), g_path[rs].z + uz * (ROAD_HW - 1.0f), gx, gz), roads++;
    }
    Model *m = mb_finish(&mb, "fort paths");
    if (m) add_inst(m, m4_translate(v3(g_ic.x + o.x, 0, g_ic.z + o.z)), v3(g_ic.x + o.x, o.y, g_ic.z + o.z), S + 110.0f);
    if (plat_getenv("BRW_SITES")) LOG("fort paths: ring + 4 openings, %d out to the road (fort at %.0f %.0f)", roads, g_ic.x + f->x, g_ic.z + f->z);
}

/* a helicopter pad: a round dark pad on the ground (following it), a white ring and a big white H; world x/z */
/* 20-12 (the player's drawing): a metal gantry over the road on the base's far side - two grey pillars, a beam high up between them
 * (cars drive under it), a little deck on the beam's middle where the minigun pirate stands once bought (BUILD_GANTRY, 3 gold,
 * builds.c shoots). a/b: the pillars' feet (world x, z). */
#define GANTRY_CLEAR 16.1f /* under the beam (a giant car fits; 20-12: 18 -> 10 % lower) */
static void minigun_gantry(f32 ax, f32 az, f32 bx, f32 bz) {
    f32 ga = isl_h(ax - g_ic.x, az - g_ic.z), gb = isl_h(bx - g_ic.x, bz - g_ic.z);
    f32 dx = bx - ax, dz = bz - az, L = sqrtf(dx * dx + dz * dz) * 0.5f;
    if (L < 1.0f) return;
    f32 yaw = atan2f(-dz, dx), c = cosf(yaw), s = sinf(yaw);
    f32 by = MIN(ga, gb) - 2.0f, top = MAX(ga, gb) + GANTRY_CLEAR + 1.4f; /* (the beam's top) */
    Vec3 mid = v3((ax + bx) * 0.5f, 0, (az + bz) * 0.5f);
    Mat4 xf = {{c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, mid.x, 0, mid.z, 1}};
    const Mat4 *sx = g_cxf;
    g_cxf = &xf;
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, L + top + 4.0f)) { g_cxf = sx; return; }
    const u32 GREY = 0x8a8e96, DARK = 0x5a5e66;
    for (int sd = -1; sd <= 1; sd += 2) { /* the pillars, a wider foot */
        f32 x = sd * L;
        art_box(&mb, ART_METAL, v3(x - 0.9f, by, -0.9f), v3(x + 0.9f, top, 0.9f), GREY, 4.0f);
        cbox(v3(x - 0.9f, by, -0.9f), v3(x + 0.9f, top, 0.9f));
        mb_box(&mb, v3(x - 1.4f, by, -1.4f), v3(x + 1.4f, (sd < 0 ? ga : gb) + 0.6f, 1.4f), DARK);
    }
    art_box(&mb, ART_METAL, v3(-L - 1.3f, top - 1.4f, -0.8f), v3(L + 1.3f, top, 0.8f), GREY, 4.0f); /* the beam */
    cbox(v3(-L - 1.3f, top - 1.4f, -0.8f), v3(L + 1.3f, top, 0.8f));
    mb_box(&mb, v3(-2.2f, top, -1.8f), v3(2.2f, top + 0.3f, 1.8f), DARK); /* the deck */
    cbox(v3(-2.2f, top, -1.8f), v3(2.2f, top + 0.3f, 1.8f));
    { /* 20-12: a metal basket round the deck - thin bars and two rims, open between (he shoots out through it; no collision) */
        const f32 BX = 2.2f, BZ = 1.8f, B0 = top + 0.3f, B1 = top + 2.0f, t = 0.07f;
        for (int k = 0; k <= 6; k++) { /* bars along the long sides and the short ones */
            f32 x = -BX + 2.0f * BX * k / 6.0f, z = -BZ + 2.0f * BZ * k / 6.0f;
            for (int sd = -1; sd <= 1; sd += 2) {
                mb_box(&mb, v3(x - t, B0, sd * BZ - t), v3(x + t, B1, sd * BZ + t), GREY);
                mb_box(&mb, v3(sd * BX - t, B0, z - t), v3(sd * BX + t, B1, z + t), GREY);
            }
        }
        for (int r = 0; r < 2; r++) { /* the rims: at the top and halfway */
            f32 y = r ? B1 - 0.12f : (B0 + B1) * 0.5f, h = r ? 0.12f : 0.08f;
            for (int sd = -1; sd <= 1; sd += 2) {
                mb_box(&mb, v3(-BX - t, y - h, sd * BZ - t), v3(BX + t, y + h, sd * BZ + t), GREY);
                mb_box(&mb, v3(sd * BX - t, y - h, -BZ - t), v3(sd * BX + t, y + h, BZ + t), GREY);
            }
        }
        mb_box(&mb, v3(-0.12f, B0, -0.12f), v3(0.12f, top + 2.2f, 0.12f), DARK); /* the gun's swivel post in the middle */
    }
    Model *m = mb_finish(&mb, "minigun gantry");
    if (m) add_inst(m, xf, v3(mid.x, top * 0.5f + by * 0.5f, mid.z), L + 4.0f);
    g_cxf = sx;
    g_w->gantry_top = v3(mid.x, top + 0.3f, mid.z);
    g_w->gantry_yaw = yaw;
    /* for sale: a sign by the first pillar, beside the road */
    Vec3 n = v3(s, 0, c); /* (across the beam) */
    Vec3 sp = v3(ax + n.x * 3.5f, 0, az + n.z * 3.5f);
    sp.y = isl_h(sp.x - g_ic.x, sp.z - g_ic.z);
    add_build(BUILD_GANTRY, sp, yaw, v3(0, 0, 0), -1);
    if (plat_getenv("BRW_SITES")) LOG("minigun gantry: %.0f %.0f - %.0f %.0f, beam top %.1f (ground %.1f / %.1f), sign at %.0f %.1f %.0f",
                                      ax, az, bx, bz, top, ga, gb, sp.x, sp.y, sp.z);
}
static int in_park(f32 x, f32 z, f32 margin);
/* The cages with captured pirates (round 36): one beside a ground-level post of each enemy group (admirals 0, knights
 * 11, Sabre 13, islanders 14, desert 17, Basil 18), the rest out in the jungle, far from the roads - 6 in all, none in or
 * near the pirates' own base. Collision: three walls (CAGE_S), the front (-z) open so a freed pirate walks out. */
#define NCAGES 6 /* (+ the 3 on the roofs, 20-12: World.cage[12]) */
#define CAGE_S 1.3f /* the cages are drawn and collide this much bigger than the model (room to get out) */
static int cage_spot_ok(f32 wx, f32 wz) {
    if (sky_blocks(wx, wz, isl_h(wx - g_ic.x, wz - g_ic.z) + 8.0f, 4.0f)) return 0; /* 18-12: not under the sky ramp (it stuck up through it) */
    if (g_w->pirate_home.y != 0 && v3_len(v3_sub(v3(wx, 0, wz), v3(g_w->pirate_home.x, 0, g_w->pirate_home.z))) < 160.0f) return 0;
    for (int k = 0; k < 9; k++) { /* round 76: not in or by the special houses (one stood inside the Octan workshop) */
        f32 dx = wx - g_rclear_x[k], dz = wz - g_rclear_z[k], r = g_rclear_r[k] + 15.0f;
        if (dx * dx + dz * dz < r * r) return 0;
    }
    return 1;
}
/* does the segment a-b hit any collision triangle made so far? (generation time: a cheap box test first) */
static int seg_blocked(Vec3 a, Vec3 b) {
    f32 x0 = MIN(a.x, b.x) - 0.1f, x1 = MAX(a.x, b.x) + 0.1f, y0 = MIN(a.y, b.y) - 0.1f, y1 = MAX(a.y, b.y) + 0.1f, z0 = MIN(a.z, b.z) - 0.1f, z1 = MAX(a.z, b.z) + 0.1f;
    Vec3 d = v3_sub(b, a);
    for (int i = 0; i < g_nct; i++) {
        Vec3 p0 = g_cv[g_ct[i].a], p1 = g_cv[g_ct[i].b], p2 = g_cv[g_ct[i].c];
        if (MAX(p0.x, MAX(p1.x, p2.x)) < x0 || MIN(p0.x, MIN(p1.x, p2.x)) > x1 || MAX(p0.z, MAX(p1.z, p2.z)) < z0 ||
            MIN(p0.z, MIN(p1.z, p2.z)) > z1 || MAX(p0.y, MAX(p1.y, p2.y)) < y0 || MIN(p0.y, MIN(p1.y, p2.y)) > y1) continue;
        Vec3 e1 = v3_sub(p1, p0), e2 = v3_sub(p2, p0), h = v3_cross(d, e2);
        f32 det = v3_dot(e1, h);
        if (fabsf(det) < 1e-8f) continue;
        f32 inv = 1.0f / det;
        Vec3 sv = v3_sub(a, p0);
        f32 u = v3_dot(sv, h) * inv;
        if (u < 0 || u > 1) continue;
        Vec3 q = v3_cross(sv, e1);
        f32 v = v3_dot(d, q) * inv;
        if (v < 0 || u + v > 1) continue;
        f32 t = v3_dot(e2, q) * inv;
        if (t >= 0 && t <= 1) return 1;
    }
    return 0;
}
/* round 52: the freed pirate walks out of the cage's open front (-z): there must be room there (one cage stood with its
 * front against the Sabre tower) */
static int cage_front_free(Vec3 c) {
    for (int k = -1; k <= 1; k++) {
        Vec3 a = v3(c.x + k * 1.6f, c.y + 1.5f, c.z), b = v3(a.x, a.y, c.z - 10.0f);
        if (seg_blocked(a, b)) return 0;
    }
    return !seg_blocked(v3(c.x - 2.2f, c.y + 1.5f, c.z), v3(c.x + 2.2f, c.y + 1.5f, c.z)) && !seg_blocked(v3(c.x, c.y + 1.5f, c.z - 2.2f), v3(c.x, c.y + 1.5f, c.z + 2.2f));
}
static void place_cages(void) {
    static const int grp[6] = {0, 11, 13, 14, 17, 18};
    g_w->ncage = 0;
    for (int gi = 0; gi < 6 && g_w->ncage < NCAGES; gi++)
        for (int p = 0; p < g_w->nposts; p++) {
            if (g_w->posts[p].group != grp[gi] || g_w->posts[p].role != POST_GANG) continue;
            if (grp[gi] == 0 && g_has_fort_cage) { /* round 50: the admirals keep theirs inside the fence */
                Vec3 c = g_fort_cage;
                c.y = isl_h(c.x - g_ic.x, c.z - g_ic.z);
                g_w->cage[g_w->ncage++] = c;
                break;
            }
            Vec3 q = g_w->posts[p].pos;
            f32 gy = isl_h(q.x - g_ic.x, q.z - g_ic.z);
            if (fabsf(q.y - gy) > 1.5f) continue; /* (not on a wall or a tower) */
            f32 yw = g_w->posts[p].yaw;
            Vec3 c = v3(q.x - sinf(yw) * 6.0f, 0, q.z - cosf(yw) * 6.0f); /* beside the guard */
            if (road_dist(c.x - g_ic.x, c.z - g_ic.z) < ROAD_HW + 4.0f || !cage_spot_ok(c.x, c.z)) continue;
            c.y = isl_h(c.x - g_ic.x, c.z - g_ic.z);
            if (!cage_front_free(c)) continue;
            g_w->cage[g_w->ncage++] = c;
            break;
        }
    for (int t = 0; t < 400 && g_w->ncage < NCAGES; t++) { /* the jungle: grass, off the roads, away from the other cages */
        f32 x = frnd(-ISL_HALF * 0.8f, ISL_HALF * 0.8f), z = frnd(-ISL_HALF * 0.8f, ISL_HALF * 0.8f), h = isl_h(x, z);
        if (h < 3.0f || h > 26.0f || road_dist(x, z) < 45.0f || road_dist(x, z) > 120.0f || in_park(x, z, 8.0f) || !cage_spot_ok(g_ic.x + x, g_ic.z + z)) continue;
        int far_ok = 1;
        for (int k = 0; k < g_w->ncage; k++) far_ok &= v3_len(v3_sub(g_w->cage[k], v3(g_ic.x + x, h, g_ic.z + z))) > 250.0f;
        if (far_ok && cage_front_free(v3(g_ic.x + x, h, g_ic.z + z))) g_w->cage[g_w->ncage++] = v3(g_ic.x + x, h, g_ic.z + z);
    }
    if (g_has_pol_cage) { /* 18-12: the cage in town between the houses (~(-2000, -20)) stood badly - it is the police's
                           * now: on the grass beside the station (they caught a pirate) */
        int best = -1;
        f32 bd = 80.0f * 80.0f;
        for (int k = 0; k < g_w->ncage; k++) {
            f32 dx = g_w->cage[k].x + 2000.0f, dz = g_w->cage[k].z + 20.0f;
            if (dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = k;
        }
        if (best < 0 && g_w->ncage < NCAGES) best = g_w->ncage++;
        if (best >= 0) g_w->cage[best] = v3(g_pol_cage.x, isl_h(g_pol_cage.x - g_ic.x, g_pol_cage.z - g_ic.z), g_pol_cage.z);
    }
    for (int k = 0; k < g_nroof_cage && g_w->ncage < 12; k++) g_w->cage[g_w->ncage++] = g_roof_cage[k]; /* 20-12: the roofs (cage_post: the
                                                                                                         * base's 7th-9th homes) */
    g_nroof_cage = 0; /* (used: a new island finds them again) */
    for (int k = 0; k < g_w->ncage; k++) {
        Vec3 q = g_w->cage[k];
        f32 r = 1.6f * CAGE_S, hgt = 5.6f * CAGE_S;
        cquad(v3(q.x - r, q.y, q.z + r), v3(q.x - r, q.y + hgt, q.z + r), v3(q.x + r, q.y + hgt, q.z + r), v3(q.x + r, q.y, q.z + r), S_WALL); /* back */
        cquad(v3(q.x - r, q.y, q.z - r), v3(q.x - r, q.y + hgt, q.z - r), v3(q.x - r, q.y + hgt, q.z + r), v3(q.x - r, q.y, q.z + r), S_WALL); /* sides */
        cquad(v3(q.x + r, q.y, q.z + r), v3(q.x + r, q.y + hgt, q.z + r), v3(q.x + r, q.y + hgt, q.z - r), v3(q.x + r, q.y, q.z - r), S_WALL);
        if (plat_getenv("BRW_SITES")) LOG("cage %d at %.0f %.1f %.0f (home post %d)", k, g_w->cage[k].x, g_w->cage[k].y, g_w->cage[k].z, g_w->cage_post[k]);
    }
}

static void heli_pad(f32 wx, f32 wz) {
    if (g_w->nhpad >= 4) return;
    f32 cx = wx - g_ic.x, cz = wz - g_ic.z, cy = isl_h(cx, cz);
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, HPAD_R + 4.0f)) return;
#define HP(X, Z, DY) v3((X), isl_h(cx + (X), cz + (Z)) - cy + (DY), (Z))
    const int N = 20;
    for (int k = 0; k < N; k++) {
        f32 a0 = 6.2831853f * k / N, a1 = 6.2831853f * (k + 1) / N;
        f32 c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        mb_quad(&mb, HP(0, 0, 0.16f), HP(c1 * HPAD_R, s1 * HPAD_R, 0.16f), HP(c0 * HPAD_R, s0 * HPAD_R, 0.16f), HP(0, 0, 0.16f), 0x3c3c42, 1.0f);
        f32 r0 = HPAD_R - 1.6f, r1 = HPAD_R - 0.8f; /* the white ring */
        mb_quad(&mb, HP(c0 * r0, s0 * r0, 0.2f), HP(c0 * r1, s0 * r1, 0.2f), HP(c1 * r1, s1 * r1, 0.2f), HP(c1 * r0, s1 * r0, 0.2f), 0xE8E6DC, 1.0f);
    }
    static const f32 Hb[3][4] = {{-3.2f, -2.4f, -4.0f, 4.0f}, {2.4f, 3.2f, -4.0f, 4.0f}, {-2.4f, 2.4f, -0.45f, 0.45f}}; /* the H */
    for (int k = 0; k < 3; k++)
        mb_quad(&mb, HP(Hb[k][0], Hb[k][2], 0.24f), HP(Hb[k][0], Hb[k][3], 0.24f), HP(Hb[k][1], Hb[k][3], 0.24f), HP(Hb[k][1], Hb[k][2], 0.24f), 0xE8E6DC, 1.0f);
#undef HP
    Model *m = mb_finish(&mb, "heli pad");
    Vec3 o = v3(wx, cy, wz);
    if (m) add_inst(m, m4_translate(o), o, HPAD_R + 2.0f);
    g_w->hpad[g_w->nhpad++] = o;
    if (plat_getenv("BRW_SITES")) LOG("heli pad at %.0f %.1f %.0f", wx, cy, wz);
}

/* is island-local (x, z) on the car park (or within margin of it)? (no palms or crates there) */
static int in_park(f32 x, f32 z, f32 margin) {
    { /* (also the knights' and the desert town's round grounds: nothing random is put there either) */
        f32 kx = x - MINI_X * KS, kz = z, dx = x - DES_X * KS, dz = z - DES_Z * KS, r = MINI_R + margin + 8.0f;
        if (kx * kx + kz * kz < r * r || dx * dx + dz * dz < r * r) return 1;
    }
    if (g_nfp && fp_dist(x, z) < FP_HW + margin) return 1; /* (and the footpaths) */
    for (int k = 0; k < g_w->nhpad; k++) { /* (and the helicopter pads on the ground) */
        if (g_w->hpad_roof[k]) continue;
        f32 hx = g_ic.x + x - g_w->hpad[k].x, hz = g_ic.z + z - g_w->hpad[k].z, r = HPAD_R + margin;
        if (hx * hx + hz * hz < r * r) return 1;
    }
    if (g_w->sign_at.y != 0) { /* (and the sign in front of the base, round 71) */
        f32 sx = g_ic.x + x - g_w->sign_at.x, sz = g_ic.z + z - g_w->sign_at.z, r = 10.0f + margin;
        if (sx * sx + sz * sz < r * r) return 1;
    }
    if (g_w->park_hu <= 0) return 0;
    f32 dx = g_ic.x + x - g_w->park_c.x, dz = g_ic.z + z - g_w->park_c.z;
    Vec3 u = g_w->park_u;
    return fabsf(dx * u.x + dz * u.z) < g_w->park_hu + margin && fabsf(-dx * u.z + dz * u.x) < g_w->park_hv + margin;
}
