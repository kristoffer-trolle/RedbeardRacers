/* Part of worldgen.c - included there, one translation unit (it shares the generator's state and helpers).
 * The harbour (whole ships, piers, cranes), the cave, rowboats and the volcano's lava. */

/* A whole sailing ship (LR's track ships are only modelled on the side facing the track).
 * Bow towards +x, waterline at y 0. Pirate ship: striped sails with skull, Jolly Roger;
 * imperial: blue/white sails. Textures from the Pirate tracks. */
static f32 ship_halfw(f32 x) {
    const f32 B = 10.0f;
    if (x < 14.0f) return x < -30.0f ? B * (0.85f + 0.15f * (x + 34.0f) / 4.0f) : B;
    f32 t = (x - 14.0f) / 22.0f;
    return B * (1.0f - t * t);
}
static void ship(MeshBuilder *mb, int imperial) {
    u32 t_side = texcache_get("gamedata/racec2r1/psside.brt"), t_stern = texcache_get("gamedata/racec2r1/psmidshp.brt");
    u32 t_sail = texcache_get(imperial ? "gamedata/racec0r1/shipsml.brt" : "gamedata/racec2r1/pssail1.brt");
    u32 t_jolly = texcache_get("gamedata/racec2r1/pssailsk.brt");
    u32 white[4] = {0xffffff, 0xffffff, 0xffffff, 0xffffff}, shade[4] = {0xb0b0b0, 0xb0b0b0, 0xb0b0b0, 0xb0b0b0};
    /* hull sides: x from stern (-34) to bow (36), keel narrower than the gunwale */
    for (int sd = -1; sd <= 1; sd += 2)
        for (f32 x = -34.0f; x < 36.0f; x += 5.0f) {
            f32 x1 = MIN(x + 5.0f, 36.0f), w0 = ship_halfw(x), w1 = ship_halfw(x1);
            f32 y0 = x < -20 ? 13.0f : 7.0f, y1 = x1 <= -20 ? 13.0f : 7.0f;
            Vec3 p[4] = {v3(x, -3, sd * w0 * 0.55f), v3(x, y0, sd * w0), v3(x1, y1, sd * w1), v3(x1, -3, sd * w1 * 0.55f)};
            f32 uv[8] = {x / 12, 1, x / 12, 0, x1 / 12, 0, x1 / 12, 1};
            mb_texture(mb, t_side);
            mb_quad4(mb, p, uv, sd > 0 ? white : shade);
            /* deck planks between the sides */
            if (sd > 0) {
                f32 d0 = x < -20 ? 12.0f : 6.0f, d1 = x1 <= -20 ? 12.0f : 6.0f;
                Vec3 q[4] = {v3(x, d0, -w0), v3(x, d0, w0), v3(x1, d1, w1), v3(x1, d1, -w1)};
                f32 quv[8] = {x / 8, 0, x / 8, 2, x1 / 8, 2, x1 / 8, 0};
                mb_texture(mb, t_planks);
                mb_quad4(mb, q, quv, white);
            }
        }
    { /* stern with its windows, and the front wall of the stern castle */
        f32 w = ship_halfw(-34.0f);
        Vec3 p[4] = {v3(-34, -3, -w * 0.55f), v3(-34, 13, -w), v3(-34, 13, w), v3(-34, -3, w * 0.55f)};
        f32 uv[8] = {0, 1, 0, 0, 1, 0, 1, 1};
        mb_texture(mb, t_stern);
        mb_quad4(mb, p, uv, white);
        mb_box(mb, v3(-20.5f, 6, -10), v3(-19.5f, 12, 10), 0x5a3a20);
        mb_box(mb, v3(-35, 13, -9), v3(-20, 14.2f, -8.4f), 0x5a3a20); /* rail */
        mb_box(mb, v3(-35, 13, 8.4f), v3(-20, 14.2f, 9), 0x5a3a20);
        mb_box(mb, v3(-36, 12, -3), v3(-34, 15, 3), 0xF2CD37); /* stern lantern */
    }
    for (int sd = -1; sd <= 1; sd += 2) /* gunwale rails and cannons */
        for (f32 x = -18; x < 18; x += 7) {
            mb_box(mb, v3(x, 7, sd * 10 - 0.4f), v3(x + 7, 8, sd * 10 + 0.4f), 0x3a2414);
            mb_box(mb, v3(x + 2, 3.2f, sd * 10.2f - 0.6f + sd * 1.4f), v3(x + 4, 4.6f, sd * 10.2f + 0.6f + sd * 1.4f), 0x1b1b1b);
        }
    mb_box(mb, v3(30, 5, -0.6f), v3(48, 6.2f, 0.6f), 0x5a3a20); /* bowsprit */
    static const f32 mx[3] = {-12.0f, 4.0f, 20.0f}, mh[3] = {48.0f, 56.0f, 44.0f};
    for (int m = 0; m < 3; m++) {
        f32 x = mx[m], top = mh[m];
        mb_box(mb, v3(x - 0.8f, 6, -0.8f), v3(x + 0.8f, top, 0.8f), 0x5a3a20);
        /* two sails per mast, billowing forward */
        for (int k = 0; k < 2; k++) {
            f32 y0 = k ? top - 18.0f : 15.0f, y1 = k ? top - 4.0f : top - 20.0f, hw = k ? 8.0f : 12.0f;
            mb_box(mb, v3(x - 0.5f, y1, -hw - 1), v3(x + 0.5f, y1 + 0.8f, hw + 1), 0x3a2414); /* yard */
            for (int h = 0; h < 2; h++) { /* left and right half, bowed in the middle */
                f32 z0 = h ? 0 : -hw, z1 = h ? hw : 0;
                f32 b0 = h ? 2.5f : 0.6f, b1 = h ? 0.6f : 2.5f;
                Vec3 p[4] = {v3(x + 1 + b0, y0, z0), v3(x + 1 + b0 * 0.6f, y1, z0), v3(x + 1 + b1 * 0.6f, y1, z1),
                             v3(x + 1 + b1, y0, z1)};
                f32 uv[8] = {h * 0.5f, 1, h * 0.5f, 0, h * 0.5f + 0.5f, 0, h * 0.5f + 0.5f, 1};
                mb_texture(mb, t_sail);
                mb_quad4(mb, p, uv, white);
            }
        }
    }
    { /* flag at the top of the main mast */
        Vec3 p[4] = {v3(4, 57, 0), v3(4, 63, 0), v3(-5, 63, 0), v3(-5, 57, 0)};
        f32 uv[8] = {0, 1, 0, 0, 1, 0, 1, 1};
        if (imperial) {
            mb_quad(mb, p[0], p[1], p[2], p[3], 0x0055BF, 1.0f);
        } else {
            mb_texture(mb, t_jolly);
            mb_quad4(mb, p, uv, white);
        }
    }
}

