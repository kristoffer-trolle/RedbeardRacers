/* 19-12: RØDSKÆG BANK - the town house at ~(-1855, -56) made into a tall concrete bank (a little like a certain duck's
 * money bin): a grey concrete tower with rows of dark windows and pillars up the front, a big gold coin on the roof, the name in gold
 * over the glass doors. Inside, one tall marble hall: two counters at the back - green (pay in: World.bank_at[0]) and red (take out:
 * bank_at[1]) - each with a clerk on a stool behind it, and the huge round vault door in the back wall between them. The money
 * itself (the account, kept in the save file) is src/game/bank.c. */
static f32 g_bank_lx = 1e9f, g_bank_lz = 1e9f;
/* the site (local), set by worldgen */

static void bank_coin(MeshBuilder *mb, f32 cx, f32 cy, f32 z, f32 r, f32 th) { /* a gold coin facing -z (rings of boxes) */
    const u32 GOLD = 0xF2CD37, DARK = 0xC89A20;
    for (int k = 0; k < 9; k++) {
        f32 y0 = cy - r + (f32)k * (2.0f * r / 9.0f), y1 = y0 + 2.0f * r / 9.0f, ym = (y0 + y1) * 0.5f - cy;
        f32 hw = sqrtf(MAX(0.0f, r * r - ym * ym));
        mb_box(mb, v3(cx - hw, y0, z), v3(cx + hw, y1, z + th), GOLD);
    }
    mb_box(mb, v3(cx - r * 0.62f, cy - r * 0.62f, z - 0.15f), v3(cx + r * 0.62f, cy + r * 0.62f, z), DARK); /* the raised middle */
}
/* 19-12 (3: the big coins nicer): the coin's body (a little smaller) with the picture of a pirate coin on its face
 * (tools/art/gold_coin.png, see-through round it) - and on the back too when it is thick enough to be seen from behind */
static void bank_coin_pic(MeshBuilder *mb, f32 cx, f32 cy, f32 z, f32 r, f32 th, int back) {
    bank_coin(mb, cx, cy, z + 0.05f, r * 0.93f, MAX(0.01f, th - 0.1f));
    art_decal(mb, ART_COIN, v3(cx, cy, z - 0.2f), v3(-1, 0, 0), 2.0f * r, 2.0f * r);
    if (back) art_decal(mb, ART_COIN, v3(cx, cy, z + th + 0.05f), v3(1, 0, 0), 2.0f * r, 2.0f * r);
}

