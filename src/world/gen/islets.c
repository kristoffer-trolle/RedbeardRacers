/* Part of worldgen.c - included there, one translation unit (it shares the generator's state and helpers).
 * The islets out in the sea: the knights' island (castle, houses, pines, Basil's black tower) and the desert island
 * (pyramid with a treasure chamber). */

/* The knights' little island, out in the sea east of the big one at the end of the bridge (where the highway
 * from LEGO City used to come in): a round grassy plateau with a sandy shore, the king's castle with low walls
 * (you can nearly look over them), two half-timbered houses in front of the gate and LEGO pine trees. */
static Vec3 g_mini_c; /* world centre */

/* a small round island out in the sea: a flat top (grass, or sand) at MINI_Y, a sandy shore down into the water */
static void islet_ground(MeshBuilder *mb, Vec3 M, int sand, f32 Y) {
    const int N = 32;
    const f32 R = MINI_R, R2 = MINI_R + 22.0f;
    for (int k = 0; k < N; k++) {
        f32 a0 = 6.2831853f * k / N, a1 = 6.2831853f * (k + 1) / N;
        f32 c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        f32 w0 = 1.0f + 0.06f * sinf(a0 * 5.0f), w1 = 1.0f + 0.06f * sinf(a1 * 5.0f); /* a not quite round shore */
        Vec3 t0 = v3(c0 * R * w0, Y, s0 * R * w0), t1 = v3(c1 * R * w1, Y, s1 * R * w1);
        Vec3 b0 = v3(c0 * R2 * w0, -5.0f, s0 * R2 * w0), b1 = v3(c1 * R2 * w1, -5.0f, s1 * R2 * w1);
        {
            Vec3 q[4] = {v3(0, Y, 0), t1, t0, t0};
            f32 uv[8] = {0, 0, t1.x / 16, t1.z / 16, t0.x / 16, t0.z / 16, t0.x / 16, t0.z / 16};
            u32 g = sand ? 0xf0e0b0 : 0x8ab05a;
            u32 cc[4] = {g, g, g, g};
            mb_texture(mb, sand ? t_sand : t_grass);
            mb_quad4(mb, q, uv, cc);
            ctri(v3_add(M, q[0]), v3_add(M, q[1]), v3_add(M, q[2]), S_GRASS);
        }
        {
            Vec3 q[4] = {t0, t1, b1, b0};
            f32 uv[8] = {t0.x / 16, t0.z / 16, t1.x / 16, t1.z / 16, b1.x / 16, b1.z / 16, b0.x / 16, b0.z / 16};
            u32 cc[4] = {0xd8cca0, 0xd8cca0, 0x9a9070, 0x9a9070};
            mb_texture(mb, t_sand);
            mb_quad4(mb, q, uv, cc);
            cquad(v3_add(M, t0), v3_add(M, t1), v3_add(M, b1), v3_add(M, b0), S_GRASS);
        }
    }
}

/* Basil the Bat Lord's black tower (world position P on the ground): a tall black trunk, a ladder up its side,
 * a big platform at the top with a parapet; Basil, the witch and the black knight wait up there (they only get
 * angry when Redbeard is up there too), with a treasure chest and a power-up */
#define HIGH_FLOOR_BT 94.0f
static void black_tower(Vec3 P) {
    const f32 H = HIGH_FLOOR_BT - P.y - 1.2f, R = 7.0f, PR = 20.0f; /* (round 69: as high as Robin Hood's tree - rope bridges) */
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, H + 20.0f)) return;
    u32 tw = texcache_get("gamedata/racec2r0/ktbrick.brt");
    for (int k = 0; k < 8; k++) { /* the trunk: black stone, a dark red band now and then */
        f32 y0 = k * (H / 8), y1 = y0 + H / 8;
        octa(&mb, R + ((k & 1) ? 0.0f : 0.35f), y0, y1, (k % 3 == 2) ? 0x5a1010 : 0x1b1b1b, 0);
    }
    (void)tw;
    cbox(v3(P.x - R, P.y, P.z - R), v3(P.x + R, P.y + H, P.z + R));
    octa(&mb, PR, H, H + 1.2f, 0x2a2a30, 0); /* the platform */
    for (int k = 0; k < 16; k++) { /* parapet with battlements, a gap where the ladder comes up (-z) */
        f32 a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16, am = (a0 + a1) * 0.5f;
        if (fabsf(remainderf(am - 4.712389f, 6.2831853f)) < 0.25f) continue;
        if (bridge_gap(BA_BASIL, P.x + cosf(am) * (PR - 0.8f), P.z + sinf(am) * (PR - 0.8f))) continue; /* (a rope bridge comes in) */
        Vec3 p0 = v3(cosf(a0) * (PR - 0.8f), H + 1.2f, sinf(a0) * (PR - 0.8f)), p1 = v3(cosf(a1) * (PR - 0.8f), H + 1.2f, sinf(a1) * (PR - 0.8f));
        f32 x0 = MIN(p0.x, p1.x), x1 = MAX(p0.x, p1.x), z0 = MIN(p0.z, p1.z), z1 = MAX(p0.z, p1.z);
        mb_box(&mb, v3(x0 - 0.5f, H + 1.2f, z0 - 0.5f), v3(x1 + 0.5f, H + 3.4f, z1 + 0.5f), 0x1b1b1b);
        if (k & 1) mb_box(&mb, v3(x0 - 0.5f, H + 3.4f, z0 - 0.5f), v3(x1 + 0.5f, H + 4.8f, z1 + 0.5f), 0x1b1b1b);
        cbox(v3(P.x + x0 - 0.5f, P.y + H, P.z + z0 - 0.5f), v3(P.x + x1 + 0.5f, P.y + H + 3.4f, P.z + z1 + 0.5f));
    }
    for (int k = 0; k < 16; k++) { /* walkable top (a fan of triangles), with the hole for the ladder */
        f32 a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16;
        ctri(v3(P.x, P.y + H + 1.2f, P.z), v3(P.x + cosf(a1) * PR, P.y + H + 1.2f, P.z + sinf(a1) * PR),
             v3(P.x + cosf(a0) * PR, P.y + H + 1.2f, P.z + sinf(a0) * PR), S_ROAD);
    }
    for (int k = 0; k < 2; k++) /* bat banners hanging from the platform */
        mb_box(&mb, v3(k ? 6.0f : -9.0f, H - 9.0f, -PR + 0.2f), v3(k ? 9.0f : -6.0f, H, -PR + 0.5f), 0x5a1010);
    mb_box(&mb, v3(-0.3f, H + 1.2f, -0.3f), v3(0.3f, H + 12.0f, 0.3f), 0x3a3a40); /* a mast with a red pennant */
    mb_box(&mb, v3(0.3f, H + 9.0f, -0.05f), v3(4.5f, H + 11.5f, 0.05f), 0xC91A09);
    Model *m = mb_finish(&mb, "black tower");
    if (m) add_inst(m, m4_translate(P), v3_add(P, v3(0, H * 0.5f, 0)), H * 0.7f);
    stack_ladder(v3(P.x, P.y, P.z - R - 0.4f), v3(0, 0, -1), H + 1.4f); /* the ladder up the -z side (to the gap in the parapet) */
    f32 ty = P.y + H + 1.3f;
    add_chest(v3(P.x + 8.0f, ty, P.z + 8.0f));
    if (g_w->npu_spot < 32) g_w->pu_spot[g_w->npu_spot++] = v3(P.x - 8.0f, ty + 0.4f, P.z + 8.0f);
    static const f32 pp[][2] = {{0, 6}, {10, -4}, {-10, -4}, {12, 10}, {-12, 10}};
    for (int k = 0; k < 5; k++) { /* Basil's gang (group 18): on the platform for good */
        add_post(v3(P.x + pp[k][0], ty, P.z + pp[k][1]), 0, -1, POST_GANG, 18, 1);
        post_fixed();
    }
}