/* the piers (for the footpaths out to the ships, added once the pavements exist) */
static struct { Vec3 o; f32 len, gx, sd, deck; int ok; } g_pier[3];
static int g_ship_safe = -1; /* (22-12: its index in World.chests - BRW_SITES logs it) */
#define SHIP_Z 30.0f /* ships lie this far out from the middle of their pier */

/* harbour: wooden piers from the west coast out into the sea, ships moored at them */
static void island_harbour(void) {
    for (int p = 0; p < 3; p++) {
        f32 z = (-40.0f + p * 90.0f) * KS, x = -150.0f * KS;
        while (x > -ISL_HALF + 5 && isl_h(x, z) > 0.6f) x -= 4.0f; /* walk west to the waterline */
        if (x <= -ISL_HALF + 5) continue;
        f32 len = 90.0f, y = 2.0f;
        MeshBuilder mb;
        mb_begin(&mb, g_a, len + 20.0f);
        Vec3 o = v3(g_ic.x + x - len, 0, g_ic.z + z);
        if (t_planks) mb_texture(&mb, t_planks);
        const f32 PW = 18.0f; /* half width of the pier (3x as wide as before: room to pass the crates) */
        mb_box_tiled(&mb, v3(0, y - 1.0f, -PW), v3(len + 12, y, PW), 0xffffff, 8.0f);
        for (f32 px = 4; px < len + 10; px += 14) { /* posts */
            mb_box(&mb, v3(px - 0.7f, -7, -PW - 0.8f), v3(px + 0.7f, y + 2.0f, -PW + 0.6f), 0x5a3a20);
            mb_box(&mb, v3(px - 0.7f, -7, PW - 0.6f), v3(px + 0.7f, y + 2.0f, PW + 0.8f), 0x5a3a20);
        }
        cquad(v3_add(o, v3(0, y, -PW)), v3_add(o, v3(0, y, PW)), v3_add(o, v3(len + 12, y, PW)),
              v3_add(o, v3(len + 12, y, -PW)), S_ROAD);
        { /* a wide, even gangway ramp from the pier up to the ship's deck, and the whole deck to walk on */
            f32 sd = (p & 1) ? 1.0f : -1.0f, gx = len * 0.45f, deck = 5.5f, hw = 11.4f; /* 3x as wide as before */
            Vec3 a0 = v3(gx - hw, y, sd * 6.0f), a1 = v3(gx + hw, y, sd * 6.0f), b0 = v3(gx - hw, deck, sd * 21.2f), b1 = v3(gx + hw, deck, sd * 21.2f);
            Vec3 q[4] = {a0, b0, b1, a1};
            f32 uv[8] = {0, 0, 0, 3, 1, 3, 1, 0};
            u32 cc[4] = {0xffffff, 0xffffff, 0xffffff, 0xffffff};
            if (t_planks) mb_texture(&mb, t_planks);
            mb_quad4(&mb, q, uv, cc);
            Vec3 q2[4] = {a1, b1, b0, a0}; /* seen from below too */
            mb_quad4(&mb, q2, uv, cc);
            for (int r = -1; r <= 1; r += 2) { /* hand rails on posts */
                f32 rx = gx + r * (hw + 0.2f);
                for (int k = 0; k <= 4; k++) {
                    f32 t = k / 4.0f, zz = sd * (6.0f + 15.2f * t), yy = y + (deck - y) * t;
                    mb_box(&mb, v3(rx - 0.2f, yy, zz - 0.2f), v3(rx + 0.2f, yy + 2.6f, zz + 0.2f), 0x5a3a20);
                }
                Vec3 r0 = v3(rx, y + 2.4f, sd * 6.0f), r1 = v3(rx, deck + 2.4f, sd * 21.2f);
                mb_quad(&mb, r0, v3(r0.x, r0.y + 0.35f, r0.z), v3(r1.x, r1.y + 0.35f, r1.z), r1, 0x8a6038, 1.0f);
                mb_quad(&mb, r1, v3(r1.x, r1.y + 0.35f, r1.z), v3(r0.x, r0.y + 0.35f, r0.z), r0, 0x8a6038, 1.0f);
                cquad(v3_add(o, v3(rx, y, sd * 6.0f)), v3_add(o, v3(rx, y + 2.6f, sd * 6.0f)), v3_add(o, v3(rx, deck + 2.6f, sd * 21.2f)),
                      v3_add(o, v3(rx, deck, sd * 21.2f)), S_WALL);
            }
            cquad(v3_add(o, a0), v3_add(o, b0), v3_add(o, b1), v3_add(o, a1), S_ROAD);
            /* the ship's main deck (ship: bow towards -x, centred on gx, z = sd * 24, deck y ~5.5) */
            f32 cz = sd * SHIP_Z;
            cquad(v3_add(o, v3(gx - 31, deck, cz - 9)), v3_add(o, v3(gx - 31, deck, cz + 9)), v3_add(o, v3(gx + 19.5f, deck, cz + 9)),
                  v3_add(o, v3(gx + 19.5f, deck, cz - 9)), S_ROAD);
            /* bulwarks along both sides (an opening for the gangway) and the wall of the stern castle */
            for (int s2 = -1; s2 <= 1; s2 += 2) {
                f32 zz = cz + s2 * 9.6f;
                if (s2 == -(int)sd) {
                    cbox(v3_add(o, v3(gx - 31, deck, zz - 0.4f)), v3_add(o, v3(gx - hw - 0.3f, deck + 2.6f, zz + 0.4f)));
                    cbox(v3_add(o, v3(gx + hw + 0.3f, deck, zz - 0.4f)), v3_add(o, v3(gx + 19.5f, deck + 2.6f, zz + 0.4f)));
                } else {
                    cbox(v3_add(o, v3(gx - 31, deck, zz - 0.4f)), v3_add(o, v3(gx + 19.5f, deck + 2.6f, zz + 0.4f)));
                }
            }
            cbox(v3_add(o, v3(gx + 19.5f, deck, cz - 9.6f)), v3_add(o, v3(gx + 20.5f, deck + 7.0f, cz + 9.6f)));
            cbox(v3_add(o, v3(gx - 32, deck, cz - 9.6f)), v3_add(o, v3(gx - 31, deck + 2.6f, cz + 9.6f))); /* the bow */
            /* who is on board: admirals on the imperial ship, pirates on the ones with the Jolly Roger;
             * a power-up at the bow for whoever explores */
            static const f32 crew[3][2] = {{-24, 0}, {8, 4}, {-8, -4}};
            for (int k = 0; k < 3; k++) {
                Vec3 pp = v3_add(o, v3(gx + crew[k][0], deck + 0.2f, cz + sd * crew[k][1]));
                add_post(pp, k == 0 ? -1.0f : 0.0f, k == 0 ? 0.0f : -sd, POST_GANG, p == 1 ? 0 : 12, 1);
                post_fixed();
            }
            if (g_w->npu_spot < 32) g_w->pu_spot[g_w->npu_spot++] = v3_add(o, v3(gx - 28, deck, cz));
            if (p == 0 && g_w->nchests < MAX_CHESTS) /* 22-12: a money safe on the first pirate ship, on the deck by the stern castle */
                g_w->chests[g_w->nchests++] = v3_add(o, v3(gx + 15.0f, deck, cz - sd * 5.0f)), g_ship_safe = g_w->nchests - 1;
            g_pier[p].o = o;
            g_pier[p].len = len;
            g_pier[p].gx = gx;
            g_pier[p].sd = sd;
            g_pier[p].deck = deck;
            g_pier[p].ok = 1;
            if (plat_getenv("BRW_SITES")) LOG("ship %d: gangway foot %.0f %.0f, deck centre %.0f %.0f (safe %d)", p, o.x + gx, o.z + sd * 6.0f, o.x + gx - 6, o.z + cz, g_ship_safe);
        }
        Model *m = mb_finish(&mb, "pier");
        if (m) add_inst(m, m4_translate(o), v3_add(o, v3(len * 0.5f, 0, 0)), len);
        /* barrels and boxes on the pier, a ship alongside */
        g_by = y;
        prop(v3(g_ic.x, 0, g_ic.z), 0, x - 20, z + 2);
        brk_begin();
        place_model(g_m_boxes, 0.22f, g_ic, x - 45, z - 2, y, frnd(0, 3.1f), 1.0f, 1);
        g_brk_kind = 1;
        brk_end(3.0f);
        brk_begin();
        place_model(g_m_cart, 0.3f, g_ic, x - 62, z + 3, y, 1.5707963f, 1.0f, 1);
        brk_end(3.0f);
        if (p == 1 && 0) { /* cargo crane at the end of the middle pier - 16-12: gone (it looked like a cannon with a rope standing up in the air) */
            place_model(g_m_cbase, 0.3f, g_ic, x - len + 10, z, y, 0, 1.0f, 1);
            place_model(g_m_crane, 0.32f, g_ic, x - len + 10, z, y + 9.0f, 1.5707963f, 1.0f, 0);
        }
        g_by = CURB;
        { /* a ship alongside, bow out to sea (-x) */
            MeshBuilder sm;
            mb_begin(&sm, g_a, 70.0f);
            ship(&sm, p == 1);
            Model *shp = mb_finish(&sm, "ship");
            Vec3 sp = v3(g_ic.x + x - len * 0.55f, -0.5f, g_ic.z + z + (p & 1 ? SHIP_Z : -SHIP_Z));
            Mat4 sx = {{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, sp.x, sp.y, sp.z, 1}};
            if (shp) add_inst(shp, sx, v3_add(sp, v3(0, 25, 0)), 60.0f);
        }
    }
}