static void bank(MeshBuilder *mb) {
    const f32 X = 17, Z = 11, ZB = 14, H1 = 13, H = 27, /* (19-12: 48 was too high - the sky ramp (gen/skyramp.c)
                                                       * crosses over it, its underside ~33 over the floor) */ T = 0.9f, D = 4.5f, DH = 9.0f;
    const u32 CON = 0xA6A49C, CON2 = 0x8a8880, GOLD = 0xF2CD37, MARBLE = 0xE6E1D6, GLASS = 0x2a3848;
    f32 by = g_by;
    /* the walls: the hall (open glass doors at the front, -z) and the tower over it */
    solid(mb, v3(0, 0, 0), t_stone, v3(-X, by, -Z), v3(-D, by + H, -Z + T), CON, 12.0f);
    solid(mb, v3(0, 0, 0), t_stone, v3(D, by, -Z), v3(X, by + H, -Z + T), CON, 12.0f);
    solid(mb, v3(0, 0, 0), t_stone, v3(-D, by + DH, -Z), v3(D, by + H, -Z + T), CON, 12.0f);
    solid(mb, v3(0, 0, 0), t_stone, v3(-X, by, ZB - T), v3(X, by + H, ZB), CON, 12.0f);
    solid(mb, v3(0, 0, 0), t_stone, v3(-X, by, -Z), v3(-X + T, by + H, ZB), CON, 12.0f);
    solid(mb, v3(0, 0, 0), t_stone, v3(X - T, by, -Z), v3(X, by + H, ZB), CON, 12.0f);
    solid(mb, v3(0, 0, 0), t_stone, v3(-X, by + H1, -Z), v3(X, by + H1 + 0.6f, ZB), CON2, 12.0f); /* (the hall's ceiling) */
    solid(mb, v3(0, 0, 0), t_stone, v3(-X - 0.6f, by + H, -Z - 0.6f), v3(X + 0.6f, by + H + 1.2f, ZB + 0.6f), CON2, 12.0f); /* the roof */
    /* pillars up the front and a heavy band over the doors */
    for (int k = 0; k < 4; k++) {
        f32 x = k < 2 ? -X + 1.2f + k * 6.0f : X - 1.2f - (k - 2) * 6.0f;
        mb_box(mb, v3(x - 1.1f, by, -Z - 1.2f), v3(x + 1.1f, by + H, -Z), CON2);
    }
    mb_box(mb, v3(-X - 0.4f, by + DH + 2.5f, -Z - 1.6f), v3(X + 0.4f, by + DH + 3.5f, -Z), CON2);
    /* rows of dark windows on the tower (all four sides) */
    for (f32 y = by + H1 + 4.0f; y < by + H - 4.0f; y += 7.0f)
        for (int k = 0; k < 5; k++) {
            f32 x0 = -X + 3.5f + k * 6.4f, x1 = x0 + 3.2f;
            if (k == 2) continue; /* (the middle: the coin column) */
            mb_quad(mb, v3(x0, y, -Z - 0.05f), v3(x0, y + 4.0f, -Z - 0.05f), v3(x1, y + 4.0f, -Z - 0.05f), v3(x1, y, -Z - 0.05f), GLASS, 0.9f);
            mb_quad(mb, v3(x1, y, ZB + 0.05f), v3(x1, y + 4.0f, ZB + 0.05f), v3(x0, y + 4.0f, ZB + 0.05f), v3(x0, y, ZB + 0.05f), GLASS, 0.9f);
        }
    for (f32 y = by + H1 + 4.0f; y < by + H - 4.0f; y += 7.0f)
        for (int k = 0; k < 4; k++) {
            f32 z0 = -Z + 2.5f + k * 6.0f, z1 = z0 + 3.0f;
            mb_quad(mb, v3(-X - 0.05f, y, z1), v3(-X - 0.05f, y + 4.0f, z1), v3(-X - 0.05f, y + 4.0f, z0), v3(-X - 0.05f, y, z0), GLASS, 0.9f);
            mb_quad(mb, v3(X + 0.05f, y, z0), v3(X + 0.05f, y + 4.0f, z0), v3(X + 0.05f, y + 4.0f, z1), v3(X + 0.05f, y, z1), GLASS, 0.9f);
        }
    /* the name in gold over the doors, gold coins up the middle of the front, a giant coin on the roof */
    mb_box(mb, v3(-13.5f, by + DH + 3.6f, -Z - 1.9f), v3(13.5f, by + DH + 7.0f, -Z - 1.2f), 0x1c1c20);
    sign_letters(mb, "REDBEARD BANK", 0.0f, by + DH + 4.1f, -Z - 1.9f, 0.5f, GOLD);
    for (f32 y = by + H1 + 7.0f; y < by + H - 5.0f; y += 9.0f) bank_coin_pic(mb, 0.0f, y, -Z - 0.7f, 2.8f, 0.6f, 0);
    /* (19-12: the coin and the flag at the roof's front edge - the sky ramp crosses the middle and the back) */
    mb_box(mb, v3(-1.0f, by + H + 1.2f, -Z + 0.6f), v3(1.0f, by + H + 3.0f, -Z + 2.6f), CON2);
    bank_coin_pic(mb, 0.0f, by + H + 8.0f, -Z + 1.0f, 6.0f, 1.2f, 1); /* (both faces: a picture of the coin) */
    pirate_flag(mb, X - 8.5f, -Z + 2.0f, by + H + 1.2f, 0.9f);
    /* the glass doors (see-through: open) and the steps */
    for (int sd = -1; sd <= 1; sd += 2)
        mb_box(mb, v3(sd * D - 0.3f, by, -Z - 0.3f), v3(sd * D + 0.3f, by + DH, -Z + T + 0.3f), GOLD);
    door_ramp(mb, by, -15.0f, D + 1.0f); /* (19-12: a step at the plinth's edge - the ramp starts AT the edge: plinth pz 15) */
    /* inside: marble floor, lamps, the counters */
    art_box(mb, ART_TILES, v3(-X + T, by, -Z + T), v3(X - T, by + 0.15f, ZB - T), MARBLE, 10.0f); /* (19-12: tiles) */
    mb_quad(mb, v3(-X, by + H1 - 0.05f, -Z), v3(X, by + H1 - 0.05f, -Z), v3(X, by + H1 - 0.05f, ZB), v3(-X, by + H1 - 0.05f, ZB), 0xd8d4c8, 0.7f);
    for (int k = 0; k < 4; k++) mb_box(mb, v3(-9.0f + (k % 2) * 18.0f - 1.6f, by + H1 - 0.5f, (k < 2 ? -3.0f : 7.0f) - 1.6f), v3(-9.0f + (k % 2) * 18.0f + 1.6f, by + H1 - 0.05f, (k < 2 ? -3.0f : 7.0f) + 1.6f), 0xfff4d0);
    for (int sd = -1; sd <= 1; sd += 2) mb_box(mb, v3(sd * 15.0f - 0.8f, by, -8.0f), v3(sd * 15.0f + 0.8f, by + H1, -6.4f), CON); /* (two inner columns) */
    int grp = shop_group();
    for (int k = 0; k < 2; k++) { /* 0 = pay in (green, -x seen from inside: right of the door seen from outside), 1 = take out (red) */
        f32 cx = k ? 8.5f : -8.5f, cz = 6.0f;
        u32 col = k ? 0xC81E1E : 0x2E9A3A;
        mb_box(mb, v3(cx - 4.0f, by, cz - 0.9f), v3(cx + 4.0f, by + 3.4f, cz + 0.9f), 0x6a4a2a); /* the wooden counter */
        mb_box(mb, v3(cx - 4.1f, by + 3.4f, cz - 1.0f), v3(cx + 4.1f, by + 3.6f, cz + 1.0f), MARBLE);
        mb_box(mb, v3(cx - 4.0f, by + 0.6f, cz - 0.95f), v3(cx + 4.0f, by + 1.2f, cz - 0.9f), col); /* (a band in its colour) */
        cbox(v3(cx - 4.0f, by, cz - 0.9f), v3(cx + 4.0f, by + 3.6f, cz + 0.9f));
        for (int sd = -1; sd <= 1; sd += 2) mb_box(mb, v3(cx + sd * 4.0f - 0.12f, by + 3.6f, cz - 0.12f), v3(cx + sd * 4.0f + 0.12f, by + 7.5f, cz + 0.12f), GOLD);
        mb_box(mb, v3(cx - 4.0f, by + 7.5f, cz - 0.15f), v3(cx + 4.0f, by + 7.8f, cz + 0.15f), GOLD);
        /* the sign hanging over it: a big arrow (in: down into the bank / out: up and out) on its colour - read without letters
         * (19-12 (3: nicer): a picture - tools/art/sign_down_green.png / sign_up_red.png - on a board in its colour) */
        mb_box(mb, v3(cx - 2.1f, by + 7.9f, cz - 0.3f), v3(cx + 2.1f, by + 12.1f, cz - 0.1f), col);
        art_decal(mb, k ? ART_SIGN_UP : ART_SIGN_DOWN, v3(cx, by + 10.0f, cz - 0.34f), v3(-1, 0, 0), 4.0f, 4.0f);
        /* the clerk's stool behind it */
        mb_box(mb, v3(cx - 0.9f, by, cz + 2.0f), v3(cx + 0.9f, by + 1.55f, cz + 3.8f), 0x2a2a30);
        add_post(v3(cx, by + 1.8f, cz + 2.9f), 0, -1, POST_SEAT, grp, 0);
        if (g_cxf) {
            g_w->bank_at[k] = m4_point(g_cxf, v3(cx, by + 0.2f, cz - 2.6f));
            g_w->bank_c[k] = m4_point(g_cxf, v3(cx, by + 0.2f, cz + 1.0f)); /* 19-12: the whole counter + the clerk is the button */
            g_w->bank_ax = v3_sub(m4_point(g_cxf, v3(1, 0, 0)), m4_point(g_cxf, v3(0, 0, 0)));
        }
    }
    { /* the vault door in the back wall: a big round steel door with gold bolts and a wheel (19-12 (3: it was ugly - 70
       * boxes): a picture, tools/art/vault_door2.png, see-through round it, on a dark steel slab in the wall) */
        const f32 vz = ZB - T - 0.05f, vy = by + 6.2f, R = 5.4f;
        for (int k = 0; k < 7; k++) { /* (the slab: round, a little smaller, so its edge shows as the door's thickness) */
            f32 y0 = vy - R + (f32)k * (2.0f * R / 7.0f), y1 = y0 + 2.0f * R / 7.0f, ym = (y0 + y1) * 0.5f - vy, hw = sqrtf(MAX(0.0f, R * R - ym * ym)) * 0.92f;
            mb_box(mb, v3(-hw, y0 + 0.2f, vz - 0.6f), v3(hw, y1 - 0.2f, vz), 0x4a4e56);
        }
        art_decal(mb, ART_VAULT2, v3(0, vy, vz - 0.65f), v3(-1, 0, 0), 2.0f * R, 2.0f * R);
        /* gold bars stacked by the door */
        for (int sd = -1; sd <= 1; sd += 2)
            for (int r = 0; r < 3; r++)
                for (int k = 0; k < 3 - r; k++)
                    mb_box(mb, v3(sd * 7.0f - 1.6f + k * 1.1f + r * 0.55f, by + 0.15f + r * 0.5f, ZB - T - 2.2f), v3(sd * 7.0f - 0.7f + k * 1.1f + r * 0.55f, by + 0.6f + r * 0.5f, ZB - T - 1.2f), GOLD);
    }
    g_w->bank_on = g_cxf != NULL;
    if (plat_getenv("BRW_SITES") && g_cxf) {
        Vec3 dc = m4_point(g_cxf, v3(0, by, -Z));
        LOG("bank: door %.1f %.1f %.1f, pay in %.1f %.1f %.1f, take out %.1f %.1f %.1f", dc.x, dc.y, dc.z,
            g_w->bank_at[0].x, g_w->bank_at[0].y, g_w->bank_at[0].z, g_w->bank_at[1].x, g_w->bank_at[1].y, g_w->bank_at[1].z);
    }
}
