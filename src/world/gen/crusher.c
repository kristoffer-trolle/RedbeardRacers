/* 21-12: the car crusher - where the small hideout by the harbour road stood (~(-1312, -316)). A concrete yard with a
 * steel press over a sunken plate: drive a car in, park it, press X (in the car or beside it) -> the warning, yes -> Redbeard at the
 * control box, the press comes down and the car is gone, gold for it (game/crusher.c). Here only the yard, the press's frame and
 * the scrap heap; the moving press head is the game's. Local coordinates: the entrance (the driveway) on -z, the press over the
 * origin, the control box on +x. Built like a site building (g_cxf = its matrix, g_by = its ground). */
static void crusher_yard(MeshBuilder *mb) {
    const f32 by = g_by;
    /* the yard: a low concrete slab, hazard stripes round the plate */
    tbox(mb, art_tex(ART_CONCRETE), v3(-12, by - 6, -13), v3(12, by + 0.12f, 13), 0xc8c4ba, 8.0f);
    cbox(v3(-12, by - 6, -13), v3(12, by + 0.12f, 13));
    mb_box(mb, v3(-4.6f, by + 0.12f, -6.2f), v3(4.6f, by + 0.2f, 6.2f), 0x5a5a5e); /* (the plate) */
    for (int i = 0; i < 9; i++) { /* yellow and black along its two long sides */
        f32 z = -6.2f + i * (12.4f / 9);
        u32 c = (i & 1) ? 0x1b1b1b : 0xF2CD37;
        mb_box(mb, v3(-5.4f, by + 0.12f, z), v3(-4.6f, by + 0.24f, z + 12.4f / 9), c);
        mb_box(mb, v3(4.6f, by + 0.12f, z), v3(5.4f, by + 0.24f, z + 12.4f / 9), c);
    }
    /* the press's frame: four steel legs, two beams over, the hydraulic cylinder in the middle */
    const f32 H = 14.0f;
    for (int k = 0; k < 4; k++) {
        f32 x = (k & 1) ? 6.0f : -6.0f, z = (k & 2) ? 5.0f : -5.0f;
        mb_box(mb, v3(x - 0.6f, by, z - 0.6f), v3(x + 0.6f, by + H, z + 0.6f), 0x3a6ea5);
        cbox(v3(x - 0.6f, by, z - 0.6f), v3(x + 0.6f, by + H, z + 0.6f));
    }
    mb_box(mb, v3(-6.6f, by + H, -5.6f), v3(6.6f, by + H + 1.2f, -4.4f), 0x2c5a8a);
    mb_box(mb, v3(-6.6f, by + H, 4.4f), v3(6.6f, by + H + 1.2f, 5.6f), 0x2c5a8a);
    mb_box(mb, v3(-1.0f, by + H, -5.6f), v3(1.0f, by + H + 1.4f, 5.6f), 0x2c5a8a);
    mb_box(mb, v3(-0.9f, by + H + 1.4f, -0.9f), v3(0.9f, by + H + 3.2f, 0.9f), 0x7a7a80); /* (the cylinder's top) */
    /* the control box (Redbeard stands at it while it crushes): a grey cabinet, a big red button */
    mb_box(mb, v3(8.6f, by, -9.4f), v3(10.4f, by + 3.6f, -7.6f), 0x6e7478);
    mb_box(mb, v3(8.4f, by + 3.6f, -9.6f), v3(10.6f, by + 3.9f, -7.4f), 0x50565a);
    mb_box(mb, v3(8.3f, by + 2.4f, -8.9f), v3(8.6f, by + 3.0f, -8.1f), 0xd02020);
    cbox(v3(8.6f, by, -9.4f), v3(10.4f, by + 3.6f, -7.6f));
    /* the scrap heap behind: squashed cars (flat coloured slabs, askew) */
    static const u32 k_col[6] = {0xc4281c, 0x1e5aa8, 0xf2cd37, 0x4b974a, 0xe4e4e4, 0x1b1b1b};
    for (int i = 0; i < 7; i++) {
        f32 x = -7.0f + (i % 3) * 5.5f + (i & 1) * 0.8f, z = 9.0f + (i / 3) * 1.6f, y = by + 0.12f + (i / 3) * 1.3f;
        mb_box(mb, v3(x - 2.4f, y, z - 1.2f), v3(x + 2.4f, y + 1.2f, z + 1.2f), k_col[i % 6]);
    }
    cbox(v3(-10, by, 7.6f), v3(8, by + 4.2f, 12.6f));
    /* where the game finds it */
    g_w->crush_c = m4_point(g_cxf, v3(0, by + 0.2f, 0));
    g_w->crush_stand = m4_point(g_cxf, v3(7.4f, by + 0.2f, -5.4f)); /* (the box beside him, not between him and the camera) */
    Vec3 f = v3_sub(m4_point(g_cxf, v3(0, 0, 1)), m4_point(g_cxf, v3(0, 0, 0)));
    g_w->crush_yaw = atan2f(-f.z, f.x); /* (the way into the press: a car parked there faces this way) */
    if (plat_getenv("BRW_SITES")) LOG("car crusher at %.0f %.1f %.0f", g_w->crush_c.x, g_w->crush_c.y, g_w->crush_c.z);
}