/* Treasure cave: a dead-end cave dug into the west face of Skull Rock, with a chest
 * full of gold at the back. Rock above it is tunnel roof (collision ignores it). */
static f32 g_cave_floor;
static void cave_carve(void) {
    const f32 x0 = -250.0f * KS, x1 = x0 + 60.0f, cz = 250.0f * KS, hw = 11.0f;
    g_cave_floor = MAX(isl_h(x0 - 6, cz), 3.0f);
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N; ix++) {
            f32 vx = -ISL_HALF + ix * ISL_CELL, vz = -ISL_HALF + iz * ISL_CELL;
            if (vx < x0 - ISL_CELL || vx > x1 + ISL_CELL || fabsf(vz - cz) > hw + ISL_CELL) continue;
            int k = hf_index(ix, iz);
            g_cavem[k] = fabsf(vz - cz) <= hw ? 2 : 1;
            g_tnear[k] = 0; /* (the cave's own roof - not the volcano tunnel's: its ground isn't lifted, the mouth stays open) */
            if (g_hd[k] >= g_cave_floor + 16.0f) {
                g_roof[k] = 1;
            } else if (fabsf(vz - cz) <= hw) {
                if (vx <= x0 + 1.0f) g_hd[k] = g_cave_floor; /* the open mouth */
                else { /* round 68: low ground over the vault further in: raise it over the vault and make it roof (before it was cut
                        * down to the floor too: open trench edges along the cave = holes beside it, the vault seen from outside) */
                    g_hd[k] = MAX(g_hd[k], g_cave_floor + 14.5f);
                    g_roof[k] = 1;
                }
            }
        }
}