/* Round 69 - Robin Hood's base (the player's spot (-1198, 50)): a huge tree, a ladder up the trunk to a big plank platform with
 * a railing at the height of the pirates' highest point (y ~93), Robin Hood and his men (friends of Redbeard: post group
 * GROUP_PIRATES with pad bit 32 = Robin Hood figure + bow), a chest up top, more of them and his car at the foot. */
#define ROBIN_TOP 93.0f
static void robin_disc(MeshBuilder *mb, f32 r, f32 y, u32 rgb, int up) { /* a 16-sided flat disc, seen from above or below */
    for (int k = 0; k < 16; k++) {
        f32 a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16;
        Vec3 c = v3(0, y, 0), p0 = v3(cosf(a0) * r, y, sinf(a0) * r), p1 = v3(cosf(a1) * r, y, sinf(a1) * r);
        const f32 t = 1.0f / 9.0f, uv[6] = {0, 0, up ? p1.x * t : p0.x * t, up ? p1.z * t : p0.z * t, up ? p0.x * t : p1.x * t, up ? p0.z * t : p1.z * t}; /* (boards) */
        const u32 k3 = up ? rgb : rgb_k(rgb, 0.55f), cc[3] = {k3, k3, k3};
        Vec3 q[3] = {c, up ? p1 : p0, up ? p0 : p1};
        mb_texture(mb, art_tex(ART_W_PLANKS));
        mb_tri(mb, q, uv, cc);
    }
    mb_texture(mb, 0);
}
/* round 75: a wooden table with an old radio on it (wood box, cloth speaker, dial, knobs, antenna) facing `face` (the
 * direction the radio's front looks); its sound comes from builds.c (World.robin_radio) */
static void robin_radio_table(Vec3 at, f32 face) {
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, 8.0f)) return;
    const u32 wood = 0x7a4a22, dark = 0x4a2c12;
    mb_box(&mb, v3(-1.6f, 2.5f, -2.4f), v3(1.6f, 2.9f, 2.4f), wood); /* the top */
    for (int i = 0; i < 4; i++) { /* boards, turned legs */
        f32 x = i & 1 ? 1.25f : -1.25f, z = i & 2 ? 2.05f : -2.05f;
        mb_box(&mb, v3(-1.6f + 0.8f * i + 0.02f, 2.55f, -2.4f), v3(-0.82f + 0.8f * i, 2.9f, 2.4f), i & 1 ? wood : 0x86552C);
        rod(&mb, v3(x * 1.08f, 0, z * 1.05f), v3(x, 2.6f, z), 0.16f, 0.24f, 7, dark);
    }
    rod(&mb, v3(-1.25f, 0.9f, 0), v3(1.25f, 0.9f, 0), 0.1f, 0.1f, 5, dark);
    /* the radio: front along +x, its top an arch */
    for (int k = 0; k < 9; k++) {
        f32 a0 = 3.1415927f * k / 9.0f, a1 = 3.1415927f * (k + 1) / 9.0f;
        Vec3 p = v3(0, 3.9f + sinf(a0) * 1.25f, cosf(a0) * 1.5f), q = v3(0, 3.9f + sinf(a1) * 1.25f, cosf(a1) * 1.5f), c = v3(0, 3.9f, 0), X = v3(0.8f, 0, 0);
        mb_quad(&mb, v3_sub(p, X), v3_sub(q, X), v3_add(q, X), v3_add(p, X), 0x6E3A1E, 0.7f + 0.3f * sinf((a0 + a1) * 0.5f));
        mb_quad(&mb, v3_add(c, X), v3_add(p, X), v3_add(q, X), v3_add(c, X), 0x80482A, 0.95f);
        mb_quad(&mb, v3_sub(c, X), v3_sub(q, X), v3_sub(p, X), v3_sub(c, X), 0x80482A, 0.7f);
    }
    face_box(&mb, 15, v3(-0.8f, 2.9f, -1.5f), v3(0.8f, 3.9f, 1.5f), 0x80482A);
    rod(&mb, v3(0.78f, 4.2f, 0), v3(0.84f, 4.2f, 0), 0.72f, 0.72f, 10, 0xC2A878); /* the speaker cloth, bars across it */
    for (int k = -1; k <= 1; k++) rod(&mb, v3(0.86f, 4.2f - (k ? 0.5f : 0.7f), 0.38f * k), v3(0.86f, 4.2f + (k ? 0.5f : 0.7f), 0.38f * k), 0.06f, 0.06f, 4, 0x5E3F26);
    face_box(&mb, 18, v3(0.7f, 3.15f, -0.5f), v3(0.84f, 3.4f, 0.5f), 0xE8D898); /* the dial, its needle */
    face_box(&mb, 2, v3(0.7f, 3.15f, 0.1f), v3(0.86f, 3.4f, 0.15f), 0xA8261C);
    for (int d = -1; d <= 1; d += 2) rod(&mb, v3(0.78f, 3.27f, 0.95f * d), v3(1.0f, 3.27f, 0.95f * d), 0.2f, 0.17f, 7, 0x232325); /* two knobs */
    rod(&mb, v3(-0.4f, 4.6f, 1.0f), v3(-0.7f, 7.8f, 1.5f), 0.05f, 0.03f, 4, 0xB0B2B4);    /* the antenna */
    Model *m = mb_finish(&mb, "robin radio");
    Mat4 tr = m4_translate(at), ro = m4_rot_y(-face), xf = m4_mul(&tr, &ro);
    if (m) add_inst(m, xf, v3_add(at, v3(0, 3.0f, 0)), 5.0f);
    cbox(v3(at.x - 2.0f, at.y, at.z - 2.0f), v3(at.x + 2.0f, at.y + 2.9f, at.z + 2.0f));
    g_w->robin_radio = v3(at.x, at.y + 3.8f, at.z);
    g_w->robin_radio_on = 1;
    if (plat_getenv("BRW_SITES")) LOG("robin radio: %.1f %.1f %.1f", at.x, at.y, at.z);
}

