/* 18-12: the police station where a town house stood at ~(-1869, -131) - our own build in the classic brick
 * town style: a tall white tower (big blue windows, a black top storey), a low wing with a sloping glass roof on one side,
 * a carport with a railed roof deck and a red/white barrier on the other; a red radio mast, a radar and a blue dish on the
 * roof, POLITI signs. Set back from the road (worldgen moved the site 14 back and levelled the ground): a grey paved
 * forecourt in front with two parked police cars (World.pol_car, drive.c) and five officers (POST_COP: police on the beat
 * who stand here - peds.c, they step in when someone is attacked nearby). Front = -z (the road). */
static f32 g_pol_lx = 1e9f, g_pol_lz = 1e9f; /* the site (local), set by worldgen */

/* a window in a wall facing -z (sd -1) or +z (sd 1): a black frame, blue glass, black glazing bars (cols x rows panes) */
static void ps_window(MeshBuilder *mb, f32 x0, f32 x1, f32 y0, f32 y1, f32 z, int sd, int cols, int rows) {
    const u32 GL = 0x3f78b8, FR = 0x18181c;
    f32 o = sd * 0.08f;
    pbox(mb, ART_SURF_PLASTER, v3(x0 - 0.3f, y0 - 0.3f, sd < 0 ? z - 0.12f : z), v3(x1 + 0.3f, y1 + 0.3f, sd < 0 ? z : z + 0.12f), FR);
    Vec3 a = v3(x0, y0, z + o * 2.0f), b = v3(x0, y1, z + o * 2.0f), c = v3(x1, y1, z + o * 2.0f), d = v3(x1, y0, z + o * 2.0f);
    (void)a, (void)b, (void)c, (void)d, (void)GL, (void)o;
    wall_pic(mb, ART_GLASS, x0, x1, y0, y1, z + sd * 0.16f, sd, 0xffffff, 1.0f);
    mb_box(mb, v3(x0 - 0.6f, y0 - 0.75f, sd < 0 ? z - 0.7f : z), v3(x1 + 0.6f, y0 - 0.3f, sd < 0 ? z : z + 0.7f), 0x8C8E8C);
    f32 zb0 = sd < 0 ? z - 0.3f : z + 0.12f, zb1 = sd < 0 ? z - 0.12f : z + 0.3f;
    for (int i = 1; i < cols; i++) {
        f32 x = x0 + (x1 - x0) * i / cols;
        pbox(mb, ART_SURF_PLASTER, v3(x - 0.14f, y0, zb0), v3(x + 0.14f, y1, zb1), FR);
    }
    for (int j = 1; j < rows; j++) {
        f32 y = y0 + (y1 - y0) * j / rows;
        pbox(mb, ART_SURF_PLASTER, v3(x0, y - 0.14f, zb0), v3(x1, y + 0.14f, zb1), FR);
    }
}