static void cave_build(void) {
    const f32 x0 = -250.0f * KS, x1 = x0 + 60.0f, cz = 250.0f * KS, R = 11.0f, top = 13.0f;
    f32 fy = g_cave_floor;
    MeshBuilder mb;
    mb_begin(&mb, g_a, 80.0f);
    Vec3 o = v3(g_ic.x + x0, 0, g_ic.z + cz);
    const int SEG = 7;
    for (f32 x = 0; x < x1 - x0; x += 6.0f) { /* rock vault */
        for (int k = 0; k < SEG; k++) {
            f32 a0 = 3.14159265f * k / SEG, a1 = 3.14159265f * (k + 1) / SEG;
            Vec3 r[4] = {v3(x, fy + top * sinf(a0), R * cosf(a0)), v3(x + 6, fy + top * sinf(a0), R * cosf(a0)),
                         v3(x + 6, fy + top * sinf(a1), R * cosf(a1)), v3(x, fy + top * sinf(a1), R * cosf(a1))};
            f32 uv[8] = {x / 12, k / 3.0f, (x + 6) / 12, k / 3.0f, (x + 6) / 12, (k + 1) / 3.0f, x / 12, (k + 1) / 3.0f};
            u32 c[4] = {0x807868, 0x706858, 0x706858, 0x807868};
            mb_texture(&mb, t_rock);
            mb_quad4(&mb, r, uv, c);
        }
    }
    { /* round 68: a rock face round the entrance arch (closes the gap between the round vault and the square ground cells) */
        const f32 W = R + 8.0f, H = fy + top + 10.0f, B = fy - 1.0f;
        for (int k = 0; k < SEG; k++) {
            f32 a0 = 3.14159265f * k / SEG, a1 = 3.14159265f * (k + 1) / SEG;
            Vec3 in0 = v3(0, fy + top * sinf(a0), R * cosf(a0)), in1 = v3(0, fy + top * sinf(a1), R * cosf(a1));
            Vec3 ou[2];
            for (int e = 0; e < 2; e++) { /* the arch point pushed out along its angle to the face's rectangle */
                f32 a = e ? a1 : a0, cz2 = cosf(a), sy = sinf(a);
                f32 tz = fabsf(cz2) > 1e-4f ? W / fabsf(cz2) : 1e9f, ty = sy > 1e-4f ? (H - fy) / sy : 1e9f, t = MIN(tz, ty);
                ou[e] = v3(0, fy + sy * t, cz2 * t);
            }
            if (k == 0) ou[0].y = B;
            if (k == SEG - 1) ou[1].y = B;
            Vec3 q[4] = {in0, ou[0], ou[1], in1};
            f32 uv[8] = {0, 0, 0, 1, 1, 1, 1, 0};
            u32 c[4] = {0x6a5a48, 0x6a5a48, 0x6a5a48, 0x6a5a48};
            mb_texture(&mb, t_rock);
            mb_quad4(&mb, q, uv, c);
            if (k == 0 || k == SEG - 1) { /* the corner down to the floor */
                Vec3 lo = v3(0, B, k == 0 ? W : -W), lo2 = v3(0, B, k == 0 ? R : -R);
                Vec3 inn = k == 0 ? in0 : in1, ouu = k == 0 ? ou[0] : ou[1];
                Vec3 t1[4] = {lo2, inn, ouu, lo};
                mb_quad4(&mb, t1, uv, c);
            }
        }
    }
    f32 L = x1 - x0;
    mb_quad(&mb, v3(L, fy, -R), v3(L, fy + top, -R), v3(L, fy + top, R), v3(L, fy, R), 0x3a2a1a, 0.6f); /* back wall */
    /* the floor: trodden sand (the sea and the terrain under the rock do not show through) */
    if (t_sand) mb_texture(&mb, t_sand);
    {
        Vec3 fq[4] = {v3(0, fy + 0.08f, -R), v3(0, fy + 0.08f, R), v3(L, fy + 0.08f, R), v3(L, fy + 0.08f, -R)};
        Vec3 ap[4] = {v3(-8, fy + 0.07f, -R - 7), v3(-8, fy + 0.07f, R + 7), v3(0, fy + 0.07f, R + 7), v3(0, fy + 0.07f, -R - 7)};
        f32 auv[8] = {0, 0, 0, 5, 1.3f, 5, 1.3f, 0}; /* round 68: an apron under the mouth's left-out ground cells (holes beside the floor) */
        u32 ac[4] = {0xa89878, 0xa89878, 0xa89878, 0xa89878};
        mb_quad4(&mb, ap, auv, ac);
        f32 fuv[8] = {0, 0, 0, 4, L / 6, 4, L / 6, 0};
        u32 fc[4] = {0xa89878, 0xa89878, 0x786850, 0x786850};
        mb_quad4(&mb, fq, fuv, fc);
    }
    add_chest(v3_add(o, v3(L - 6, fy + 0.1f, 0))); /* the treasure: E opens it */
    if (g_w->npu_spot < 32) g_w->pu_spot[g_w->npu_spot++] = v3_add(o, v3(L - 18, fy, 4)); /* and a reward for finding the cave */
    for (int g = 0; g < 9; g++) /* gold coins spilling out */
        mb_box(&mb, v3(L - 11 - (g % 3) * 1.3f, fy, -2 + (g / 3) * 1.4f),
               v3(L - 10.2f - (g % 3) * 1.3f, fy + 0.3f + (g & 1) * 0.3f, -1.2f + (g / 3) * 1.4f), 0xF2CD37);
    /* a skull over the entrance */
    mb_box(&mb, v3(-0.5f, fy + top + 1, -2), v3(0.5f, fy + top + 4, 2), 0xF4F4F4);
    Model *m = mb_finish(&mb, "cave");
    if (m) add_inst(m, m4_translate(o), v3_add(o, v3(L * 0.5f, fy, 0)), L);
    /* collision: floor, side walls, ceiling, back wall */
    Vec3 a = v3_add(o, v3(0, fy, -R)), b = v3_add(o, v3(L, fy, -R)), c = v3_add(o, v3(L, fy, R)), d = v3_add(o, v3(0, fy, R));
    cquad(a, d, c, b, S_ROAD);
    cquad(v3_add(o, v3(-8, fy, -R - 7)), v3_add(o, v3(-8, fy, R + 7)), v3_add(o, v3(0, fy, R + 7)), v3_add(o, v3(0, fy, -R - 7)), S_ROAD); /* (round 68: the apron) */
    cquad(a, v3(a.x, a.y + top, a.z), v3(b.x, b.y + top, b.z), b, S_WALL);
    cquad(c, v3(c.x, c.y + top, c.z), v3(d.x, d.y + top, d.z), d, S_WALL);
    cquad(v3(a.x, a.y + top, a.z), v3(d.x, d.y + top, d.z), v3(c.x, c.y + top, c.z), v3(b.x, b.y + top, b.z), S_WALL);
    cquad(b, v3(b.x, b.y + top, b.z), v3(c.x, c.y + top, c.z), c, S_WALL);
}