static void robin_tree(f32 wx, f32 wz, int witch) { /* witch: the witch's tree (smaller platform, just her, 2 power-ups) */
    f32 lx = wx - g_ic.x, lz = wz - g_ic.z, gy = 1e9f;
    for (int k = 0; k < 8; k++) gy = MIN(gy, isl_h(lx + cosf(k * 0.785f) * 9.0f, lz + sinf(k * 0.785f) * 9.0f));
    gy = MIN(gy, isl_h(lx, lz)) - 0.5f;
    const f32 H = ROBIN_TOP - gy, R = witch ? 5.0f : 6.5f, PR = witch ? 14.0f : 21.0f, TOP = H + (witch ? 38.0f : 46.0f); /* (the trunk goes on up through the platform to a pine top) */
    Vec3 P = v3(wx, gy, wz);
    /* the ladder on the side facing the nearest road */
    f32 la = 0, bestd = 1e18f; /* (straight towards the nearest road sample: the ladder faces the road) */
    for (int k = 0; k < g_npath; k++) {
        f32 dx = g_path[k].x - lx, dz = g_path[k].z - lz;
        if (dx * dx + dz * dz < bestd) bestd = dx * dx + dz * dz, la = atan2f(dz, dx);
    }
    Vec3 ld = v3(cosf(la), 0, sinf(la));
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, TOP + 12.0f)) return;
    const u32 bark = witch ? 0x5c5048 : 0x8a6038, bark2 = witch ? 0x453c38 : 0x6e4a2a, plank = witch ? 0x5e4a3a : 0x8a5a2c;
    static const u32 k_green[2][3] = {{0x4A8038, 0x3E7432, 0x5E8E3A}, {0x4C5C34, 0x3E4E30, 0x6A4E70}}; /* (the witch's: dull, some purple) */
    const u32 *leaf = k_green[witch];
    { /* the trunk: round, wide where the roots run out, a waist, wider again under the platform */
        static const f32 ky[7] = {0, 0.06f, 0.16f, 0.4f, 0.7f, 0.92f, 1.0f}, kr[7] = {1.24f, 1.12f, 1.02f, 0.94f, 0.88f, 0.96f, 1.1f};
        for (int k = 0; k < 6; k++)
            turned_tex(&mb, ART_BARK, 10, R * kr[k], R * kr[k + 1], H * ky[k], H * ky[k + 1], k == 5 ? bark2 : bark, 4.0f, H * (ky[k + 1] - ky[k]) / 9.0f);
        f32 r0 = R * 0.62f, y0 = H; /* on up through the platform, narrowing */
        for (int k = 0; k < 3; k++) {
            f32 y1 = H + (TOP - H - 8.0f) * (f32)(k + 1) / 3.0f, r1 = R * (0.48f - 0.15f * (f32)k);
            turned_tex(&mb, ART_BARK, 8, r0, r1, y0, y1, bark, 3.0f, (y1 - y0) / 9.0f);
            r0 = r1, y0 = y1;
        }
    }
    for (int b = 0; b < 9; b++) { /* branches down the trunk (never on the ladder's side): out, then up, leaves at the end */
        f32 a = la + 0.9f + b * 2.4f, y = H * (0.3f + 0.065f * b), ca, sa;
        a = la + remainderf(a - la, 6.2831853f);
        if (fabsf(remainderf(a - la, 6.2831853f)) < 0.85f) a += 1.2f;
        ca = cosf(a), sa = sinf(a);
        f32 len = 9.0f + (b % 3) * 3.0f, r0 = R * 0.8f, r1 = r0 + len * 0.55f, r2 = r0 + len + 1.5f, up = witch ? 1.2f : 4.2f;
        Vec3 p0 = v3(ca * r0, y, sa * r0), p1 = v3(ca * r1, y + (witch ? 3.4f : 1.4f), sa * r1), p2 = v3(ca * r2, y + up, sa * r2);
        rod(&mb, p0, p1, 1.3f, 0.85f, 6, bark2);
        rod(&mb, p1, p2, 0.85f, 0.3f, 5, bark2);
        f32 tw = witch ? 0.5f : -0.45f, r3 = r1 + len * 0.45f; /* a side twig */
        Vec3 p3 = v3(cosf(a + tw) * r3, p1.y + (witch ? 4.0f : 2.2f), sinf(a + tw) * r3);
        rod(&mb, p1, p3, 0.6f, 0.2f, 4, bark2);
        if (witch) { /* moss hanging from bare claws */
            leaf_clump(&mb, v3(p2.x, p2.y - 1.6f, p2.z), 2.6f, 3.0f, a, leaf[b % 3]);
            if (b & 1) leaf_clump(&mb, v3(p3.x, p3.y - 1.2f, p3.z), 2.0f, 2.3f, a + 1, leaf[(b + 1) % 3]);
        } else {
            leaf_clump(&mb, v3(p2.x, p2.y + 1.6f, p2.z), 5.6f, 4.2f, a, leaf[b % 3]);
            leaf_clump(&mb, v3(p3.x, p3.y + 1.0f, p3.z), 3.8f, 3.0f, a + 1, leaf[(b + 1) % 3]);
        }
    }
    for (int k = 0; k < 6; k++) { /* roots, down into the ground */
        f32 a = k * 1.047f + 0.3f;
        if (fabsf(remainderf(a - la, 6.2831853f)) < 0.5f) continue; /* (not in front of the ladder) */
        f32 ca = cosf(a), sa = sinf(a), cb = cosf(a + 0.16f), sb = sinf(a + 0.16f);
        Vec3 p1 = v3(ca * (R + 2.4f), 1.7f, sa * (R + 2.4f));
        rod(&mb, v3(ca * R * 0.8f, 6.5f, sa * R * 0.8f), p1, 1.9f, 1.4f, 6, bark);
        rod(&mb, p1, v3(cb * (R + 7.0f), -1.0f, sb * (R + 7.0f)), 1.4f, 0.6f, 6, bark);
    }
    for (int k = 0; k < 8; k++) { /* branches carrying the platform, leaves round its edge, below it */
        f32 a = k * 0.785398f + 0.39f, ca = cosf(a), sa = sinf(a), re = PR - 2.5f;
        if (fabsf(remainderf(a - la, 6.2831853f)) < 0.5f) continue; /* (the ladder goes up there) */
        rod(&mb, v3(ca * R * 0.75f, H - (witch ? 10.0f : 13.0f), sa * R * 0.75f), v3(ca * re, H - 0.6f, sa * re), 1.5f, 0.8f, 6, bark2);
        if (witch) {
            leaf_clump(&mb, v3(ca * (PR - 0.5f), H - 3.6f - (k & 1), sa * (PR - 0.5f)), 3.0f, 3.2f, a, leaf[k % 3]);
        } else {
            leaf_clump(&mb, v3(ca * (PR + 0.5f), H - 5.2f - (k & 1), sa * (PR + 0.5f)), 6.6f, 4.6f, a, leaf[k % 3]);
            leaf_clump(&mb, v3(ca * (PR - 7.0f), H - 9.5f + (k & 1), sa * (PR - 7.0f)), 5.6f, 4.4f, a + 1, leaf[(k + 1) % 3]);
        }
    }
    if (witch) { /* a bare, crooked top: claws bending out and up, moss on some */
        for (int k = 0; k < 9; k++) {
            f32 a = k * 2.4f + 0.5f, y = H + 13.0f + k * 2.3f, l = 13.0f - k * 0.8f, ca = cosf(a), sa = sinf(a), cb = cosf(a + 0.45f), sb = sinf(a + 0.45f);
            Vec3 p0 = v3(ca, y, sa), p1 = v3(ca * l * 0.6f, y + 2.0f, sa * l * 0.6f), p2 = v3(cb * l, y + 7.0f, sb * l);
            rod(&mb, p0, p1, 1.0f, 0.65f, 5, bark2);
            rod(&mb, p1, p2, 0.65f, 0.12f, 5, bark2);
            rod(&mb, p1, v3(cosf(a - 0.4f) * l * 1.05f, y + 2.6f, sinf(a - 0.4f) * l * 1.05f), 0.45f, 0.1f, 4, bark2);
            leaf_clump(&mb, v3(p1.x, p1.y + 0.6f, p1.z), 3.6f, 2.2f, a, leaf[k % 3]);
            if (k % 3 != 1) leaf_clump(&mb, v3(p2.x, p2.y - 1.0f, p2.z), 2.4f, 2.0f, a, leaf[(k + 1) % 3]);
        }
        rod(&mb, v3(0, TOP - 9.0f, 0), v3(2.5f, TOP - 1.0f, 1.0f), 0.9f, 0.5f, 5, bark2);
        rod(&mb, v3(2.5f, TOP - 1.0f, 1.0f), v3(-0.5f, TOP + 4.0f, 2.0f), 0.5f, 0.1f, 5, bark2);
    } else { /* the crown: rings of leaves from well above the platform (walk under it), round like an old oak's */
        static const struct { f32 y, r, s; int n; } ring[4] = {{18.5f, 14.0f, 7.6f, 8}, {25.5f, 12.5f, 7.6f, 7}, {32.5f, 8.5f, 7.0f, 5}, {39.0f, 3.6f, 6.6f, 3}};
        for (int g = 0; g < 4; g++)
            for (int k = 0; k < ring[g].n; k++) {
                f32 a = 6.2831853f * (f32)k / (f32)ring[g].n + (f32)g * 0.55f, w = (f32)((k * 5 + g * 3) % 4) - 1.5f;
                Vec3 c = v3(cosf(a) * (ring[g].r + w * 0.7f), H + ring[g].y + w * 0.9f, sinf(a) * (ring[g].r + w * 0.7f));
                if (g < 2 && !(k & 1)) rod(&mb, v3(0, c.y - 7.0f, 0), c, 1.1f, 0.4f, 5, bark2);
                leaf_clump(&mb, c, ring[g].s, ring[g].s * 0.72f, a, rgb_k(leaf[(k + g) % 3], 0.88f + 0.07f * (f32)g));
            }
    }
    /* the platform: planks (top + underside + rim), collision fan */
    robin_disc(&mb, PR, H + 1.0f, plank, 1);
    robin_disc(&mb, PR, H, 0x5e3c1c, 0);
    for (int k = 0; k < 16; k++) {
        f32 a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16;
        Vec3 p0 = v3(cosf(a0) * PR, H, sinf(a0) * PR), p1 = v3(cosf(a1) * PR, H, sinf(a1) * PR);
        mb_quad(&mb, p0, v3(p0.x, H + 1.0f, p0.z), v3(p1.x, H + 1.0f, p1.z), p1, 0x6e4622, 0.8f);
        ctri(v3(P.x, P.y + H + 1.0f, P.z), v3(P.x + p1.x, P.y + H + 1.0f, P.z + p1.z), v3(P.x + p0.x, P.y + H + 1.0f, P.z + p0.z), S_ROAD);
    }
    cbox(v3(P.x - R, P.y, P.z - R), v3(P.x + R, P.y + H, P.z + R));
    cbox(v3(P.x - R * 0.6f, P.y + H, P.z - R * 0.6f), v3(P.x + R * 0.6f, P.y + H + 12.0f, P.z + R * 0.6f));
    /* the railing: posts + two rails, a gap where the ladder comes up */
    for (int k = 0; k < 24; k++) {
        f32 a0 = 6.2831853f * k / 24, a1 = 6.2831853f * (k + 1) / 24, am = (a0 + a1) * 0.5f;
        if (fabsf(remainderf(am - la, 6.2831853f)) < 0.2f) continue;
        f32 rr = PR - 0.6f;
        if (bridge_gap(witch ? BA_WITCH : BA_ROBIN, P.x + cosf(am) * rr, P.z + sinf(am) * rr)) continue; /* (a rope bridge comes in) */
        Vec3 p0 = v3(cosf(a0) * rr, H + 1.0f, sinf(a0) * rr), p1 = v3(cosf(a1) * rr, H + 1.0f, sinf(a1) * rr);
        rod(&mb, v3(p0.x, H + 1.0f, p0.z), v3(p0.x, H + 4.3f, p0.z), 0.34f, 0.28f, 5, 0x5e3c1c);
        for (int r2 = 0; r2 < 2; r2++) {
            f32 y = H + 2.4f + r2 * 1.6f;
            mb_quad(&mb, v3(p0.x, y, p0.z), v3(p0.x, y + 0.45f, p0.z), v3(p1.x, y + 0.45f, p1.z), v3(p1.x, y, p1.z), plank, 0.9f);
        }
        f32 x0 = MIN(p0.x, p1.x), x1 = MAX(p0.x, p1.x), z0 = MIN(p0.z, p1.z), z1 = MAX(p0.z, p1.z);
        cbox(v3(P.x + x0 - 0.3f, P.y + H + 1.0f, P.z + z0 - 0.3f), v3(P.x + x1 + 0.3f, P.y + H + 4.4f, P.z + z1 + 0.3f));
    }
    /* a green Robin Hood pennant on a pole */
    Vec3 fp = v3(-ld.x * (PR - 3.0f), 0, -ld.z * (PR - 3.0f));
    rod(&mb, v3(fp.x, H + 1.0f, fp.z), v3(fp.x, H + 13.0f, fp.z), 0.26f, 0.16f, 6, 0x5e3c1c);
    for (int k = 0; k < 3; k++) { /* (a long point, waving) */
        static const f32 w[4] = {0, 0.4f, -0.3f, 0.15f}, t[4] = {12.7f, 12.3f, 11.9f, 11.2f}, b[4] = {9.7f, 10.2f, 10.6f, 11.1f};
        Vec3 q[4] = {v3(fp.x + 1.9f * (f32)k, H + b[k], fp.z + w[k]), v3(fp.x + 1.9f * (f32)k, H + t[k], fp.z + w[k]),
                     v3(fp.x + 1.9f * (f32)(k + 1), H + t[k + 1], fp.z + w[k + 1]), v3(fp.x + 1.9f * (f32)(k + 1), H + b[k + 1], fp.z + w[k + 1])};
        u32 c = witch ? 0x5A3A66 : 0x2C6238;
        mb_quad(&mb, q[0], q[1], q[2], q[3], c, k == 1 ? 0.85f : 1.0f);
        mb_quad(&mb, q[3], q[2], q[1], q[0], c, k == 1 ? 0.95f : 0.8f);
    }
    Vec3 pc = v3(0, 0, 0); /* (the witch's cauldron, local; 16-12: her hut is gone - the pot was hidden in it) */
    f32 pa = 0;
    if (witch) {
        /* her cauldron (16-12: big, full of green soup - a drink makes Redbeard GIGA, src/game/giga.c), out on the platform
         * with the witch behind it (further out, facing in): 135 degrees from the ladder (where her two power-ups used to
         * float), the side with no rope bridge coming in */
        pa = la + 2.36f;
        pc = v3(cosf(pa) * 8.5f, 0, sinf(pa) * 8.5f);
        for (int k = 0; k < 4; k++) {
            static const f32 ka[4] = {2.36f, -2.36f, 1.95f, -1.95f};
            f32 a = la + ka[k];
            Vec3 c = v3(cosf(a) * 8.5f, 0, sinf(a) * 8.5f);
            int clear = 1;
            for (int q = -2; q <= 2 && clear; q++) /* (the railing beyond it and the planks round it) */
                if (bridge_gap(BA_WITCH, P.x + cosf(a + q * 0.15f) * (PR - 0.6f), P.z + sinf(a + q * 0.15f) * (PR - 0.6f))) clear = 0;
            if (clear) { pc = c, pa = a; break; }
        }
        static const f32 cr[5] = {1.2f, 1.9f, 2.1f, 1.75f, 2.05f}, cy[5] = {1.45f, 1.9f, 2.6f, 3.1f, 3.35f}; /* a round-bellied iron pot */
        for (int k = 0; k < 4; k++) turned_at(&mb, v3(pc.x, H + cy[k], pc.z), 10, cr[k], cr[k + 1], cy[k + 1] - cy[k], k == 3 ? 0x3a3c3e : 0x2a2b2c, 0);
        turned_at(&mb, v3(pc.x, H + 3.2f, pc.z), 10, 1.8f, 1.8f, 0.1f, 0x5a9a3a, 1); /* the soup */
        for (int k = 0; k < 3; k++) { /* three feet, splayed */
            f32 a = pa + (f32)k * 2.0943951f;
            rod(&mb, v3(pc.x + cosf(a) * 1.3f, H + 1.9f, pc.z + sinf(a) * 1.3f), v3(pc.x + cosf(a) * 1.8f, H + 1.0f, pc.z + sinf(a) * 1.8f), 0.28f, 0.18f, 5, 0x2a2b2c);
        }
        for (int k = 0; k < 4; k++) /* bubbles on it */
            ball_at(&mb, v3(pc.x + ((k & 1) ? 0.7f : -0.6f), H + 3.22f, pc.z + ((k & 2) ? 0.6f : -0.7f)), 0.2f + 0.06f * (f32)k, 0x84c25a);
        for (int k = 0; k < 4; k++) { /* firewood under it, a star of logs */
            f32 a = pa + 0.5f + (f32)k * 0.7853982f, ca = cosf(a) * 2.5f, sa = sinf(a) * 2.5f;
            rod(&mb, v3(pc.x - ca, H + 1.15f, pc.z - sa), v3(pc.x + ca, H + 1.15f + 0.1f * (f32)k, pc.z + sa), 0.24f, 0.2f, 5, 0x5E3F26);
        }
        cbox(v3(P.x + pc.x - 1.9f, P.y + H + 1.0f, P.z + pc.z - 1.9f), v3(P.x + pc.x + 1.9f, P.y + H + 3.3f, P.z + pc.z + 1.9f));
        g_w->witch_pot = v3(P.x + pc.x, P.y + H + 3.4f, P.z + pc.z);
    }
    Model *m = mb_finish(&mb, "robin hood tree");
    if (m) add_inst(m, m4_translate(P), v3_add(P, v3(0, TOP * 0.5f, 0)), TOP * 0.6f);
    if (g_ladder && g_w->nlad < 48) { /* the ladder: stacked pieces up the trunk (one climb) */
        f32 rr = R * 1.25f + 0.5f;
        Vec3 lp = v3(P.x + ld.x * rr, P.y, P.z + ld.z * rr);
        int n = (int)ceilf((H + 1.2f) / 27.5f);
        f32 k = (H + 1.2f) / (n * 27.5f), c = cosf(-la - 1.5707963f), sn = sinf(-la - 1.5707963f);
        for (int i = 0; i < n; i++) { /* (the ladder model's rungs run along x: turn it to face out) */
            Mat4 lxf = {{c, 0, -sn, 0, 0, k, 0, 0, sn, 0, c, 0, lp.x, lp.y + i * 27.5f * k, lp.z, 1}};
            add_inst(g_ladder, lxf, v3_add(lp, v3(0, i * 27.5f * k + 14.0f * k, 0)), 16.0f * k);
        }
        int L = g_w->nlad++;
        g_w->lad_bot[L] = v3(lp.x + ld.x * 0.4f, P.y, lp.z + ld.z * 0.4f);
        g_w->lad_top[L] = v3(lp.x - ld.x * 1.5f, P.y + H + 1.2f, lp.z - ld.z * 1.5f);
        g_w->lad_out[L] = ld;
        if (plat_getenv("BRW_SITES")) LOG("%s tree: ladder bottom %.1f %.1f %.1f, out %.2f %.2f, top %.1f", witch ? "witch" : "robin hood", g_w->lad_bot[L].x, g_w->lad_bot[L].y, g_w->lad_bot[L].z, ld.x, ld.z, g_w->lad_top[L].y);
    }
    f32 ty = P.y + H + 1.1f;
    if (witch) { /* just her (friendly, behind her cauldron, facing in) */
        add_post(v3(P.x + cosf(pa) * 11.8f, ty, P.z + sinf(pa) * 11.8f), -cosf(pa), -sinf(pa), POST_GANG, 12 /* GROUP_PIRATES */, 0);
        post_fixed();
        g_w->posts[g_w->nposts - 1].pad |= 64;
        /* (16-12: her two power-ups, the giant and the jump, are gone - she has the cauldron now) */
        return;
    }
    add_chest(v3(P.x - ld.x * 12.0f + ld.z * 6.0f, ty, P.z - ld.z * 12.0f - ld.x * 6.0f));
    for (int k = -1; k <= 1; k += 2) /* round 69: two free bows (8 arrows each, back after 5 minutes) on the far side from the chest */
        add_wspot(v3(P.x - ld.x * 10.0f - ld.z * (4.0f + 3.0f * k), ty + 0.3f, P.z - ld.z * 10.0f + ld.x * (4.0f + 3.0f * k)), WSPOT_BOW);
    static const f32 pp[][2] = {{12, 8}, {-12, 8}, {14, -6}, {-14, -6}, {0, 15}, {6, -15}, {-6, -15}};
    for (int k = 0; k < 7; k++) { /* up top: Robin Hood and his men keep watch with their bows */
        Vec3 q = v3(P.x + pp[k][0], ty, P.z + pp[k][1]);
        if (v3_len(v3_sub(q, v3(P.x + ld.x * 12, ty, P.z + ld.z * 12))) < 5.0f) continue; /* (not on the ladder's landing) */
        add_post(q, pp[k][0], pp[k][1], POST_GANG, 12 /* GROUP_PIRATES */, 1);
        post_fixed();
        g_w->posts[g_w->nposts - 1].pad |= 32;
    }
    { /* round 75: a table with a radio on the platform (builds.c plays the radio's clips from it) - the free spot on a
       * ring 15 out that is furthest from the archers, the chest, the bows and the ladder's landing */
        Vec3 busy[12];
        int nb = 0;
        for (int k = 0; k < 7; k++) busy[nb++] = v3(P.x + pp[k][0], ty, P.z + pp[k][1]);
        busy[nb++] = v3(P.x - ld.x * 12.0f + ld.z * 6.0f, ty, P.z - ld.z * 12.0f - ld.x * 6.0f);
        busy[nb++] = v3(P.x - ld.x * 10.0f - ld.z * 4.0f, ty, P.z - ld.z * 10.0f + ld.x * 4.0f);
        busy[nb++] = v3(P.x + ld.x * 12.0f, ty, P.z + ld.z * 12.0f);
        f32 ba = 0, bd = -1;
        for (int k = 0; k < 32; k++) {
            f32 a = k * 0.19635f, dmin = 1e9f;
            Vec3 q = v3(P.x + cosf(a) * 15.0f, ty, P.z + sinf(a) * 15.0f);
            for (int i = 0; i < nb; i++) dmin = MIN(dmin, v3_len(v3_sub(q, busy[i])));
            if (dmin > bd) bd = dmin, ba = a;
        }
        robin_radio_table(v3(P.x + cosf(ba) * 15.0f, ty, P.z + sinf(ba) * 15.0f), ba + 3.14159265f);
    }
    for (int k = 0; k < 6; k++) { /* at the foot: more of them, they walk about */
        f32 a = la + 0.9f + k * 0.75f, r = 15.0f + (k % 3) * 5.0f;
        f32 px = wx + cosf(a) * r, pz = wz + sinf(a) * r;
        add_post(v3(px, isl_h(px - g_ic.x, pz - g_ic.z) + 0.1f, pz), cosf(a), sinf(a), POST_GANG, 12 /* GROUP_PIRATES */, 1);
        g_w->posts[g_w->nposts - 1].pad |= 32;
    }
    { /* his car, parked by the ladder side, a little off */
        f32 a = la - 0.7f, r = 20.0f;
        f32 cx = wx + cosf(a) * r, cz = wz + sinf(a) * r;
        g_w->robin_car = v3(cx, isl_h(cx - g_ic.x, cz - g_ic.z), cz);
        g_w->robin_car_yaw = -la;
        g_w->robin_on = 1;
    }
}