static void police_station(MeshBuilder *mb) {
    const f32 by = g_by;
    const u32 WH = 0xE8E6DC, BK = 0x18181c, RED = 0xA8261C, BLUE = 0x24508C;
    const f32 TX = 7.0f, TZ0 = -1.0f, TZ1 = 15.0f, TH = 30.0f; /* the tower: x +-7, three storeys */
    { /* the paved square: grey stone tiles over the levelled ground (not on the road) */
        mb_texture(mb, t_cobble);
        const f32 C = 3.0f;
        for (f32 z = -45.0f; z < 21.0f - 0.01f; z += C)
            for (f32 x = -30.0f; x < 30.0f - 0.01f; x += C) {
                Vec3 wc = m4_point(g_cxf, v3(x + C * 0.5f, 0, z + C * 0.5f));
                if (near_road_w(wc)) continue;
                f32 h[4] = {site_ground(x, z), site_ground(x, z + C), site_ground(x + C, z + C), site_ground(x + C, z)};
                for (int k = 0; k < 4; k++) h[k] += 0.14f;
                u32 col = (((int)((x + 30) / C) + (int)((z + 30) / C)) & 1) ? 0xb4b4b0 : 0xa6a6a2;
                mb_quad_uv(mb, v3(x, h[0], z), v3(x, h[1], z + C), v3(x + C, h[2], z + C), v3(x + C, h[3], z), 0, 0, 1, 1, col, 1.0f);
            }
        mb_texture(mb, 0);
    }
    /* the tower */
    solid(mb, v3(0, 0, 0), 0, v3(-TX, by, TZ0), v3(TX, by + TH, TZ1), WH, 8.0f);
    for (int sd = -1; sd <= 1; sd += 2) /* rounded white edges up the front corners */
        pbox(mb, ART_SURF_PLASTER, v3(sd < 0 ? -TX - 0.6f : TX - 0.6f, by, TZ0 - 0.6f), v3(sd < 0 ? -TX + 0.6f : TX + 0.6f, by + TH + 0.6f, TZ0 + 0.8f), WH);
    for (int k = 0; k < 2; k++) pbox(mb, ART_SURF_PLASTER, v3(-TX, by + 9.0f + k * 10.5f, TZ0 - 0.45f), v3(TX, by + 10.0f + k * 10.5f, TZ0), WH); /* white bands */
    /* the ground floor: a glass door between two windows */
    ps_window(mb, -6.0f, -2.8f, by + 1.2f, by + 8.0f, TZ0, -1, 2, 3);
    ps_window(mb, 2.8f, 6.0f, by + 1.2f, by + 8.0f, TZ0, -1, 2, 3);
    ps_window(mb, -2.0f, 2.0f, by + 0.15f, by + 7.2f, TZ0, -1, 2, 1);
    pbox(mb, ART_SURF_PLASTER, v3(-0.9f, by + 3.2f, TZ0 - 0.45f), v3(-0.3f, by + 3.6f, TZ0 - 0.3f), 0xC8C8C8); /* (handles) */
    pbox(mb, ART_SURF_PLASTER, v3(0.3f, by + 3.2f, TZ0 - 0.45f), v3(0.9f, by + 3.6f, TZ0 - 0.3f), 0xC8C8C8);
    { /* a small POLITI sign over the door */
        pbox(mb, ART_SURF_PLASTER, v3(-3.6f, by + 7.6f, TZ0 - 0.4f), v3(3.6f, by + 8.9f, TZ0), BLUE);
        sign_letters(mb, "POLICE", 0.0f, by + 7.65f, TZ0 - 0.4f, 0.22f, WH);
    }
    ps_window(mb, -6.0f, 6.0f, by + 10.6f, by + 19.0f, TZ0, -1, 2, 1); /* the first floor: one tall window */
    pbox(mb, ART_SURF_PLASTER, v3(-TX + 0.4f, by + 20.6f, TZ0 - 0.25f), v3(TX - 0.4f, by + TH - 0.4f, TZ0), BK); /* the black top storey */
    ps_window(mb, -6.0f, 6.0f, by + 25.0f, by + 29.0f, TZ0 - 0.25f, -1, 2, 2);
    /* the back: windows too */
    ps_window(mb, -5.5f, 5.5f, by + 2.0f, by + 8.0f, TZ1, 1, 3, 2);
    ps_window(mb, -5.5f, 5.5f, by + 11.0f, by + 18.5f, TZ1, 1, 3, 2);
    ps_window(mb, -5.5f, 5.5f, by + 22.0f, by + 28.5f, TZ1, 1, 3, 2);
    /* the roof: a black studded edge, the radar, the radio mast, the dish, the loudspeaker and a camera */
    pbox(mb, ART_SURF_PLASTER, v3(-TX, by + TH, TZ0), v3(TX, by + TH + 0.6f, TZ1), BK);
    for (int i = 0; i < 7; i++) pbox(mb, ART_SURF_PLASTER, v3(-TX + 0.6f + i * 2.0f, by + TH + 0.6f, TZ0 + 0.4f), v3(-TX + 1.4f + i * 2.0f, by + TH + 1.0f, TZ0 + 1.2f), BK);
    pbox(mb, ART_SURF_PLASTER, v3(-0.35f, by + TH + 0.6f, 6.6f), v3(0.35f, by + TH + 3.6f, 7.3f), 0xC8C8C8);
    pbox(mb, ART_SURF_PLASTER, v3(-3.6f, by + TH + 3.6f, 6.6f), v3(3.6f, by + TH + 5.4f, 7.2f), WH);
    for (int i = 0; i < 9; i++) pbox(mb, ART_SURF_PLASTER, v3(-3.4f + i * 0.85f, by + TH + 3.7f, 6.5f), v3(-3.2f + i * 0.85f, by + TH + 5.3f, 6.6f), 0xA0A0A0);
    pbox(mb, ART_SURF_PLASTER, v3(-TX + 0.6f, by + TH + 0.6f, 0.2f), v3(-TX + 1.1f, by + TH + 15.0f, 0.7f), RED);
    pbox(mb, ART_SURF_PLASTER, v3(-TX + 0.45f, by + TH + 15.0f, 0.05f), v3(-TX + 1.25f, by + TH + 15.8f, 0.85f), RED);
    pbox(mb, ART_SURF_PLASTER, v3(-TX - 1.0f, by + 23.0f, 3.0f), v3(-TX - 0.5f, by + 26.4f, 6.4f), 0x3E7FA0); /* the blue dish */
    pbox(mb, ART_SURF_PLASTER, v3(-TX - 0.5f, by + 24.4f, 4.4f), v3(-TX, by + 25.0f, 5.0f), 0xC8C8C8);
    pbox(mb, ART_SURF_PLASTER, v3(TX, by + 26.0f, 3.0f), v3(TX + 1.8f, by + 27.2f, 4.4f), 0xC8C8C8); /* the loudspeaker */
    pbox(mb, ART_SURF_PLASTER, v3(TX + 1.8f, by + 25.7f, 2.8f), v3(TX + 2.3f, by + 27.5f, 4.6f), 0xD8D8D8);
    pbox(mb, ART_SURF_PLASTER, v3(TX, by + 23.2f, 3.0f), v3(TX + 2.4f, by + 24.6f, 4.6f), BK); /* the camera */
    pbox(mb, ART_SURF_PLASTER, v3(TX + 0.2f, by + 23.5f, 2.9f), v3(TX + 0.9f, by + 24.3f, 3.0f), 0xE8E8E8);
    { /* the big POLITI on the roof's front */
        pbox(mb, ART_SURF_PLASTER, v3(-6.2f, by + TH + 0.6f, TZ0 - 0.4f), v3(6.2f, by + TH + 3.6f, TZ0 + 0.1f), BLUE);
        sign_letters(mb, "POLICE", 0.0f, by + TH + 1.0f, TZ0 - 0.4f, 0.45f, WH);
    }
    /* the wing (left seen from the road, +x): big windows, a sloping glass roof */
    const f32 WX0 = TX, WX1 = 20.0f, WZ0 = 1.0f, WH1 = 12.0f, WH2 = 17.0f, WZS = 8.0f;
    solid(mb, v3(0, 0, 0), 0, v3(WX0, by, WZ0), v3(WX1, by + WH1, TZ1), WH, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(WX0, by + WH1, WZS), v3(WX1, by + WH2, TZ1), WH, 8.0f);
    cbox(v3(WX0, by + WH1, WZ0), v3(WX1, by + WH2, WZS));
    ps_window(mb, WX0 + 1.4f, WX1 - 1.4f, by + 1.2f, by + 10.8f, WZ0, -1, 2, 3);
    pbox(mb, ART_SURF_PLASTER, v3(WX1 - 0.6f, by, WZ0 - 0.6f), v3(WX1 + 0.6f, by + WH2 + 0.4f, WZ0 + 0.8f), WH);
    {
        Vec3 a = v3(WX0 + 0.5f, by + WH1, WZ0 + 0.3f), b = v3(WX0 + 0.5f, by + WH2, WZS), c = v3(WX1 - 0.5f, by + WH2, WZS), d = v3(WX1 - 0.5f, by + WH1, WZ0 + 0.3f);
        mb_quad(mb, v3_add(a, v3(0, 0.05f, 0)), v3_add(b, v3(0, 0.05f, 0)), v3_add(c, v3(0, 0.05f, 0)), v3_add(d, v3(0, 0.05f, 0)), BK, 1.0f);
        mb_quad(mb, v3_add(a, v3(0.3f, 0.15f, 0.2f)), v3_add(b, v3(0.3f, 0.15f, -0.2f)), v3_add(c, v3(-0.3f, 0.15f, -0.2f)), v3_add(d, v3(-0.3f, 0.15f, 0.2f)), 0x4f88c8, 1.0f);
        for (int i = 1; i < 2; i++) { /* a glazing bar up the middle and one across */
            f32 x = WX0 + (WX1 - WX0) * i / 2;
            Vec3 p0 = v3(x, by + WH1 + 0.2f, WZ0 + 0.3f), p1 = v3(x, by + WH2 + 0.2f, WZS);
            mb_quad(mb, v3_add(p0, v3(-0.15f, 0, 0)), v3_add(p1, v3(-0.15f, 0, 0)), v3_add(p1, v3(0.15f, 0, 0)), v3_add(p0, v3(0.15f, 0, 0)), BK, 1.0f);
        }
        f32 ym = by + (WH1 + WH2) * 0.5f + 0.2f, zm = (WZ0 + 0.3f + WZS) * 0.5f;
        pbox(mb, ART_SURF_PLASTER, v3(WX0 + 0.5f, ym - 0.12f, zm - 0.15f), v3(WX1 - 0.5f, ym + 0.12f, zm + 0.15f), BK);
        for (int sd = 0; sd < 2; sd++) { /* the white ends of the slope (both faces) */
            f32 x = sd ? WX1 : WX0;
            Vec3 p = v3(x, by + WH1, WZ0), q = v3(x, by + WH2 + 0.3f, WZS), r = v3(x, by + WH1, WZS);
            mb_quad(mb, p, q, r, r, WH, 0.9f);
            mb_quad(mb, r, r, q, p, WH, 0.9f);
        }
    }
    /* the carport (right seen from the road, -x): pillars, a roof deck with a black railing, the barrier */
    const f32 CX0 = -21.0f, CX1 = -TX, CY = 11.0f;
    solid(mb, v3(0, 0, 0), 0, v3(CX0, by, 1.0f), v3(CX0 + 1.6f, by + CY, 3.0f), WH, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(CX0, by, 13.0f), v3(CX0 + 1.6f, by + CY, TZ1), WH, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(CX0, by, TZ1 - 1.0f), v3(CX1, by + CY, TZ1), WH, 8.0f);
    solid(mb, v3(0, 0, 0), 0, v3(CX0, by + CY, 1.0f), v3(CX1, by + CY + 1.2f, TZ1), WH, 4.0f);
    for (int i = 0; i < 6; i++) { /* the railing: posts and two black rails round the deck's open sides */
        f32 x = CX0 + 0.6f + i * (CX1 - CX0 - 1.2f) / 5;
        pbox(mb, ART_SURF_PLASTER, v3(x - 0.2f, by + CY + 1.2f, 1.3f), v3(x + 0.2f, by + CY + 3.4f, 1.7f), BK);
    }
    for (int r = 0; r < 2; r++) {
        f32 y = by + CY + 2.0f + r * 1.2f;
        pbox(mb, ART_SURF_PLASTER, v3(CX0 + 0.4f, y, 1.25f), v3(CX1 - 0.4f, y + 0.3f, 1.75f), BK);
        pbox(mb, ART_SURF_PLASTER, v3(CX0 + 0.4f, y, 1.25f), v3(CX0 + 0.9f, y + 0.3f, TZ1 - 0.5f), BK);
    }
    for (int sd = 0; sd < 2; sd++) /* blue lamps on the deck's corners */
        pbox(mb, ART_SURF_PLASTER, v3(sd ? CX1 - 1.3f : CX0 + 0.3f, by + CY + 1.2f, 2.0f), v3(sd ? CX1 - 0.3f : CX0 + 1.3f, by + CY + 2.2f, 3.0f), 0x2050ff);
    pbox(mb, ART_SURF_PLASTER, v3(CX1 - 0.5f, by + 9.0f, 0.2f), v3(CX1 + 0.1f, by + 11.0f, 1.0f), 0xD9A52B); /* the yellow alarm box */
    { /* the barrier across the carport's mouth: red and white stripes on a grey post */
        solid(mb, v3(0, 0, 0), 0, v3(CX0 + 1.8f, by, -0.4f), v3(CX0 + 3.4f, by + 3.2f, 1.2f), 0x7a7a7e, 4.0f);
        const f32 bx0 = CX0 + 3.4f, bx1 = CX1 - 1.0f;
        for (int k = 0; k < 8; k++) {
            f32 x0 = bx0 + (bx1 - bx0) * k / 8, x1 = bx0 + (bx1 - bx0) * (k + 1) / 8;
            pbox(mb, ART_SURF_PLASTER, v3(x0, by + 2.3f, 0.1f), v3(x1, by + 3.0f, 0.7f), (k & 1) ? WH : RED);
        }
        cbox(v3(bx0, by + 2.3f, 0.1f), v3(bx1, by + 3.0f, 0.7f));
    }
    /* the forecourt: two police cars (parked by the game, drive.c) in white bays, the officers in front */
    const f32 PZ = -13.0f;
    for (int k = 0; k < 3; k++) {
        f32 x = 6.0f + k * 7.0f;
        pbox(mb, ART_SURF_PLASTER, v3(x - 0.15f, by + 0.17f, PZ - 5.5f), v3(x + 0.15f, by + 0.19f, PZ + 5.5f), WH);
    }
    for (int k = 0; k < 2 && g_cxf; k++) {
        Vec3 lp = v3(9.5f + k * 7.0f, by + 0.15f, PZ);
        g_w->pol_car[k] = m4_point(g_cxf, lp);
        Vec3 f = v3(g_cxf->m[8], 0, g_cxf->m[10]); /* (local +z: nose to the station) */
        g_w->pol_car_yaw[k] = atan2f(-f.z, f.x);
    }
    g_w->npol_car = g_cxf ? 2 : 0;
    int grp = shop_group();
    static const f32 cp[5][2] = {{-3.0f, -5.0f}, {3.5f, -6.5f}, {-12.0f, -5.0f}, {-16.0f, -9.0f}, {13.0f, -21.0f}};
    for (int k = 0; k < 5; k++) add_post(v3(cp[k][0], site_ground(cp[k][0], cp[k][1]) + 0.2f, cp[k][1]), 0, -1, POST_COP, grp, 1);
    { /* (18-12) a free pistol beside the station, on a little white stand with a blue top: back every 5 minutes */
        const f32 px = -25.5f, pz = -4.0f, ph = 1.1f;
        pbox(mb, ART_SURF_PLASTER, v3(px - 0.9f, by, pz - 0.9f), v3(px + 0.9f, by + ph - 0.15f, pz + 0.9f), WH);
        pbox(mb, ART_SURF_PLASTER, v3(px - 1.1f, by + ph - 0.15f, pz - 1.1f), v3(px + 1.1f, by + ph, pz + 1.1f), BLUE);
        cbox(v3(px - 0.9f, by, pz - 0.9f), v3(px + 0.9f, by + ph, pz + 0.9f));
        if (g_cxf) add_wspot(m4_point(g_cxf, v3(px, by + ph, pz)), WSPOT_PISTOL5);
    }
    if (g_cxf) g_pol_cage = m4_point(g_cxf, v3(-37.0f, by, 4.0f)), g_has_pol_cage = 1; /* (18-12: the prison cage - right of it seen from the road, on the grass; buildings.c place_cages) */
    g_w->pol_c = g_cxf ? m4_point(g_cxf, v3(0, by, -6.0f)) : v3(0, by, 0);
    if (plat_getenv("BRW_SITES")) LOG("police station at %.0f %.1f %.0f, cars %.0f %.0f / %.0f %.0f", g_w->pol_c.x, by, g_w->pol_c.z,
                                      g_w->pol_car[0].x, g_w->pol_car[0].z, g_w->pol_car[1].x, g_w->pol_car[1].z);
}