/* little rowboats bobbing by the piers */
static void rowboats(void) {
    for (int k = 0; k < 5; k++) {
        f32 x = -ISL_HALF + 10 - frnd(0, 60), z = (-60.0f + k * 45.0f) * KS;
        MeshBuilder mb;
        mb_begin(&mb, g_a, 12.0f);
        mb_box(&mb, v3(-4, -0.4f, -1.6f), v3(4, 0.9f, 1.6f), 0x6a4a28);
        mb_box(&mb, v3(-3.4f, 0.3f, -1.1f), v3(3.4f, 0.95f, 1.1f), 0x3a2414);
        mb_box(&mb, v3(-0.6f, 0.9f, -1.5f), v3(0.6f, 1.1f, 1.5f), 0x8a6038); /* seat */
        Model *m = mb_finish(&mb, "rowboat");
        Vec3 p = v3(g_ic.x + x, 0, g_ic.z + z);
        if (m) add_inst(m, m4_mul(&(Mat4){{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, p.x, p.y, p.z, 1}}, &(Mat4){{0.94f, 0, 0.34f, 0, 0, 1, 0, 0, -0.34f, 0, 0.94f, 0, 0, 0, 0, 1}}), p, 6.0f);
    }
}

/* the volcano: a glowing lava lake in the crater and a lava stream down the north flank */
static void volcano_lava(void) {
    u32 t_lava = texcache_get("gamedata/racec0r3/mmlava.brt");
    f32 cx = VOL_X * KS, cz = VOL_Z * KS, bottom = isl_h(cx, cz), level = bottom + 9.0f;
    f32 rl = 4.0f;
    while (rl < 120.0f && isl_h(cx + rl, cz) < level && isl_h(cx - rl, cz) < level) rl += 2.0f;
    rl += 3.0f; /* reach under the crater wall */
    g_w->lava_c = v3(g_ic.x + cx, level, g_ic.z + cz);
    g_w->lava_r = rl - 3.0f;
    g_w->lava_y = level;
    g_w->nlava = 0;
    MeshBuilder mb;
    mb_begin(&mb, g_a, 260.0f);
    const int SEG = 24;
    u32 glow[4] = {0xffffff, 0xffe0a0, 0xffe0a0, 0xffffff};
    for (int k = 0; k < SEG; k++) { /* lake: fan of thin quads */
        f32 a0 = 6.2831853f * k / SEG, a1 = 6.2831853f * (k + 1) / SEG;
        Vec3 p[4] = {v3(0, level, 0), v3(rl * cosf(a0), level, rl * sinf(a0)), v3(rl * cosf(a1), level, rl * sinf(a1)),
                     v3(0, level, 0)};
        f32 uv[8] = {0, 0, rl * cosf(a0) / 12, rl * sinf(a0) / 12, rl * cosf(a1) / 12, rl * sinf(a1) / 12, 0, 0};
        mb_texture(&mb, t_lava);
        mb_quad4(&mb, p, uv, glow);
    }
    /* stream: from the lake over the north rim, down to the sea */
    f32 prevx = 0, prevz = rl * 0.6f, py = level, pw = 5.0f, v = 0;
    for (int i = 1; i < 80; i++) {
        f32 t = (f32)i;
        f32 x = sinf(t * 0.21f) * 9.0f + t * 1.2f, z = rl * 0.6f + t * 6.0f; /* meanders a little */
        f32 h = isl_h(cx + x, cz + z) + 0.5f;
        if (z < rl) h = MAX(h, level);
        f32 w = 5.0f + t * 0.12f;
        f32 dx = x - prevx, dz = z - prevz, dl = sqrtf(dx * dx + dz * dz) + 1e-4f, ux = -dz / dl, uz = dx / dl;
        Vec3 p[4] = {v3(prevx - ux * pw, py, prevz - uz * pw), v3(x - ux * w, h, z - uz * w), v3(x + ux * w, h, z + uz * w),
                     v3(prevx + ux * pw, py, prevz + uz * pw)};
        f32 uv[8] = {0, v, 0, v + dl / 12, 1.5f, v + dl / 12, 1.5f, v};
        mb_texture(&mb, t_lava);
        mb_quad4(&mb, p, uv, glow);
        if (g_w->nlava < 80) {
            g_w->lava_pts[g_w->nlava] = v3(g_ic.x + cx + x, h, g_ic.z + cz + z);
            g_w->lava_w[g_w->nlava++] = w;
        }
        v += dl / 12;
        prevx = x; prevz = z; py = h; pw = w;
        if (h < 1.0f) break; /* reached the sea */
        if (bch_t(cx + x, cz + z) > 0.0f) { /* the beach: it stops at the top of the sand against a bank of cooled dark rock */
            mb_texture(&mb, 0);
            for (int k = 0; k < 9; k++) {
                f32 a = (k - 4) * 0.36f, r = w + 0.6f + (k % 3) * 0.5f, s = 1.9f + (k % 2) * 0.7f, hh = 1.5f + (k * 5 % 4) * 0.45f;
                f32 rx = x + dx / dl * cosf(a) * r * 0.7f + ux * sinf(a) * r * 1.15f, rz = z + dz / dl * cosf(a) * r * 0.7f + uz * sinf(a) * r * 1.15f;
                f32 g = isl_h(cx + rx, cz + rz);
                mb_box(&mb, v3(rx - s, g - 1.0f, rz - s * 0.85f), v3(rx + s, g + hh, rz + s * 0.85f), (k & 1) ? 0x3a3230 : 0x4a403c);
                mb_box(&mb, v3(rx - s * 0.6f, g + hh, rz - s * 0.5f), v3(rx + s * 0.6f, g + hh + 0.6f, rz + s * 0.5f), 0x2c2624);
            }
            cbox(v3(g_ic.x + cx + x - w - 1, h - 2, g_ic.z + cz + z + 2), v3(g_ic.x + cx + x + w + 1, h + 2, g_ic.z + cz + z + 8));
            break;
        }
    }
    if (plat_getenv("BRW_SITES"))
        for (int i = 0; i < g_w->nlava; i += 8)
            LOG("lava %d at %.0f %.1f %.0f w %.1f", i, g_w->lava_pts[i].x, g_w->lava_pts[i].y, g_w->lava_pts[i].z, g_w->lava_w[i]);
    Model *m = mb_finish(&mb, "lava");
    Vec3 o = v3(g_ic.x + cx, 0, g_ic.z + cz);
    if (m) add_inst(m, m4_translate(o), v3_add(o, v3(0, level, 200)), 420.0f);
}