/* The desert island north of the big one, at the end of a road out over the sea: sand, a sandstone pyramid with a
 * corridor in to a treasure chamber (chest + power-up), palms, tents, pillars and a statue from the desert track,
 * and Johnny Thunder and the desert people walking about (peaceful) */
/* a prop that was modelled lying on a slope (LR's desert track): its bottom plane is fitted through its lowest points and it is
 * tipped level before it is stood at (x, y, z) - island-local x/z - scaled to `height`, turned by yaw. Collision: a box round it. */
static void level_prop(const char *rel, f32 x, f32 z, f32 y, f32 height, f32 yaw) {
    Model *m = model_load(g_a, g_root, rel);
    if (!m) return;
    f32 ps = 1.0f / (f32)(1 << m->h->pos_frac), lo = 1e9f, hi = -1e9f;
    for (u32 v = 0; v < m->h->nverts; v++) { f32 vy = m->verts[v].pos[1] * ps; lo = MIN(lo, vy); hi = MAX(hi, vy); }
    /* least squares y = a x + b z + c over the lowest 20 % */
    double sxx = 0, sxz = 0, szz = 0, sx = 0, sz = 0, sy = 0, sxy = 0, szy = 0, n = 0;
    for (u32 v = 0; v < m->h->nverts; v++) {
        f32 vx = m->verts[v].pos[0] * ps, vy = m->verts[v].pos[1] * ps, vz = m->verts[v].pos[2] * ps;
        if (vy > lo + (hi - lo) * 0.2f) continue;
        sxx += vx * vx; sxz += vx * vz; szz += vz * vz; sx += vx; sz += vz; sy += vy; sxy += vx * vy; szy += vz * vy; n += 1;
    }
    f32 a = 0, b = 0;
    if (n >= 3) { /* solve [sxx sxz sx; sxz szz sz; sx sz n] [a b c] = [sxy szy sy] (Cramer) */
        double M[3][3] = {{sxx, sxz, sx}, {sxz, szz, sz}, {sx, sz, n}}, R[3] = {sxy, szy, sy};
        double det = M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) - M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0]) +
                  M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0]);
        if (fabs(det) > 1e-6) {
            double da = R[0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) - M[0][1] * (R[1] * M[2][2] - M[1][2] * R[2]) + M[0][2] * (R[1] * M[2][1] - M[1][1] * R[2]);
            double db = M[0][0] * (R[1] * M[2][2] - M[1][2] * R[2]) - R[0] * (M[1][0] * M[2][2] - M[1][2] * M[2][0]) + M[0][2] * (M[1][0] * R[2] - R[1] * M[2][0]);
            a = (f32)(da / det); b = (f32)(db / det);
        }
    }
    Vec3 nrm = v3_norm(v3(-a, 1.0f, -b)), up = v3(0, 1, 0), ax = v3_cross(nrm, up);
    f32 sa = v3_len(ax), ca = v3_dot(nrm, up);
    Mat4 lv = m4_identity();
    if (sa > 1e-4f) { /* Rodrigues: turn the fitted normal onto straight up */
        ax = v3_scale(ax, 1.0f / sa);
        f32 t = 1.0f - ca;
        f32 r[9] = {t * ax.x * ax.x + ca, t * ax.x * ax.y + sa * ax.z, t * ax.x * ax.z - sa * ax.y,
                    t * ax.x * ax.y - sa * ax.z, t * ax.y * ax.y + ca, t * ax.y * ax.z + sa * ax.x,
                    t * ax.x * ax.z + sa * ax.y, t * ax.y * ax.z - sa * ax.x, t * ax.z * ax.z + ca};
        for (int c2 = 0; c2 < 3; c2++) for (int r2 = 0; r2 < 3; r2++) lv.m[c2 * 4 + r2] = r[c2 * 3 + r2];
    }
    /* after levelling: the lowest point and the middle of the footprint */
    f32 mny = 1e9f, x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    for (u32 v = 0; v < m->h->nverts; v++) {
        Vec3 q = m4_point(&lv, v3(m->verts[v].pos[0] * ps, m->verts[v].pos[1] * ps, m->verts[v].pos[2] * ps));
        mny = MIN(mny, q.y); x0 = MIN(x0, q.x); x1 = MAX(x1, q.x); z0 = MIN(z0, q.z); z1 = MAX(z1, q.z);
    }
    f32 sc = height / MAX(hi - lo, 0.1f), c = cosf(yaw), sn = sinf(yaw), cx = (x0 + x1) * 0.5f, cz = (z0 + z1) * 0.5f;
    Mat4 rs = {{c * sc, 0, -sn * sc, 0, 0, sc, 0, 0, sn * sc, 0, c * sc, 0, 0, 0, 0, 1}};
    Mat4 t0 = m4_translate(v3(-cx, -mny, -cz)), l0 = m4_mul(&t0, &lv); /* (levelled first, then the footprint moved to 0) */
    Mat4 sr = m4_mul(&rs, &l0), tw = m4_translate(v3(g_ic.x + x, y, g_ic.z + z)), xf = m4_mul(&tw, &sr);
    f32 ex = (x1 - x0) * sc * 0.5f, ez = (z1 - z0) * sc * 0.5f, er = MAX(ex, ez);
    add_inst(m, xf, v3(g_ic.x + x, y + height * 0.5f, g_ic.z + z), sqrtf(ex * ex + ez * ez + height * height * 0.25f));
    f32 cr = MIN(ex, ez) * 0.7f;
    cbox(v3(g_ic.x + x - cr, y, g_ic.z + z - cr), v3(g_ic.x + x + cr, y + height * 0.8f, g_ic.z + z + cr));
    (void)er;
}

