/* 19-12: RØDSKÆG BØRNEHAVE - the town house at ~(-1920, 185) made into Redbeard's kindergarten: a low, bright LEGO-coloured
 * house (red, blue and yellow walls, a stepped red roof, the name over the front). The whole front is one big glass wall that can't be
 * broken (it is not a breakable window: a plain wall to everything - shots, cars, Redbeard), so his children are safe - you can only look
 * in. No door to get in by. Inside: a green carpet, big Duplo blocks, a little slide, a toy pirate ship, little tables. The children
 * (Redbeard's body, legs and hat, a baby face, 40 % tall) and their pedagogue are game/kindergarten.c; the glass itself is drawn there too
 * (see-through, late in the picture). */
static f32 g_kg_lx = 1e9f, g_kg_lz = 1e9f; /* the site (local), set by worldgen */

static void kg_duplo(MeshBuilder *mb, f32 x, f32 y, f32 z, f32 w, f32 d, u32 c) { /* a big Duplo brick with its studs */
    pbox(mb, ART_SURF_PLASTER, v3(x - w, y, z - d), v3(x + w, y + 1.2f, z + d), c);
    for (f32 sx = -w * 0.5f; sx <= w * 0.5f + 0.01f; sx += w)
        for (f32 sz = -d * 0.5f; sz <= d * 0.5f + 0.01f; sz += d)
            pbox(mb, ART_SURF_PLASTER, v3(x + sx - 0.3f, y + 1.2f, z + sz - 0.3f), v3(x + sx + 0.3f, y + 1.5f, z + sz + 0.3f), c);
}