/* round 47: stepping stones of dark rock in a straight line from the crater's south rim out into the lava lake, to a platform in
 * the middle where the flamethrower waits (WSPOT_FLAME). Broad stones (8.8 across - easy to land on, round 47b; before: a spiral of
 * small ones), each at most ~1.7 lower than the one before with a short gap: you jump down from stone to stone - and back up the
 * same way (a hop reaches ~2.5). */
static void lava_platforms(void) {
    if (g_w->lava_r <= 0) return;
    f32 cx = VOL_X * KS, cz = VOL_Z * KS, level = g_w->lava_y;
    f32 rim = isl_h(cx, cz - (g_w->lava_r + 14.0f)); /* (the flat rim south of the crater) */
    f32 top0 = MIN(rim - 1.0f, level + 20.0f), last = MIN(level + 7.5f, top0);
    int n = 1 + (int)ceilf((top0 - last) / 1.7f); /* (stones incl. the last one; 2.1 up was just too much to hop) */
    if (n < 3) n = 3;
    last = MAX(last, top0 - 1.7f * (f32)(n - 1));
    const f32 H = 4.4f, HE = 5.0f; /* half sizes: the stones, the last one */
    f32 r0 = g_w->lava_r + 1.0f; /* (the first: south, just inside the wall; the last in the middle) */
    MeshBuilder mb;
    mb_begin(&mb, g_a, 80.0f);
    Vec3 o = v3(g_ic.x + cx, 0, g_ic.z + cz);
    for (int i = 0; i < n; i++) {
        int end = i == n - 1;
        f32 t = (f32)i / (f32)(n - 1), y = top0 + (last - top0) * t, h = end ? HE : H;
        f32 x = 0, z = -r0 * (1.0f - t);
        u32 col = end ? 0x6a5a50 : 0x50443c;
        f32 yb = level - 6.0f; /* (down into the lake) */
        f32 z0 = i == 0 ? z - h - 12.0f : z - h; /* (the first one reaches back into the crater wall: no gap to fall down between
                                                  * it and the sloping inner side - round 47b) */
        tbox(&mb, t_rock, v3(x - h, yb, z0), v3(x + h, y, z + h), col, 6.0f);
        cbox(v3(o.x + x - h, yb, o.z + z0), v3(o.x + x + h, y, o.z + z + h));
        if (end) add_wspot(v3(o.x, y + 0.3f, o.z), WSPOT_FLAME);
        if (plat_getenv("BRW_SITES")) LOG("lava stone %d at %.1f %.1f %.1f", i, o.x + x, y, o.z + z);
    }
    Model *m = mb_finish(&mb, "lava stones");
    if (m) add_inst(m, m4_translate(o), v3_add(o, v3(0, level, 0)), r0 + 10.0f);
}