static Vec3 g_des_c = {0, -1000.0f, 0};
static void desert_island(Vec3 c) {
    Vec3 M = v3(c.x + DES_X * KS, 0, c.z + DES_Z * KS);
    g_des_c = M;
    const f32 Y = DES_Y;
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, MINI_R + 40.0f)) return;
    islet_ground(&mb, M, 1, Y);
    /* the pyramid: 7 tiers of tan bricks, hollow at the bottom (a corridor from the front (+z) to a chamber) */
    const u32 SAND = 0xE4CD9E, SAND2 = 0xd0b880;
    const f32 CX = 0.0f, CZ = -18.0f; /* centre (the road ends in front of it, +z) */
    const f32 CH = 8.0f, CR = 7.0f, CW = 3.0f, CHH = 7.0f; /* chamber half size / corridor half width, heights */
    /* 14 steps of 2.5 (half the old 5): low enough to hop up, all the way to the top (the reward up there) */
    /* round 33: 11 steps of 1.75 x 2.6 deep (2.5 x 2.1 was too high to hop and too narrow to stand on), and smooth
     * invisible ramps over the step noses on three faces (not the front: the corridor) - he walks up it like stairs */
    const int NT = 11, NHOL = 6; /* the bottom 6 steps (10.5 high) are built round the hollow */
    const f32 TH = 1.75f, TIN = 2.6f;
    for (int t = 0; t < NT; t++) {
        f32 hs = 32.0f - t * TIN, y0 = Y + t * TH, y1 = y0 + TH;
        u32 col = (t & 1) ? SAND2 : SAND;
        if (t >= NHOL) {
            tbox(&mb, t_stone, v3(CX - hs, y0, CZ - hs), v3(CX + hs, y1, CZ + hs), col, 9.6f);
            cbox(v3(M.x + CX - hs, y0, M.z + CZ - hs), v3(M.x + CX + hs, y1, M.z + CZ + hs));
            continue;
        }
        /* the bottom two tiers round the hollow: left, right, back, and the two front pieces beside the corridor */
        f32 ch = t == 0 ? MIN(CH + 0.0f, 5.0f) : CH; (void)ch;
        f32 bx[5][4] = {{-hs, -CR, -hs, hs}, {CR, hs, -hs, hs}, {-CR, CR, -hs, -CR}, {-CR, -CW, CR, hs}, {CW, CR, CR, hs}};
        for (int b = 0; b < 5; b++) {
            Vec3 n = v3(CX + bx[b][0], y0, CZ + bx[b][2]), x = v3(CX + bx[b][1], y1, CZ + bx[b][3]);
            tbox(&mb, t_stone, n, x, col, 9.6f);
            cbox(v3_add(M, n), v3_add(M, x));
        }
        if (t == NHOL - 1) { /* the ceilings over the chamber and the corridor */
            f32 cy0 = Y + CHH + 2.0f;
            tbox(&mb, t_stone, v3(CX - CR, cy0, CZ - CR), v3(CX + CR, y1, CZ + CR), col, 9.6f);
            cbox(v3(M.x + CX - CR, cy0, M.z + CZ - CR), v3(M.x + CX + CR, y1, M.z + CZ + CR));
            tbox(&mb, t_stone, v3(CX - CW, Y + CHH, CZ + CR), v3(CX + CW, y1, CZ + hs), col, 9.6f);
            cbox(v3(M.x + CX - CW, Y + CHH, M.z + CZ + CR), v3(M.x + CX + CW, y1, M.z + CZ + hs));
        }
    }
    const f32 TOP = Y + NT * TH; /* the flat top (12 across) */
    { /* the walkable slopes: through the noses of the steps, from the sand up to the top's edge */
        f32 A = 32.0f + TIN, B = 32.0f - (NT - 1) * TIN;
        for (int fc = 0; fc < 3; fc++) { /* -z, +x, -x */
            Vec3 q[4];
            for (int k = 0; k < 4; k++) {
                f32 h = (k < 2) ? A : B, y = (k < 2) ? Y : TOP, s2 = (k == 0 || k == 3) ? -1.0f : 1.0f;
                f32 lx = fc == 0 ? s2 * h : (fc == 1 ? h : -h), lz = fc == 0 ? -h : s2 * h;
                q[k] = v3(M.x + CX + lx, y, M.z + CZ + lz);
            }
            cquad(q[0], q[1], q[2], q[3], S_ROAD);
        }
    }
    /* (no golden cap on the top any more - round 34) */
    /* the treasure chamber: torches (19-12: the sarcophagus and the gold pile are gone - the crown is the dungeon's now) */
    Model *m = mb_finish(&mb, "desert island");
    if (m) add_inst(m, m4_translate(M), v3_add(M, v3(0, 10, 0)), MINI_R + 30.0f);
    /* (no chest in the treasure chamber any more - only the pharaoh's crown, round 36) */
    /* (19-12: the pharaoh's golden crown is no longer on the sarcophagus - it is in the dungeon's wave 3 chest, game/dungeon.c;
     * treasure_at[0].y stays 0 = not lying anywhere) */
    /* the reward for climbing up: the slime pistol (round 36; the power-up there is gone) */
    add_wspot(v3(M.x + CX + 2.4f, TOP + 0.3f, M.z + CZ + 1.5f), WSPOT_SLIME);
    /* (no power-up in the treasure chamber any more - round 34; its chest stays) */
    if (g_w->nlamps < 700) { g_w->lamp_brk[g_w->nlamps] = 0; g_w->lamps[g_w->nlamps++] = v3(M.x + CX, Y + 6.0f, M.z + CZ); }
    /* desert things from the desert track (island-local coordinates for ug_prop) */
    f32 lx = DES_X * KS, lz = DES_Z * KS;
    static const f32 palms[][2] = {{-60, 30}, {-70, -10}, {-55, -55}, {55, -55}, {-30, 70}, {30, 72}}; /* (60,30 and 70,-10 stood on the sphinx) */  /* (the one at 0, -80 stood by the road - round 34) */
    for (int k = 0; k < (int)(sizeof palms / sizeof palms[0]) && g_npalms; k++)
        place_model(g_palms[k % g_npalms], 0.7f + 0.08f * (k % 3), g_ic, lx + palms[k][0], lz + palms[k][1], Y, k * 1.3f, 1.0f, 1);
    level_prop("gamedata/racec0r2/tent.brm", lx - 45.0f, lz + 45.0f, Y, 7.0f, 0.4f); /* (tipped level: it lay on a slope) */
    ug_prop("gamedata/racec0r2/tent01.brm", lx + 48.0f, lz + 40.0f, Y, 7.0f, 2.6f, 1);
    level_prop("gamedata/racec0r2/tent.brm", lx + 62.0f, lz - 38.0f, Y, 7.0f, 4.0f);
    for (int k = 0; k < 4; k++) { /* pillars along the way to the pyramid */
        f32 px = lx + (k & 1 ? 14.0f : -14.0f), pz = lz + 22.0f + (k >> 1) * 18.0f;
        ug_prop("gamedata/racec0r2/pillar.brm", px, pz, Y, 14.0f, 0.0f, 1);
    }
    ug_prop("gamedata/racec0r2/adstat1.brm", lx - 40.0f, lz - 30.0f, Y, 9.0f, 1.2f, 1);
    { /* the big sphinx (3x, out east): ~47 long, so it lies along the shore a little inland - out at the edge its back end
       * hung over the sloping beach, up in the air */
        f32 an = atan2f(17.0f, 89.0f), r = 74.0f, yaw = atan2f(-cosf(an), -sinf(an)) + 3.14159265f; /* (turned round: looks inland) */
        f32 sxp = lx + cosf(an) * r, szp = lz + sinf(an) * r;
        level_prop("gamedata/racec0r2/adstat1.brm", sxp, szp, Y, 27.0f, yaw); /* (tipped level: its back end hung in the air) */
    }
    /* the desert people (group 17): walk about, peaceful */
    static const f32 pp[][2] = {{-20, 40}, {20, 40}, {-40, 10}, {40, 10}, {-30, 60}, {30, 60}, {0, 55}, {-50, -40}};
    for (int k = 0; k < (int)(sizeof pp / sizeof pp[0]); k++)
        add_post(v3(M.x + pp[k][0], Y + 0.4f, M.z + pp[k][1]), 0, 1, POST_CUSTOMER, 17, 0);
    if (plat_getenv("BRW_SITES")) LOG("desert island at %.0f %.0f", M.x, M.z);
}

