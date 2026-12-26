/* Part of worldgen.c - included there, one translation unit (it shares the generator's state and helpers).
 * The knights: half-timbered houses, LEGO pine trees and the king's castle (used on the knights' islet). */

/* ---- the knights' district ---- */
static void add_post(Vec3 local, f32 dir_x, f32 dir_z, int role, int group, int armed);
static void add_chest(Vec3 local);
static void post_fixed(void);
static void flag(MeshBuilder *mb, f32 x, f32 z, f32 y, u32 c1, u32 c2);
static Model *g_pine; /* classic LEGO pine tree (stacked green tiers on a round plate) */

static void octa(MeshBuilder *mb, f32 r, f32 y0, f32 y1, u32 rgb, f32 notch) {
    /* an 8-sided slab; notch > 0 makes every 2nd corner shorter (the leafy look of the LEGO pine tiers) */
    Vec3 lo[8], hi[8];
    for (int k = 0; k < 8; k++) {
        f32 a = k * 0.7853982f + 0.39f, rr = (k & 1) && notch > 0 ? r * (1.0f - notch) : r; /* (round 50: notch -1 = no top -
                                                * it made every 2nd corner twice as far out: a star - the lighthouse's ladder went in) */
        lo[k] = v3(cosf(a) * rr, y0, sinf(a) * rr);
        hi[k] = v3(cosf(a) * rr * 0.97f, y1, sinf(a) * rr * 0.97f);
    }
    for (int k = 0; k < 8; k++) {
        int j = (k + 1) & 7;
        mb_quad(mb, lo[k], hi[k], hi[j], lo[j], rgb, 0.62f + 0.3f * (f32)((k + 2) % 8) / 8.0f);
        if (notch >= 0) mb_quad(mb, v3(0, y1, 0), hi[j], hi[k], v3(0, y1, 0), rgb, 1.0f); /* top fan (no underside: never seen) */
    }
}

static Model *make_pine(Arena *a) {
    MeshBuilder mb;
    mb_begin(&mb, a, 20.0f);
    const u32 g = 0x237841;
    octa(&mb, 2.4f, 0, 0.6f, g, 0);          /* round plate */
    octa(&mb, 0.55f, 0.6f, 5.0f, g, -1);     /* stem */
    for (int t = 0; t < 8; t++) {             /* tiers, wide at the bottom */
        f32 r = 5.6f - t * 0.6f, y = 4.6f + t * 1.6f;
        octa(&mb, r, y, y + 0.95f, t & 1 ? 0x2a8a48 : g, 0.28f);
    }
    octa(&mb, 0.7f, 16.6f, 18.2f, g, 0);     /* the knob on top */
    return mb_finish(&mb, "pine");
}

/* a pine at block-local (x, z) of block origin o (world), scale s */
static void lego_pine(Vec3 o, f32 x, f32 z, f32 s) {
    if (!g_pine) return;
    Vec3 p = v3_add(o, v3(x, g_by, z));
    if (near_road_w(p)) { /* round 41: on a road (the knights' road was moved) - out onto the grass beside it, or not at all */
        int ok = 0;
        for (int r = 1; r <= 4 && !ok; r++)
            for (int k = 0; k < 12 && !ok; k++) {
                f32 a = 6.2831853f * k / 12.0f;
                Vec3 q = v3_add(p, v3(cosf(a) * 7.0f * r, 0, sinf(a) * 7.0f * r));
                if (!near_road_w(v3_add(q, v3(0, 0, 0))) && !near_road_w(v3_add(q, v3(4, 0, 0))) && !near_road_w(v3_add(q, v3(-4, 0, 0)))) p = q, ok = 1;
            }
        if (!ok) return;
        x = p.x - o.x, z = p.z - o.z;
    }
    f32 c = cosf(x * 7.1f + z), sn = sinf(x * 7.1f + z);
    Mat4 xf = {{c * s, 0, -sn * s, 0, 0, s, 0, 0, sn * s, 0, c * s, 0, p.x, p.y, p.z, 1}};
    brk_begin(); /* a car going fast enough knocks it over */
    add_inst(g_pine, xf, v3_add(p, v3(0, 10 * s, 0)), 11.0f * s);
    cbox(v3(p.x - 0.8f * s, p.y, p.z - 0.8f * s), v3(p.x + 0.8f * s, p.y + 6 * s, p.z + 0.8f * s));
    brk_end(2.5f);
    g_w->brk[g_w->nbrk - 1].p = v3_add(p, v3(0, 1.0f, 0));
}