static void kindergarten(MeshBuilder *mb) {
    const f32 X = 16, Z = 10, H = 9, T = 0.8f, G0 = 0.25f, G1 = 7.0f;
    const u32 RED = 0xA8261C, BLUE = 0x24508C, YEL = 0xD9A52B, GRN = 0x2C6238, WHITE = 0xE8E6DC;
    f32 by = g_by;
    /* the walls (the front: only a low white band and the band over the glass; the glass is one plain collision wall) */
    solid(mb, v3(0, 0, 0), t_stone, v3(-X, by, Z - T), v3(X, by + H, Z), YEL, 6.0f);
    solid(mb, v3(0, 0, 0), t_stone, v3(-X, by, -Z), v3(-X + T, by + H, Z), RED, 6.0f);
    solid(mb, v3(0, 0, 0), t_stone, v3(X - T, by, -Z), v3(X, by + H, Z), BLUE, 6.0f);
    pbox(mb, ART_SURF_PLASTER, v3(-X, by, -Z), v3(X, by + G0, -Z + T), WHITE);
    pbox(mb, ART_SURF_PLASTER, v3(-X, by + G1, -Z), v3(X, by + H, -Z + T), YEL);
    cbox(v3(-X, by, -Z), v3(X, by + H, -Z + T)); /* (the glass: nothing gets through) */
    for (int k = 0; k <= 6; k++) { /* white window bars */
        f32 x = -X + T * 0.5f + (2.0f * X - T) * (f32)k / 6.0f;
        pbox(mb, ART_SURF_PLASTER, v3(x - 0.2f, by + G0, -Z + 0.1f), v3(x + 0.2f, by + G1, -Z + T - 0.1f), WHITE);
    }
    /* the roof: a flat white ceiling slab, then red steps up to a ridge along x, studs along the top */
    pbox(mb, ART_SURF_PLASTER, v3(-X - 0.5f, by + H, -Z - 0.5f), v3(X + 0.5f, by + H + 0.6f, Z + 0.5f), WHITE);
    cbox(v3(-X - 0.5f, by + H, -Z - 0.5f), v3(X + 0.5f, by + H + 0.6f, Z + 0.5f));
    for (int k = 0; k < 5; k++) {
        f32 d = Z + 0.5f - (f32)k * 2.2f, y = by + H + 0.6f + (f32)k * 1.1f;
        tbox(mb, t_stone, v3(-X - 0.5f, y, -d), v3(X + 0.5f, y + 1.1f, d), k & 1 ? 0xA01408 : RED, 6.0f);
    }
    for (int k = 0; k < 8; k++) pbox(mb, ART_SURF_PLASTER, v3(-X + 2.0f + k * 4.0f - 0.6f, by + H + 6.1f, -0.6f), v3(-X + 2.0f + k * 4.0f + 0.6f, by + H + 6.6f, 0.6f), RED);
    cbox(v3(-X - 0.5f, by + H + 0.6f, -Z), v3(X + 0.5f, by + H + 6.1f, Z));
    /* the name over the glass: a white board, red letters ('#' = Ø, '&' = Æ) */
    pbox(mb, ART_SURF_PLASTER, v3(-15.2f, by + G1 + 0.2f, -Z - 0.3f), v3(15.2f, by + H - 0.1f, -Z), WHITE);
    sign_letters(mb, "REDBEARD NURSERY", 0.0f, by + G1 + 0.3f, -Z - 0.3f, 0.33f, RED);
    /* a painted door on the blue side (shut: there is no way in) */
    pbox(mb, ART_SURF_PLASTER, v3(X, by + 0.1f, 2.0f), v3(X + 0.15f, by + 5.5f, 5.0f), GRN);
    pbox(mb, ART_SURF_PLASTER, v3(X + 0.15f, by + 2.6f, 2.4f), v3(X + 0.3f, by + 2.9f, 2.8f), YEL);
    /* inside: the green carpet, Duplo blocks, a slide, a toy pirate ship, little tables and chairs */
    art_box(mb, ART_RUBBER, v3(-X + T, by, -Z + T), v3(X - T, by + 0.2f, Z - T), 0x7ac05a, 6.0f); /* (over the plinth's top at +0.12; 19-12: a soft mat) */
    pbox(mb, ART_SURF_PLASTER, v3(-6.0f, by + 0.2f, -2.0f), v3(6.0f, by + 0.26f, 4.0f), 0x4a8ad8); /* (a blue play mat) */
    kg_duplo(mb, -12.0f, by + 0.12f, 7.0f, 1.6f, 0.8f, RED);
    kg_duplo(mb, -12.0f, by + 1.62f, 7.0f, 1.6f, 0.8f, YEL);
    kg_duplo(mb, -9.0f, by + 0.12f, 7.5f, 1.6f, 0.8f, BLUE);
    kg_duplo(mb, -10.5f, by + 1.62f, 7.4f, 1.6f, 0.8f, GRN);
    kg_duplo(mb, 4.0f, by + 0.12f, 8.0f, 1.6f, 0.8f, YEL);
    cbox(v3(-13.8f, by, 6.0f), v3(-7.2f, by + 3.2f, 8.5f));
    { /* the slide: a ladder tower and a yellow chute down towards the glass */
        const f32 sx = 11.0f, sz = 6.5f;
        pbox(mb, ART_SURF_PLASTER, v3(sx - 1.2f, by, sz - 1.2f), v3(sx + 1.2f, by + 3.0f, sz + 1.2f), RED);
        pbox(mb, ART_SURF_PLASTER, v3(sx - 1.3f, by + 3.0f, sz - 1.3f), v3(sx + 1.3f, by + 3.4f, sz + 1.3f), BLUE);
        Vec3 q[4] = {v3(sx - 0.9f, by + 3.0f, sz - 1.2f), v3(sx + 0.9f, by + 3.0f, sz - 1.2f), v3(sx + 0.9f, by + 0.15f, sz - 5.5f), v3(sx - 0.9f, by + 0.15f, sz - 5.5f)};
        mb_quad(mb, q[3], q[2], q[1], q[0], YEL, 1.0f);
        mb_quad(mb, q[0], q[1], q[2], q[3], YEL, 0.7f);
        cbox(v3(sx - 1.3f, by, sz - 1.3f), v3(sx + 1.3f, by + 3.4f, sz + 1.3f));
    }
    { /* a toy pirate ship (brown hull, white sail with a red stripe) */
        const f32 px = 0.0f, pz = 7.2f;
        pbox(mb, ART_SURF_PLASTER, v3(px - 3.0f, by + 0.12f, pz - 1.0f), v3(px + 3.0f, by + 1.3f, pz + 1.0f), 0x6a3a18);
        pbox(mb, ART_SURF_PLASTER, v3(px + 2.0f, by + 1.3f, pz - 0.8f), v3(px + 3.2f, by + 1.9f, pz + 0.8f), 0x6a3a18);
        pbox(mb, ART_SURF_PLASTER, v3(px - 0.12f, by + 1.3f, pz - 0.12f), v3(px + 0.12f, by + 5.2f, pz + 0.12f), 0x4a2a10);
        pbox(mb, ART_SURF_PLASTER, v3(px - 1.6f, by + 2.4f, pz - 0.05f), v3(px + 1.6f, by + 4.8f, pz + 0.05f), WHITE);
        pbox(mb, ART_SURF_PLASTER, v3(px - 1.6f, by + 3.4f, pz - 0.08f), v3(px + 1.6f, by + 3.8f, pz + 0.08f), RED);
        pbox(mb, ART_SURF_PLASTER, v3(px - 0.05f, by + 5.2f, pz - 0.05f), v3(px + 0.9f, by + 5.7f, pz + 0.05f), 0x141414); /* (the black flag) */
        cbox(v3(px - 3.0f, by, pz - 1.0f), v3(px + 3.2f, by + 1.9f, pz + 1.0f));
    }
    for (int t = 0; t < 2; t++) { /* two little tables with chairs (low enough for 40 % children) */
        f32 tx = t ? 7.0f : -7.0f, tz = -3.0f;
        pbox(mb, ART_SURF_PLASTER, v3(tx - 1.6f, by + 1.0f, tz - 1.0f), v3(tx + 1.6f, by + 1.2f, tz + 1.0f), t ? BLUE : RED);
        for (int l = 0; l < 4; l++) pbox(mb, ART_SURF_PLASTER, v3(tx + ((l & 1) ? 1.3f : -1.5f), by, tz + ((l & 2) ? 0.7f : -0.9f)), v3(tx + ((l & 1) ? 1.5f : -1.3f), by + 1.0f, tz + ((l & 2) ? 0.9f : -0.7f)), WHITE);
        for (int c = -1; c <= 1; c += 2) pbox(mb, ART_SURF_PLASTER, v3(tx + c * 2.3f - 0.45f, by, tz - 0.45f), v3(tx + c * 2.3f + 0.45f, by + 0.6f, tz + 0.45f), YEL);
    }
    for (int k = -1; k <= 1; k += 2) /* the children's drawings on the back wall (19-12: a picture, tools/art/kids_drawings.png) */
        art_decal(mb, ART_KIDS, v3(k * 8.0f, by + 5.2f, Z - T - 0.06f), v3(-1, 0, 0), 5.6f, 5.6f);
    g_w->kg_on = 1;
    g_w->kg_c = m4_point(g_cxf, v3(0, by, 0));
    Vec3 ox = m4_point(g_cxf, v3(1, by, 0)), oz = m4_point(g_cxf, v3(0, by, 1));
    g_w->kg_ax = v3_sub(ox, g_w->kg_c), g_w->kg_az = v3_sub(oz, g_w->kg_c);
    g_w->kg_glass[0] = m4_point(g_cxf, v3(-X + T, by + G0, -Z + 0.4f));
    g_w->kg_glass[1] = m4_point(g_cxf, v3(X - T, by + G0, -Z + 0.4f));
    g_w->kg_glass[2] = m4_point(g_cxf, v3(X - T, by + G1, -Z + 0.4f));
    g_w->kg_glass[3] = m4_point(g_cxf, v3(-X + T, by + G1, -Z + 0.4f));
    if (plat_getenv("BRW_SITES")) LOG("kindergarten: floor %.1f %.1f %.1f, front towards %.2f %.2f", g_w->kg_c.x, g_w->kg_c.y, g_w->kg_c.z, -g_w->kg_az.x, -g_w->kg_az.z);
}