/* 16-12: a tiny desert island out west at (-2349, 23) - a ring of sand round a little grassy middle, one palm,
 * Ben Gunn (a castaway, posts[].pad bit 8: his own figure and 3 lines about cheese - peds.c/drive.c), a treasure chest, a bow
 * and a jump power-up. */
static void gunn_island(Vec3 c) {
    const Vec3 M = v3(-1620.0f, 0, -511.0f); /* 20-12: moved from (-2349, 23) to off the south coast, by the pirates' harbour (then -1597,-545) */
    if (plat_getenv("BRW_SITES")) { /* (the sea under it: the big island's ground must stay under water round the beach) */
        f32 top = -99.0f;
        for (int k = 0; k < 16; k++) top = MAX(top, isl_h(M.x + cosf(k * 0.3927f) * 32.0f - g_ic.x, M.z + sinf(k * 0.3927f) * 32.0f - g_ic.z));
        LOG("ben gunn's island at %.0f %.0f: the big island's ground round it at most %.1f (sea %.1f)", M.x, M.z, top, g_w->sea_level);
    }
    const f32 Y = 1.6f, RG = 8.0f, RS = 17.0f, RB = 30.0f;
    const int N = 24;
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, RB + 6.0f)) return;
    for (int k = 0; k < N; k++) {
        f32 a0 = 6.2831853f * k / N, a1 = 6.2831853f * (k + 1) / N;
        f32 w0 = 1.0f + 0.08f * sinf(a0 * 3.0f + 1.0f), w1 = 1.0f + 0.08f * sinf(a1 * 3.0f + 1.0f);
        f32 c0 = cosf(a0) * w0, s0 = sinf(a0) * w0, c1 = cosf(a1) * w1, s1 = sinf(a1) * w1;
        Vec3 g0 = v3(c0 * RG, Y + 0.25f, s0 * RG), g1 = v3(c1 * RG, Y + 0.25f, s1 * RG);
        Vec3 s0v = v3(c0 * RS, Y, s0 * RS), s1v = v3(c1 * RS, Y, s1 * RS);
        Vec3 b0 = v3(c0 * RB, -4.0f, s0 * RB), b1 = v3(c1 * RB, -4.0f, s1 * RB);
        { /* grass in the middle */
            Vec3 q[4] = {v3(0, Y + 0.35f, 0), g1, g0, g0};
            f32 uv[8] = {0, 0, g1.x / 16, g1.z / 16, g0.x / 16, g0.z / 16, g0.x / 16, g0.z / 16};
            u32 cc[4] = {0x8ab05a, 0x8ab05a, 0x8ab05a, 0x8ab05a};
            mb_texture(&mb, t_grass);
            mb_quad4(&mb, q, uv, cc);
            ctri(v3_add(M, q[0]), v3_add(M, q[1]), v3_add(M, q[2]), S_GRASS);
        }
        { /* the sand round it */
            Vec3 q[4] = {g0, g1, s1v, s0v};
            f32 uv[8] = {g0.x / 16, g0.z / 16, g1.x / 16, g1.z / 16, s1v.x / 16, s1v.z / 16, s0v.x / 16, s0v.z / 16};
            u32 cc[4] = {0xf0e0b0, 0xf0e0b0, 0xf0e0b0, 0xf0e0b0};
            mb_texture(&mb, t_sand);
            mb_quad4(&mb, q, uv, cc);
            cquad(v3_add(M, g0), v3_add(M, g1), v3_add(M, s1v), v3_add(M, s0v), S_GRASS);
        }
        { /* the beach down into the water */
            Vec3 q[4] = {s0v, s1v, b1, b0};
            f32 uv[8] = {s0v.x / 16, s0v.z / 16, s1v.x / 16, s1v.z / 16, b1.x / 16, b1.z / 16, b0.x / 16, b0.z / 16};
            u32 cc[4] = {0xd8cca0, 0xd8cca0, 0x9a9070, 0x9a9070};
            mb_texture(&mb, t_sand);
            mb_quad4(&mb, q, uv, cc);
            cquad(v3_add(M, s0v), v3_add(M, s1v), v3_add(M, b1), v3_add(M, b0), S_GRASS);
        }
    }
    Model *m = mb_finish(&mb, "ben gunn's island");
    if (m) add_inst(m, m4_translate(M), v3_add(M, v3(0, 2, 0)), RB + 4.0f);
    f32 lx = M.x - c.x, lz = M.z - c.z;
    if (g_npalms) place_model(g_palms[0], 0.75f, g_ic, lx + 2.0f, lz - 1.5f, Y + 0.3f, 0.7f, 1.0f, 1);
    /* Ben Gunn by the palm, facing east (towards the big island) */
    add_post(v3(M.x + 5.0f, Y + 0.5f, M.z + 2.0f), 1.0f, 0.0f, POST_GANG, 12 /* GROUP_PIRATES */, 0);
    post_fixed();
    g_w->posts[g_w->nposts - 1].pad |= 8;
    add_chest(v3(M.x - 5.0f, Y + 0.4f, M.z + 4.0f));
    add_wspot(v3(M.x - 3.0f, Y + 0.6f, M.z - 6.0f), WSPOT_BOW);
    if (g_w->npu_spot < 32) {
        g_w->pu_type[g_w->npu_spot] = 1; /* PU_JUMP */
        g_w->pu_spot[g_w->npu_spot++] = v3(M.x + 11.0f, Y + 0.6f, M.z - 7.0f);
    }
    if (plat_getenv("BRW_SITES")) LOG("ben gunn's island at %.0f %.0f (wspots %d, chests %d, pu %d)", M.x, M.z, g_w->nwspot, g_w->nchests, g_w->npu_spot);
}