/* half-timbered knight's house: stone ground floor, white plaster with brown beams above, steep studded roof */
/* 16-12: the armour smith - an open forge (front to -z) at local (cx, cz): stone floor, back and side wall, a roof on
 * posts, the forge glowing under its chimney, the anvil with the smith (a knight, POST_ARMORER) behind it, a suit of armour on a
 * stand, two shields on the wall, a sign with a breastplate on the roof. X in front of the anvil: the armour (game: armor.c). */
static void armor_smith(MeshBuilder *mb, Vec3 o, f32 cx, f32 cz) {
    u32 t_stone = texcache_get("gamedata/racec2r0/ktbrick.brt");
    const f32 by = g_by, x0 = cx - 8, x1 = cx + 8, z0 = cz - 6, z1 = cz + 6, H = 7.0f;
    const u32 STONE = 0xb0aa98, WOOD = 0x5a3a20, SIL = 0xc4ccd8, DARK = 0x3a3a40, GOLD = 0xF2CD37;
    solid(mb, o, t_stone, v3(x0, by, z0), v3(x1, by + 0.3f, z1), 0x9a958a, 9.0f);          /* the floor */
    solid(mb, o, t_stone, v3(x0, by, z1 - 1), v3(x1, by + H, z1), STONE, 9.0f);            /* the back wall */
    solid(mb, o, t_stone, v3(x0, by, z0), v3(x0 + 1, by + H, z1), STONE, 9.0f);            /* the west wall */
    solid(mb, o, 0, v3(x1 - 0.7f, by, z0), v3(x1, by + H, z0 + 0.7f), WOOD, 1);           /* the corner posts */
    solid(mb, o, 0, v3(x1 - 0.7f, by, z1 - 1.7f), v3(x1, by + H, z1 - 1), WOOD, 1);
    solid(mb, o, 0, v3(x0 - 0.6f, by + H, z0 - 0.8f), v3(x1 + 0.6f, by + H + 0.6f, z1 + 0.6f), 0x8a3a20, 1); /* the roof */
    solid(mb, o, t_stone, v3(x0 + 1, by + H + 0.6f, z1 - 4), v3(x0 + 4, by + H + 4.5f, z1 - 1), 0x8a8f93, 4.0f); /* the chimney */
    /* the forge: a stone hearth, glowing coals on top */
    solid(mb, o, t_stone, v3(x0 + 1, by, z1 - 5.5f), v3(x0 + 5, by + 2.6f, z1 - 1), STONE, 4.0f);
    mb_box(mb, v3(x0 + 1.4f, by + 2.6f, z1 - 5.1f), v3(x0 + 4.6f, by + 2.75f, z1 - 1.4f), 0xFF6A10);
    for (int k = 0; k < 5; k++) mb_box(mb, v3(x0 + 1.7f + k * 0.6f, by + 2.75f, z1 - 4.6f + (k % 2) * 1.3f), v3(x0 + 2.1f + k * 0.6f, by + 2.95f, z1 - 4.2f + (k % 2) * 1.3f), k & 1 ? 0xFFC030 : 0x2a1a10);
    /* the anvil */
    f32 ax = cx + 1, az = cz - 1;
    mb_box(mb, v3(ax - 0.6f, by + 0.3f, az - 0.6f), v3(ax + 0.6f, by + 1.2f, az + 0.6f), DARK);
    mb_box(mb, v3(ax - 1.6f, by + 1.2f, az - 0.4f), v3(ax + 1.6f, by + 1.8f, az + 0.4f), 0x55585f);
    mb_box(mb, v3(ax - 2.4f, by + 1.4f, az - 0.2f), v3(ax - 1.6f, by + 1.75f, az + 0.2f), 0x55585f); /* (its horn) */
    mb_box(mb, v3(ax + 0.2f, by + 1.8f, az - 0.15f), v3(ax + 1.2f, by + 1.95f, az + 0.15f), WOOD);   /* a hammer lying on it */
    mb_box(mb, v3(ax + 0.9f, by + 1.8f, az - 0.3f), v3(ax + 1.4f, by + 2.2f, az + 0.3f), DARK);
    cbox(v3_add(o, v3(ax - 1.6f, by, az - 0.6f)), v3_add(o, v3(ax + 1.6f, by + 1.8f, az + 0.6f)));
    /* a suit of armour on a stand (east side): post, breastplate with a gold cross, shoulder pads, a helmet with a slit */
    f32 sx = x1 - 2.6f, sz = cz + 1.5f;
    mb_box(mb, v3(sx - 1.2f, by + 0.3f, sz - 0.8f), v3(sx + 1.2f, by + 0.6f, sz + 0.8f), WOOD);
    mb_box(mb, v3(sx - 0.25f, by + 0.6f, sz - 0.25f), v3(sx + 0.25f, by + 2.6f, sz + 0.25f), WOOD);
    mb_box(mb, v3(sx - 1.2f, by + 2.6f, sz - 0.7f), v3(sx + 1.2f, by + 4.7f, sz + 0.7f), SIL);
    mb_box(mb, v3(sx - 1.9f, by + 4.2f, sz - 0.8f), v3(sx + 1.9f, by + 4.9f, sz + 0.8f), 0xe4e8f0);
    mb_box(mb, v3(sx - 0.12f, by + 3.0f, sz - 0.8f), v3(sx + 0.12f, by + 4.4f, sz - 0.7f), GOLD);
    mb_box(mb, v3(sx - 0.6f, by + 3.8f, sz - 0.8f), v3(sx + 0.6f, by + 4.0f, sz - 0.7f), GOLD);
    mb_box(mb, v3(sx - 0.65f, by + 4.9f, sz - 0.6f), v3(sx + 0.65f, by + 6.1f, sz + 0.6f), SIL);
    mb_box(mb, v3(sx - 0.5f, by + 5.4f, sz - 0.66f), v3(sx + 0.5f, by + 5.55f, sz - 0.6f), 0x101014);
    mb_box(mb, v3(sx - 0.12f, by + 6.1f, sz - 0.12f), v3(sx + 0.12f, by + 6.6f, sz + 0.12f), 0xC91A09); /* (a red plume) */
    cbox(v3_add(o, v3(sx - 1.2f, by, sz - 0.8f)), v3_add(o, v3(sx + 1.2f, by + 4.9f, sz + 0.8f)));
    /* two shields on the back wall: blue with a yellow cross, red with a white one */
    for (int k = 0; k < 2; k++) {
        f32 shx = cx - 2.5f + k * 4.5f, zf = z1 - 1.0f;
        u32 c1 = k ? 0xC91A09 : 0x0055BF, c2 = k ? 0xffffff : GOLD;
        mb_box(mb, v3(shx - 1.0f, by + 3.0f, zf - 0.2f), v3(shx + 1.0f, by + 5.6f, zf), c1);
        mb_box(mb, v3(shx - 0.7f, by + 2.5f, zf - 0.2f), v3(shx + 0.7f, by + 3.0f, zf), c1);
        mb_box(mb, v3(shx - 0.15f, by + 2.7f, zf - 0.28f), v3(shx + 0.15f, by + 5.4f, zf - 0.2f), c2);
        mb_box(mb, v3(shx - 0.85f, by + 4.2f, zf - 0.28f), v3(shx + 0.85f, by + 4.5f, zf - 0.2f), c2);
    }
    /* the sign on the roof, facing the castle side (-z): a board with a breastplate on it */
    mb_box(mb, v3(cx - 3.2f, by + H + 0.6f, z0 - 0.2f), v3(cx + 3.2f, by + H + 4.2f, z0 + 0.3f), WOOD);
    art_decal(mb, ART_SMITH, v3(cx, by + H + 2.4f, z0 - 0.24f), v3(-1, 0, 0), 6.0f, 3.0f); /* (19-12 (3): a picture - anvil, helmet, shield) */
    (void)SIL, (void)GOLD;
    /* the smith behind the anvil, facing out; where you buy: in front of it */
    add_post(v3_add(o, v3(ax, by + 0.6f, az + 2.2f)), 0, -1, POST_ARMORER, shop_group(), 0);
    post_fixed();
    g_w->armor_p = v3_add(o, v3(ax, by + 0.3f, z0 + 1.0f));
    g_w->armor_on = 1;
    if (plat_getenv("BRW_SITES")) LOG("armour smith: buy at %.1f %.1f %.1f", g_w->armor_p.x, g_w->armor_p.y, g_w->armor_p.z);
}