static void mini_island(Vec3 c) {
    Vec3 M = v3(c.x + MINI_X * KS, 0, c.z);
    g_mini_c = M;
    g_w->dragon_home = v3(M.x + 82.0f, MINI_Y, M.z - 8.0f); /* round 39: the dragon stands east of the castle, for sale */
    g_w->dragon_yaw = 1.5707963f; /* (nose to -z: towards the road) */
    add_build(BUILD_DRAGON, v3(M.x + 82.0f, MINI_Y, M.z - 26.0f), 0.0f, v3(0, 0, 0), -1); /* its sign in front (DRAGE, 8 gold) */
    if (plat_getenv("BRW_SITES")) LOG("knights' island at %.0f %.0f", M.x, M.z);
    const f32 R2 = MINI_R + 22.0f, Y = MINI_Y;
    MeshBuilder mb;
    if (!mb_begin(&mb, g_a, R2 + 10.0f)) return;
    islet_ground(&mb, M, 0, Y);
    g_by = Y;
    king_castle(&mb, M, 0.0f, 1); /* gate on its -z side, towards the road */
    knight_house(&mb, M, -30.0f, 54.0f, -10.0f, 66.0f, 2, 0xC91A09);   /* behind the castle and out east on the grass (they stood */
    knight_house(&mb, M, 54.0f, -58.0f, 74.0f, -46.0f, 2, 0x0055BF);   /* squeezed against the road in front of the gate) */
    armor_smith(&mb, M, -91.0f, 37.0f); /* 16-12: the armour smith (the player moved it to world ~(-1149, 37), west of the castle) */
    Model *m = mb_finish(&mb, "knights' island");
    if (m) add_inst(m, m4_translate(M), v3_add(M, v3(0, 10, 0)), R2 + 20.0f);
    black_tower(v3(M.x + 72.0f, MINI_Y, M.z + 40.0f)); /* Basil's black tower, outside the castle (its own mesh: after this one) */
    if (g_w->npatrol < MAX_PATROL) { /* round 65: Basil the Batlord drives round his tower in his own car */
        int k = g_w->npatrol++;
        g_w->patrol_c[k] = v3(M.x + 72.0f, MINI_Y, M.z + 40.0f);
        g_w->patrol_r[k] = 27.0f;
        g_w->patrol_sq[k] = 0;
        g_w->patrol_grp[k] = 18;
    }
    if (g_w->npatrol < MAX_PATROL) { /* ... and the king in his car inside the castle yard: forward and back along the front of it */
        int k = g_w->npatrol++;
        g_w->patrol_c[k] = v3(M.x, MINI_Y, M.z - 24.0f);
        g_w->patrol_r[k] = 1.0f;
        g_w->patrol_sq[k] = -22.0f; /* (< 0: a straight line of this half length along x, driven forward and in reverse) */
        g_w->patrol_grp[k] = 11;
    }
    g_by = Y;
    static const f32 pines[][2] = {{-70, -20}, {-64, 30}, {-40, 70}, {0, 82}, {38, 80}, {100, 18}, {62, -30}, {60, -78}, {-62, -80}, {-85, 8}};
    for (int k = 0; k < (int)(sizeof pines / sizeof pines[0]); k++) lego_pine(M, pines[k][0], pines[k][1], 0.55f + 0.08f * (k % 3));
}