static void knight_house(MeshBuilder *mb, Vec3 o, f32 x0, f32 z0, f32 x1, f32 z1, int floors, u32 roof_rgb) {
    u32 t_stone = texcache_get("gamedata/racec2r0/ktbrick.brt"), t_dr = texcache_get("gamedata/racec0r0/rkdoor.brt");
    u32 t_win = texcache_get("gamedata/racec0r0/rrclwin2.brt");
    f32 by = g_by, H = 9.0f, top = by + H * floors;
    solid(mb, o, t_stone, v3(x0, by, z0), v3(x1, by + H, z1), 0xb0aa98, 9.0f);
    if (floors > 1) {
        solid(mb, o, 0, v3(x0 - 0.6f, by + H, z0 - 0.6f), v3(x1 + 0.6f, top, z1 + 0.6f), 0xf2ecd8, 1);
        /* timber frame on the front (-z) and back */
        for (int sd = 0; sd < 2; sd++) {
            f32 z = sd ? z1 + 0.7f : z0 - 0.7f, zi = sd ? z1 + 0.55f : z0 - 0.55f;
            for (int f = 1; f < floors; f++) {
                f32 y0 = by + H * f;
                mb_box(mb, v3(x0 - 0.7f, y0, MIN(z, zi)), v3(x1 + 0.7f, y0 + 0.7f, MAX(z, zi)), 0x5a3a20);
                mb_box(mb, v3(x0 - 0.7f, y0 + H - 0.7f, MIN(z, zi)), v3(x1 + 0.7f, y0 + H, MAX(z, zi)), 0x5a3a20);
                for (f32 x = x0; x <= x1 + 0.1f; x += (x1 - x0) / 4) /* posts */
                    mb_box(mb, v3(x - 0.35f, y0, MIN(z, zi)), v3(x + 0.35f, y0 + H, MAX(z, zi)), 0x5a3a20);
                for (int k = 0; k < 4; k += 2) { /* diagonal braces as steps */
                    f32 xa = x0 + (x1 - x0) * (k + 0.5f) / 4;
                    for (int st = 0; st < 5; st++)
                        mb_box(mb, v3(xa - 1.6f + st * 0.8f, y0 + 1.2f + st * 1.4f, MIN(z, zi)),
                               v3(xa - 0.9f + st * 0.8f, y0 + 1.9f + st * 1.4f, MAX(z, zi)), 0x6a4a28);
                }
                if (t_win) { /* windows between the braces */
                    mb_texture(mb, t_win);
                    f32 xw = x0 + (x1 - x0) * 0.25f, zz = sd ? z1 + 0.75f : z0 - 0.75f;
                    if (sd)
                        mb_quad_uv(mb, v3(xw + 2, y0 + 2.5f, zz), v3(xw + 2, y0 + 7, zz), v3(xw - 2, y0 + 7, zz), v3(xw - 2, y0 + 2.5f, zz), 0, 0, 1, 1, 0xffffff, 0.8f);
                    else
                        mb_quad_uv(mb, v3(xw - 2, y0 + 2.5f, zz), v3(xw - 2, y0 + 7, zz), v3(xw + 2, y0 + 7, zz), v3(xw + 2, y0 + 2.5f, zz), 0, 0, 1, 1, 0xffffff, 1.0f);
                }
            }
        }
    }
    if (t_dr) { /* the door on the front */
        f32 m = (x0 + x1) * 0.5f;
        mb_texture(mb, t_dr);
        mb_quad_uv(mb, v3(m - 2.2f, by, z0 - 0.08f), v3(m - 2.2f, by + 7, z0 - 0.08f), v3(m + 2.2f, by + 7, z0 - 0.08f), v3(m + 2.2f, by, z0 - 0.08f),
                   0, 1, 1, 0, 0xffffff, 1.0f);
    }
    /* steep gable roof along x (studded LEGO roof bricks), gable ends in plaster */
    f32 rz = (z0 + z1) * 0.5f, rh = (z1 - z0) * 0.75f, e = 1.6f;
    mb_texture(mb, t_studs);
    mb_quad_uv(mb, v3(x0 - e, top, z0 - e), v3(x0 - e, top + rh, rz), v3(x1 + e, top + rh, rz), v3(x1 + e, top, z0 - e), 0, 0, (x1 - x0) / 6, (z1 - z0) / 8, roof_rgb, 1.0f);
    mb_quad_uv(mb, v3(x1 + e, top, z1 + e), v3(x1 + e, top + rh, rz), v3(x0 - e, top + rh, rz), v3(x0 - e, top, z1 + e), 0, 0, (x1 - x0) / 6, (z1 - z0) / 8, roof_rgb, 0.7f);
    mb_quad(mb, v3(x0 - 0.6f, top, z0 - 0.6f), v3(x0 - 0.6f, top, z1 + 0.6f), v3(x0 - 0.6f, top + rh * 0.95f, rz), v3(x0 - 0.6f, top + rh * 0.95f, rz), 0xf2ecd8, 0.7f);
    mb_quad(mb, v3(x1 + 0.6f, top, z1 + 0.6f), v3(x1 + 0.6f, top, z0 - 0.6f), v3(x1 + 0.6f, top + rh * 0.95f, rz), v3(x1 + 0.6f, top + rh * 0.95f, rz), 0xf2ecd8, 0.85f);
    cquad(v3_add(o, v3(x0 - e, top, z0 - e)), v3_add(o, v3(x0 - e, top + rh, rz)), v3_add(o, v3(x1 + e, top + rh, rz)), v3_add(o, v3(x1 + e, top, z0 - e)), S_WALL);
    cquad(v3_add(o, v3(x1 + e, top, z1 + e)), v3_add(o, v3(x1 + e, top + rh, rz)), v3_add(o, v3(x0 - e, top + rh, rz)), v3_add(o, v3(x0 - e, top, z1 + e)), S_WALL);
    mb_box(mb, v3(x1 - 5, top + rh * 0.4f, rz + 2), v3(x1 - 3, top + rh + 2, rz + 4), 0x8a8f93); /* chimney */
}

/* The king's castle (classic LEGO castle in grey): curtain walls with crenellations, a gatehouse with a
 * raised portcullis facing the road, four corner towers with flags, a wall walk reached by a ramp,
 * the keep with arched windows, a well and the treasure chest. Home of the king and his knights. */
static void king_castle(MeshBuilder *mb, Vec3 o, f32 m, int low) {
    u32 tw = texcache_get("gamedata/racec2r0/ktbrick.brt"), tg = texcache_get("gamedata/racec0r0/rkgate.brt");
    u32 tcr = texcache_get("gamedata/racec0r0/rktowtop.brt"), tdr = texcache_get("gamedata/racec0r0/rkdoor.brt");
    u32 twin = texcache_get("gamedata/racec0r0/rrclwin1.brt"), tgr = texcache_get("gamedata/racec2r0/ktgravl.brt");
    const u32 CW = 0xc4c8ca; /* classic light grey castle */
    /* half size, wall height/thickness, gate half width; low: walls you can nearly see over (no wall walk) */
    const f32 S = 40, H = low ? 4.6f : 16, T = 3, G = 6, by = g_by, wy = H - 2.6f;
    const f32 WH = low ? 1.9f : H, CR = low ? 0.8f : 2.5f; /* curtain wall + merlons: low enough to hop over on the knights' island (round 33) */
    f32 a = m - S, b = m + S;
    if (tgr) { mb_texture(mb, tgr); mb_box_tiled(mb, v3(a + T, by, a + T), v3(b - T, by + 0.08f, b - T), 0xffffff, 16.0f); }
    /* curtain walls (gate gap in the -z wall) */
    solid(mb, o, tw, v3(a, by, a), v3(m - G, by + WH, a + T), CW, 8.0f);
    solid(mb, o, tw, v3(m + G, by, a), v3(b, by + WH, a + T), CW, 8.0f);
    solid(mb, o, tw, v3(a, by, b - T), v3(b, by + WH, b), CW, 8.0f); /* (the crawl passage of round 30 is gone: the wall is jumpable) */
    solid(mb, o, tw, v3(a, by, a), v3(a + T, by + WH, b), CW, 8.0f);
    solid(mb, o, tw, v3(b - T, by, a), v3(b, by + WH, b), CW, 8.0f);
    u32 save = t_wall;
    t_wall = tw;
    if (!low) crenels(mb, a, a, b, b, by + WH, CW);
    else { /* the same, but none over the gate opening (they hung in the air there) */
        for (f32 x = a; x + 2 <= b; x += 5) {
            if (x + 2.5f > m - G - 8 && x < m + G + 8) continue;
            tbox(mb, t_wall, v3(x, by + WH, a), v3(x + 2.5f, by + WH + CR, a + 2), CW, BRICK_H * 2);
        }
        for (f32 x = a; x + 2 <= b; x += 5) tbox(mb, t_wall, v3(x, by + WH, b - 2), v3(x + 2.5f, by + WH + CR, b), CW, BRICK_H * 2);
        for (f32 z = a + 5; z + 2 <= b - 3; z += 5) {
            tbox(mb, t_wall, v3(a, by + WH, z), v3(a + 2, by + WH + CR, z + 2.5f), CW, BRICK_H * 2);
            tbox(mb, t_wall, v3(b - 2, by + WH, z), v3(b, by + WH + CR, z + 2.5f), CW, BRICK_H * 2);
        }
    }
    /* gatehouse: two towers and the arch with the raised portcullis */
    tower_look(mb, m - G - 4, a + 1, 4, H + 8, CW);
    cbox(v3_add(o, v3(m - G - 8, by, a - 3)), v3_add(o, v3(m - G, by + H + 8, a + 5)));
    tower_look(mb, m + G + 4, a + 1, 4, H + 8, CW);
    cbox(v3_add(o, v3(m + G, by, a - 3)), v3_add(o, v3(m + G + 8, by + H + 8, a + 5)));
    if (!low) solid(mb, o, tw, v3(m - G, by + 10, a - 1), v3(m + G, by + H + 2, a + T + 1), CW, 8.0f);
    if (tg && !low) {
        mb_texture(mb, tg);
        mb_quad_uv(mb, v3(m - G, by + 7, a - 1.1f), v3(m - G, by + 10, a - 1.1f), v3(m + G, by + 10, a - 1.1f), v3(m + G, by + 7, a - 1.1f), 0, 0.7f, 2, 1, 0xffffff, 1.0f);
    }
    /* corner towers (taller) with crenellations and the king's flags */
    for (int k = 0; k < 4; k++) {
        f32 cx = (k & 1) ? b - 3 : a + 3, cz = (k & 2) ? b - 3 : a + 3;
        tower_look(mb, cx, cz, 6, H + 10, CW);
        cbox(v3_add(o, v3(cx - 6, by, cz - 6)), v3_add(o, v3(cx + 6, by + H + 10, cz + 6)));
        if (tcr) { /* a band of the castle-top texture under the battlements */
            mb_texture(mb, tcr);
            f32 y = by + H + 6;
            mb_quad_uv(mb, v3(cx - 6.05f, y, cz - 6.05f), v3(cx - 6.05f, y + 4, cz - 6.05f), v3(cx + 6.05f, y + 4, cz - 6.05f), v3(cx + 6.05f, y, cz - 6.05f), 0, 1, 3, 0, 0xffffff, 1.0f);
            mb_quad_uv(mb, v3(cx + 6.05f, y, cz + 6.05f), v3(cx + 6.05f, y + 4, cz + 6.05f), v3(cx - 6.05f, y + 4, cz + 6.05f), v3(cx - 6.05f, y, cz + 6.05f), 0, 1, 3, 0, 0xffffff, 0.75f);
        }
        flag(mb, cx, cz, by + H + 12.5f, k & 1 ? 0x0055BF : 0xC91A09, 0xF2CD37);
    }
    if (g_w->npu_spot < 32 && !low) g_w->pu_spot[g_w->npu_spot++] = v3_add(o, v3(a + T + 2.5f, by + wy + 0.6f, b - T - 2.5f)); /* far corner of the wall walk */
    /* wall walk round the inside, reached by a ramp along the east wall */
    for (int sd = 0; sd < 4 && !low; sd++) {
        Vec3 n = sd == 0 ? v3(a + T, by + wy - 0.6f, a + T) : sd == 1 ? v3(a + T, by + wy - 0.6f, b - T - 4) : sd == 2 ? v3(a + T, by + wy - 0.6f, a + T) : v3(b - T - 4, by + wy - 0.6f, a + T);
        Vec3 x = sd == 0 ? v3(b - T, by + wy, a + T + 4) : sd == 1 ? v3(b - T, by + wy, b - T) : sd == 2 ? v3(a + T + 4, by + wy, b - T) : v3(b - T, by + wy, b - T);
        if (sd == 0) { /* not over the gate opening: two halves */
            solid(mb, o, t_planks, n, v3(m - G, x.y, x.z), 0xffffff, 6.0f);
            solid(mb, o, t_planks, v3(m + G, n.y, n.z), x, 0xffffff, 6.0f);
        } else {
            solid(mb, o, t_planks, n, x, 0xffffff, 6.0f);
        }
    }
    if (!low) { /* the ramp: up along the inside of the east wall, from the back to the front */
        f32 x0 = b - T - 4, x1 = b - T, z0 = b - 30, z1 = a + 12, y0 = by, y1 = by + wy;
        (void)z1;
        Vec3 p[4] = {v3(x0, y0, z0), v3(x0, y1, b - T - 4 - 40), v3(x1, y1, b - T - 4 - 40), v3(x1, y0, z0)};
        mb_texture(mb, t_planks);
        f32 uv[8] = {0, 0, 0, 5, 1, 5, 1, 0};
        u32 cc[4] = {0xffffff, 0xffffff, 0xffffff, 0xffffff};
        mb_quad4(mb, p, uv, cc);
        cquad(v3_add(o, p[0]), v3_add(o, p[1]), v3_add(o, p[2]), v3_add(o, p[3]), S_ROAD);
    }
    /* the keep: tall, arched windows, a wooden door, battlements */
    f32 kx0 = m - 15, kx1 = m + 15, kz0 = b - T - 26, kz1 = b - T, kh = low ? 91.0f : 30; /* (round 69: as high as Robin Hood's tree - rope bridges) */
    solid(mb, o, tw, v3(kx0, by, kz0), v3(kx1, by + kh, kz1), CW, 8.0f);
    if (low) g_cren_anchor = BA_KEEP, g_cren_o = o;
    crenels(mb, kx0, kz0, kx1, kz1, by + kh, CW);
    g_cren_anchor = -1;
    t_wall = save;
    if (tdr) {
        mb_texture(mb, tdr);
        mb_quad_uv(mb, v3(m - 3, by, kz0 - 0.1f), v3(m - 3, by + 8, kz0 - 0.1f), v3(m + 3, by + 8, kz0 - 0.1f), v3(m + 3, by, kz0 - 0.1f), 0, 1, 1, 0, 0xffffff, 1.0f);
    }
    if (twin) {
        mb_texture(mb, twin);
        for (int r = 0; r < 2; r++)
            for (int k = -1; k <= 1; k += 2) {
                f32 x = m + k * 8, y = by + 13 + r * 9;
                mb_quad_uv(mb, v3(x - 2.5f, y, kz0 - 0.1f), v3(x - 2.5f, y + 6, kz0 - 0.1f), v3(x + 2.5f, y + 6, kz0 - 0.1f), v3(x + 2.5f, y, kz0 - 0.1f), 0, 1, 1, 0, 0xffffff, 1.0f);
            }
    }
    flag(mb, m - 10, (kz0 + kz1) * 0.5f, by + kh, 0x0055BF, 0xF2CD37); /* standing on the roof */
    if (low && g_ladder && g_w->nlad < 48) { /* a ladder up the front of the keep: a power-up waits on its roof */
        f32 lx = m + 11, lz = kz0 - 0.4f;
        stack_ladder(v3_add(o, v3(lx, by, lz)), v3(0, 0, -1), kh + 0.3f); /* (round 69: stacked - the keep is 91 high) */
        /* (round 49: no power-up up there any more - the knight's sword lies there instead, see below) */
    }
    /* a well in the courtyard */
    solid(mb, o, tw, v3(m - 18, by, m - 4), v3(m - 12, by + 2.6f, m + 2), CW, 4.0f);
    mb_box(mb, v3(m - 17.5f, by + 2.6f, m - 1.3f), v3(m - 12.5f, by + 2.7f, m - 0.7f), 0x1b2a34);
    mb_box(mb, v3(m - 18, by + 2.6f, m - 1.3f), v3(m - 17.4f, by + 7, m - 0.7f), 0x5a3a20);
    mb_box(mb, v3(m - 12.6f, by + 2.6f, m - 1.3f), v3(m - 12, by + 7, m - 0.7f), 0x5a3a20);
    mb_box(mb, v3(m - 18.5f, by + 7, m - 3.5f), v3(m - 11.5f, by + 7.6f, m + 1.5f), 0x8a3a20);
    /* the king and his knights (gang group 11): the king in front of the keep, guards at the gate and on the walls */
    add_post(v3_add(o, v3(m, by + 0.3f, kz0 - 6)), 0, -1, POST_GANG, 11, 1);
    g_w->treasure_at[1] = v3_add(o, v3(m + 4.0f, by + 0.3f, kz0 - 8)); /* the knight's sword, before the king (round 36) */
    add_post(v3_add(o, v3(m - G - 3, by + 0.3f, a - 6)), 0, -1, POST_GANG, 11, 1);
    add_post(v3_add(o, v3(m + G + 3, by + 0.3f, a - 6)), 0, -1, POST_GANG, 11, 1);
    f32 gy = low ? by + 0.3f : by + wy + 0.3f; /* on the wall walk - or, with low walls, just inside them */
    add_post(v3_add(o, v3(m - 20, gy, a + T + 2)), 0, -1, POST_GANG, 11, 1);
    if (!low) post_fixed();
    add_post(v3_add(o, v3(m + 20, gy, a + T + 2)), 0, -1, POST_GANG, 11, 1);
    if (!low) post_fixed();
    add_post(v3_add(o, v3(a + T + 2, gy, m)), -1, 0, POST_GANG, 11, 1);
    if (!low) post_fixed();
    if (low) { /* the treasure on top of the keep, two knights standing guard up there for good */
        f32 ry = by + kh + 0.3f, rz = (kz0 + kz1) * 0.5f;
        g_w->treasure_at[1] = v3_add(o, v3(m + 2, ry, rz)); /* round 49: the knight's sword on top of the keep (no chest up there) */
        add_post(v3_add(o, v3(m - 6, ry, kz0 + 3)), 0, -1, POST_GANG, 11, 1);
        post_fixed();
        add_post(v3_add(o, v3(m + 8, ry, kz0 + 3)), 0, -1, POST_GANG, 11, 1);
        post_fixed();
    } else {
        add_post(v3_add(o, v3(m + 10, by + 0.3f, m - 8)), 0, -1, POST_GANG, 11, 1);
        add_post(v3_add(o, v3(m - 8, by + 0.3f, m + 6)), 1, 0, POST_GANG, 11, 1);
        add_chest(v3_add(o, v3(m + 10, by + 0.3f, kz0 - 3)));
    }
    /* 21-12: LR's shield bricks on the inside of the side walls, a crossbow by the gate, the sword in its holder by
     * the well (bricks.bpl; breakable) */
    for (int sd = -1; sd <= 1; sd += 2) {
        f32 wx = sd < 0 ? a + T + 1.8f : b - T - 1.8f;
        bpl_prop_at(NULL, "sa0011", "ltgray", v3_add(o, v3(wx, by, m - 12)), v3((f32)-sd, 0, 0), 1.6f, 1);
        bpl_prop_at(NULL, "sa0010", "ltgray", v3_add(o, v3(wx, by, m + 12)), v3((f32)-sd, 0, 0), 1.6f, 1);
    }
    bpl_prop_at(NULL, "s00017", "ltgray", v3_add(o, v3(m + 14, by, a + T + 7)), v3(0, 0, -1), 1.3f, 1);
    bpl_prop_at(NULL, "sSWORD", "dkgray", v3_add(o, v3(m - 15, by, m + 9)), v3(1, 0, 0), 1.3f, 1);
}
