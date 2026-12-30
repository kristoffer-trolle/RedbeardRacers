/* The cemetery on the grass between the houses and the south-east beach (the middle at CEM_X, CEM_Z): an iron fence with a gate in
 * the middle of every side, cobbled paths in a cross round a monument, headstones in rows, a mausoleum, dead trees and an open grave.
 * Everything follows the ground. Included by worldgen.c; its own hash, no rnd(): the rest of the island stays as it is. The
 * scattered palms, bushes and props are kept off it (cem_in, asked by user_cleared). */
#define CEM_X (-1321.0f)
#define CEM_Z 236.0f
#define CEM_HX 28.0f
#define CEM_HZ 25.0f
#define CEM_GATE 4.0f /* half a gate's width */
static int g_cem_on;
static f32 g_cem_path[2][4]; /* the pavements to the road and the promenade (world x, z of both ends): kept clear too */
static int cem_on_path(f32 wx, f32 wz, f32 margin) {
    for (int k = 0; k < 2; k++) {
        const f32 *q = g_cem_path[k];
        f32 sx = q[2] - q[0], sz = q[3] - q[1], l2 = sx * sx + sz * sz;
        if (l2 < 1.0f) continue;
        f32 t = CLAMP(((wx - q[0]) * sx + (wz - q[1]) * sz) / l2, 0.0f, 1.0f), dx = q[0] + sx * t - wx, dz = q[1] + sz * t - wz, r = CW_HW + MIN(margin, 2.5f);
        if (dx * dx + dz * dz < r * r) return 1;
    }
    return 0;
}
static int cem_in(f32 wx, f32 wz, f32 margin) {
    if (g_cem_on && cem_on_path(wx, wz, margin)) return 1;
    return g_cem_on && fabsf(wx - CEM_X) < CEM_HX + margin && fabsf(wz - CEM_Z) < CEM_HZ + margin;
}
static f32 cem_h(f32 x, f32 z) { return isl_h(CEM_X + x - g_ic.x, CEM_Z + z - g_ic.z); } /* (local to the middle; the height is the world's) */
static u32 g_cem_r;
static f32 cem_rnd(f32 lo, f32 hi) {
    g_cem_r = g_cem_r * 1664525u + 1013904223u;
    return lo + (hi - lo) * (f32)((g_cem_r >> 9) & 0x7fff) / 32767.0f;
}

/* a box / a quad through a matrix (a leaning stone, a branch) */
static void cem_quad(MeshBuilder *mb, const Mat4 *m, Vec3 a, Vec3 b, Vec3 c, Vec3 d, u32 rgb, f32 sh) {
    mb_quad(mb, m4_point(m, a), m4_point(m, b), m4_point(m, c), m4_point(m, d), rgb, sh);
}
static void cem_box(MeshBuilder *mb, const Mat4 *m, Vec3 n, Vec3 x, u32 rgb) {
    cem_quad(mb, m, v3(n.x, x.y, n.z), v3(n.x, x.y, x.z), v3(x.x, x.y, x.z), v3(x.x, x.y, n.z), rgb, 1.0f);
    cem_quad(mb, m, v3(x.x, n.y, n.z), v3(x.x, x.y, n.z), v3(x.x, x.y, x.z), v3(x.x, n.y, x.z), rgb, 0.85f);
    cem_quad(mb, m, v3(n.x, n.y, x.z), v3(n.x, x.y, x.z), v3(n.x, x.y, n.z), v3(n.x, n.y, n.z), rgb, 0.62f);
    cem_quad(mb, m, v3(x.x, n.y, x.z), v3(x.x, x.y, x.z), v3(n.x, x.y, x.z), v3(n.x, n.y, x.z), rgb, 0.78f);
    cem_quad(mb, m, v3(n.x, n.y, n.z), v3(n.x, x.y, n.z), v3(x.x, x.y, n.z), v3(x.x, n.y, n.z), rgb, 0.72f);
}
/* a skull on a stone's front (-z at zf): two eyes, a nose, teeth */
static void cem_skull(MeshBuilder *mb, const Mat4 *m, f32 y, f32 zf, f32 s) {
    const u32 W = 0xe6e4d8, K = 0x24242a;
    cem_box(mb, m, v3(-0.55f * s, y, zf - 0.08f), v3(0.55f * s, y + 0.8f * s, zf), W);
    cem_box(mb, m, v3(-0.33f * s, y - 0.32f * s, zf - 0.08f), v3(0.33f * s, y, zf), W);
    for (int k = -1; k <= 1; k += 2) cem_box(mb, m, v3((k * 0.26f - 0.13f) * s, y + 0.25f * s, zf - 0.12f), v3((k * 0.26f + 0.13f) * s, y + 0.53f * s, zf - 0.06f), K);
    cem_box(mb, m, v3(-0.06f * s, y + 0.04f * s, zf - 0.12f), v3(0.06f * s, y + 0.18f * s, zf - 0.06f), K);
    for (int k = -1; k <= 1; k++) cem_box(mb, m, v3((k * 0.2f - 0.03f) * s, y - 0.3f * s, zf - 0.12f), v3((k * 0.2f + 0.03f) * s, y - 0.06f * s, zf - 0.06f), K);
}

/* a headstone at (x, z), its front to -z (face 1) or +z (-1), its mound of earth in front of it */
static void cem_grave(MeshBuilder *mb, f32 x, f32 z, f32 face, int kind, int mound) {
    static const u32 k_grey[5] = {0x8f938c, 0x7b807b, 0xa3a39a, 0x6d7276, 0x989080};
    u32 c = k_grey[(int)cem_rnd(0, 4.99f)];
    f32 g = cem_h(x, z), roll = cem_rnd(-0.09f, 0.09f), lean = cem_rnd(-0.1f, 0.06f), w = cem_rnd(1.05f, 1.35f), h = cem_rnd(2.7f, 3.5f);
    /* x axis = face (turned round for -1), leaning a little to the side and back */
    Mat4 m = {{face, roll * face, 0, 0, -roll * face, 1, lean * face, 0, 0, -lean, face, 0, x, g, z, 1}};
    cem_box(mb, &m, v3(-w - 0.3f, -1.0f, -0.65f), v3(w + 0.3f, 0.35f, 0.65f), 0x5e635e); /* the foot */
    f32 top = h;
    if (kind == 0 || kind == 3) { /* round at the top (3: a skull on it) */
        const f32 T = 0.32f;
        f32 y0 = h - w;
        cem_box(mb, &m, v3(-w, 0.3f, -T), v3(w, y0, T), c);
        for (int k = 0; k < 6; k++) {
            f32 a0 = 3.14159f * k / 6, a1 = 3.14159f * (k + 1) / 6;
            Vec3 p0 = v3(w * cosf(a0), y0 + w * sinf(a0), 0), p1 = v3(w * cosf(a1), y0 + w * sinf(a1), 0);
            cem_quad(mb, &m, v3(p0.x, p0.y, -T), v3(p1.x, p1.y, -T), v3(p1.x, p1.y, T), v3(p0.x, p0.y, T), c, 0.95f);
            cem_quad(mb, &m, v3(p0.x, p0.y, T), v3(p1.x, p1.y, T), v3(p1.x, p1.y, -T), v3(p0.x, p0.y, -T), c, 0.95f); /* (either winding) */
            if (k < 3) { /* front and back: slices between the left and the right side */
                f32 xa = p0.x, xb = p1.x;
                cem_quad(mb, &m, v3(-xa, p0.y, -T), v3(-xb, p1.y, -T), v3(xb, p1.y, -T), v3(xa, p0.y, -T), c, 0.72f);
                cem_quad(mb, &m, v3(xa, p0.y, T), v3(xb, p1.y, T), v3(-xb, p1.y, T), v3(-xa, p0.y, T), c, 0.78f);
            }
        }
        if (kind == 3) cem_skull(mb, &m, h - w - 0.15f, -T, 0.95f);
        else for (int k = 0; k < 3; k++) cem_box(mb, &m, v3(-w * 0.6f, h - w - 0.1f - k * 0.45f, -T - 0.05f), v3(w * (k == 2 ? 0.2f : 0.6f), h - w + 0.05f - k * 0.45f, -T), 0x4c504c);
    } else if (kind == 1) { /* a cross */
        top = h + 0.7f;
        cem_box(mb, &m, v3(-0.34f, 0.3f, -0.28f), v3(0.34f, top, 0.28f), c);
        cem_box(mb, &m, v3(-1.25f, top - 1.55f, -0.27f), v3(1.25f, top - 0.9f, 0.27f), c);
    } else if (kind == 2) { /* square, a wider cap */
        cem_box(mb, &m, v3(-w, 0.3f, -0.34f), v3(w, h - 0.5f, 0.34f), c);
        cem_box(mb, &m, v3(-w - 0.2f, h - 0.5f, -0.5f), v3(w + 0.2f, h - 0.15f, 0.5f), 0x6d7276);
        for (int k = 0; k < 3; k++) cem_box(mb, &m, v3(-w * 0.65f, h - 1.15f - k * 0.45f, -0.39f), v3(w * (k == 1 ? 0.65f : 0.3f), h - 1.0f - k * 0.45f, -0.34f), 0x4c504c);
    } else { /* an obelisk */
        top = h + 1.4f;
        cem_box(mb, &m, v3(-0.75f, 0.3f, -0.6f), v3(0.75f, 1.0f, 0.6f), c);
        cem_box(mb, &m, v3(-0.48f, 1.0f, -0.42f), v3(0.48f, top - 0.6f, 0.42f), c);
        cem_box(mb, &m, v3(-0.26f, top - 0.6f, -0.22f), v3(0.26f, top, 0.22f), c);
    }
    f32 hw = kind == 1 || kind == 4 ? 0.9f : w;
    cbox(v3(CEM_X + x - hw, g - 1.0f, CEM_Z + z - 0.6f), v3(CEM_X + x + hw, g + top, CEM_Z + z + 0.6f));
    if (!mound) return;
    f32 gz = z - face * 2.7f, gy = cem_h(x, gz); /* the earth over it, a flower or two */
    { /* (a long heap: a ridge, sloping all round) */
        Vec3 b[4] = {v3(x - 1.3f, gy - 0.6f, gz - 2.1f), v3(x + 1.3f, gy - 0.6f, gz - 2.1f), v3(x + 1.3f, gy - 0.6f, gz + 2.1f), v3(x - 1.3f, gy - 0.6f, gz + 2.1f)};
        Vec3 t[4] = {v3(x - 0.6f, gy + 0.42f, gz - 1.3f), v3(x + 0.6f, gy + 0.42f, gz - 1.3f), v3(x + 0.6f, gy + 0.42f, gz + 1.3f), v3(x - 0.6f, gy + 0.42f, gz + 1.3f)};
        static const f32 sh[4] = {0.95f, 0.88f, 0.8f, 0.72f};
        for (int q = 0; q < 4; q++) mb_quad(mb, b[q], t[q], t[(q + 1) & 3], b[(q + 1) & 3], 0x6a4c30, sh[q]);
        mb_quad(mb, t[0], t[3], t[2], t[1], 0x6a4c30, 1.0f);
    }
    if (mound == 2) {
        static const u32 k_fl[4] = {0xA8261C, 0xD9A52B, 0xE8E6DC, 0x8A5A98};
        for (int k = 0; k < 3; k++) {
            f32 fx = x - 0.5f + k * 0.5f, fz = gz + face * 1.0f;
            mb_box(mb, v3(fx - 0.05f, gy + 0.4f, fz - 0.05f), v3(fx + 0.05f, gy + 0.85f, fz + 0.05f), 0x2f8a3a);
            sh_ball(mb, v3(fx, gy + 0.95f, fz), 0.2f, 0.14f, 6, k_fl[(int)cem_rnd(0, 3.99f)]);
        }
    }
}

static void cem_branch(MeshBuilder *mb, Vec3 a, Vec3 b, f32 r) { /* a round branch from a to b, thinner outwards */
    rod(mb, a, b, r * 1.25f, r * 0.8f, r > 0.3f ? 7 : 5, 0x4a3c34);
}
static void cem_tree(MeshBuilder *mb, f32 x, f32 z) { /* a dead tree: a bent trunk, bare branches, a crow */
    f32 g = cem_h(x, z), a0 = cem_rnd(0, 6.28f);
    Vec3 p = v3(x, g - 1.0f, z), q = v3(x + 0.5f * cosf(a0), g + 5.5f, z + 0.5f * sinf(a0)), t = v3(x - 0.8f * cosf(a0), g + 10.5f, z - 0.8f * sinf(a0));
    cem_branch(mb, p, q, 0.62f), cem_branch(mb, q, t, 0.42f);
    for (int k = 0; k < 5; k++) {
        f32 an = a0 + k * 1.35f, y = 4.6f + k * 1.15f, l = 4.2f - k * 0.45f;
        Vec3 s = v3_lerp(q, t, CLAMP((y - 5.5f) / 5.0f, 0.0f, 1.0f));
        s.y = g + y;
        Vec3 e = v3(s.x + cosf(an) * l, s.y + 1.6f, s.z + sinf(an) * l), f = v3(e.x + cosf(an + 0.7f) * 1.7f, e.y + 1.8f, e.z + sinf(an + 0.7f) * 1.7f);
        cem_branch(mb, s, e, 0.22f), cem_branch(mb, e, f, 0.13f);
        if (k == 1) { /* the crow */
            sh_ball(mb, v3(e.x, e.y + 0.5f, e.z), 0.34f, 0.3f, 7, 0x232325), sh_ball(mb, v3(e.x, e.y + 0.86f, e.z + 0.4f), 0.22f, 0.22f, 6, 0x232325);
            rod(mb, v3(e.x, e.y + 0.85f, e.z + 0.55f), v3(e.x, e.y + 0.8f, e.z + 0.95f), 0.08f, 0.01f, 4, 0xD9A52B);
            rod(mb, v3(e.x, e.y + 0.5f, e.z - 0.2f), v3(e.x, e.y + 0.35f, e.z - 0.8f), 0.2f, 0.06f, 4, 0x1B1B1B); /* the tail */
        }
    }
    cbox(v3(CEM_X + x - 0.7f, g - 1.0f, CEM_Z + z - 0.7f), v3(CEM_X + x + 0.7f, g + 8.0f, CEM_Z + z + 0.7f));
}

static void cem_fence(MeshBuilder *mb) { /* spiked iron bars between stone posts, a gate in the middle of every side */
    const u32 IRON = 0x24262c, STONE = 0x8a8e88;
    for (int sd = 0; sd < 4; sd++) {
        int ax = sd < 2; /* along x (the sides at -z, +z) */
        f32 half = ax ? CEM_HX : CEM_HZ, off = (sd & 1) ? (ax ? CEM_HZ : CEM_HX) : -(ax ? CEM_HZ : CEM_HX);
#define CEM_P(u_, y_, v_) (ax ? v3((u_), (y_), off + (v_)) : v3(off + (v_), (y_), (u_)))
#define CEM_BOX(u0, u1, y0, y1, r, c) do { Vec3 a_ = CEM_P(u0, y0, -(r)), b_ = CEM_P(u1, y1, r); mb_box(mb, a_, b_, c); } while (0)
        for (int hs = -1; hs <= 1; hs += 2) { /* from the gate out to the corner */
            const int N = 3;
            f32 L = (half - CEM_GATE) / N;
            for (int k = 0; k <= N; k++) {
                f32 u = hs * (CEM_GATE + k * L), g = ax ? cem_h(u, off) : cem_h(off, u);
                f32 r = k == 0 ? 0.95f : 0.6f, h = k == 0 ? 7.2f : 4.6f;
                if (k < N || ax) { /* (a corner belongs to two sides: once) */
                    CEM_BOX(u - r, u + r, g - 1.5f, g + h, r, STONE);
                    CEM_BOX(u - r - 0.2f, u + r + 0.2f, g + h, g + h + 0.4f, r + 0.2f, 0x6d7276);
                    Vec3 p0 = CEM_P(u - r, g - 1.5f, -r), p1 = CEM_P(u + r, g + h, r), c = v3(CEM_X, 0, CEM_Z);
                    cbox(v3_add(p0, c), v3_add(p1, c));
                    if (k == 0) { /* a skull on every gate post, looking out */
                        f32 out = (sd & 1) ? 1.0f : -1.0f;
                        Vec3 q = CEM_P(u, g + h + 0.75f, 0);
                        Mat4 m = ax ? (Mat4){{-out, 0, 0, 0, 0, 1, 0, 0, 0, 0, -out, 0, q.x, q.y, q.z, 1}} : (Mat4){{0, 0, out, 0, 0, 1, 0, 0, -out, 0, 0, 0, q.x, q.y, q.z, 1}};
                        cem_box(mb, &m, v3(-0.7f, 0, -0.5f), v3(0.7f, 1.05f, 0.6f), 0xe6e4d8);
                        cem_skull(mb, &m, 0.0f, -0.5f, 1.25f);
                    }
                }
                if (k == N) break;
                f32 u1 = hs * (CEM_GATE + (k + 1) * L), g1 = ax ? cem_h(u1, off) : cem_h(off, u1);
                f32 a = MIN(u, u1), b = MAX(u, u1), ga = u < u1 ? g : g1, gb = u < u1 ? g1 : g;
                for (int q = 0; q < 2; q++) { /* two rails, sloping with the ground */
                    f32 y = q ? 3.3f : 0.8f;
                    Vec3 p0 = CEM_P(a, ga + y, -0.09f), p1 = CEM_P(b, gb + y, -0.09f), n = CEM_P(a, ga + y, 0.09f), m1 = CEM_P(b, gb + y, 0.09f), up = v3(0, 0.22f, 0);
                    mb_quad(mb, p0, v3_add(p0, up), v3_add(p1, up), p1, IRON, 0.8f), mb_quad(mb, p1, v3_add(p1, up), v3_add(p0, up), p0, IRON, 0.8f);
                    mb_quad(mb, n, v3_add(n, up), v3_add(m1, up), m1, IRON, 0.9f), mb_quad(mb, m1, v3_add(m1, up), v3_add(n, up), n, IRON, 0.9f);
                }
                int nb = (int)((b - a) / 1.25f);
                for (int q = 1; q < nb; q++) { /* the bars (a flat blade each way: thin enough), a gold spike on each */
                    f32 t = (f32)q / nb, uu = a + (b - a) * t, gg = ga + (gb - ga) * t;
                    CEM_BOX(uu - 0.09f, uu + 0.09f, gg - 0.3f, gg + 3.9f, 0.09f, IRON);
                }
                Vec3 c0 = CEM_P(a, MIN(ga, gb) - 1.0f, -0.25f), c1 = CEM_P(b, MAX(ga, gb) + 4.0f, 0.25f), cc = v3(CEM_X, 0, CEM_Z);
                cbox(v3_add(c0, cc), v3_add(c1, cc));
            }
        }
#undef CEM_BOX
#undef CEM_P
    }
}

static void cem_mausoleum(MeshBuilder *mb, f32 x, f32 z) { /* a little stone house, two pillars, its iron door to -z */
    f32 g = MAX(MAX(cem_h(x - 5, z - 5), cem_h(x + 5, z - 5)), cem_h(x, z)), lo = MIN(MIN(cem_h(x + 5, z + 5), cem_h(x + 5, z - 5)), cem_h(x - 5, z + 5)) - 1.0f;
    const u32 S1 = 0xb0b2a8, S2 = 0x8a8e88;
    f32 b = g + 0.5f;
    tbox(mb, art_tex(ART_W_STONE), v3(x - 5.2f, lo, z - 6.2f), v3(x + 5.2f, b, z + 4.8f), S2, 5.0f);
    tbox(mb, art_tex(ART_W_STONE), v3(x - 4.4f, b, z - 3.6f), v3(x + 4.4f, b + 7.0f, z + 4.2f), S1, 5.0f);
    mb_texture(mb, 0);
    mb_box(mb, v3(x - 5.0f, b + 7.0f, z - 6.0f), v3(x + 5.0f, b + 7.7f, z + 4.7f), S2);
    for (int k = -1; k <= 1; k += 2) {
        turned_at(mb, v3(x + k * 3.7f, b, z - 5.05f), 8, 0.72f, 0.72f, 0.4f, S2, 1), turned_at(mb, v3(x + k * 3.7f, b + 0.4f, z - 5.05f), 8, 0.54f, 0.44f, 6.1f, S1, 0);
        turned_at(mb, v3(x + k * 3.7f, b + 6.5f, z - 5.05f), 8, 0.44f, 0.75f, 0.5f, S2, 0);
        cbox(v3(CEM_X + x + k * 3.7f - 0.55f, b, CEM_Z + z - 5.6f), v3(CEM_X + x + k * 3.7f + 0.55f, b + 7.0f, CEM_Z + z - 4.5f));
    }
    { /* the roof: two slopes, the gables */
        f32 y0 = b + 7.7f, y1 = b + 10.6f, zf = z - 6.0f, zb = z + 4.7f;
        mb_quad(mb, v3(x - 5.2f, y0, zf), v3(x - 5.2f, y0, zb), v3(x, y1, zb), v3(x, y1, zf), 0x5c6468, 0.8f);
        mb_quad(mb, v3(x, y1, zf), v3(x, y1, zb), v3(x + 5.2f, y0, zb), v3(x + 5.2f, y0, zf), 0x5c6468, 1.0f);
        f32 uv[6] = {0};
        u32 c[3] = {S1, S1, S1};
        Vec3 f[3] = {v3(x - 5.0f, y0, zf), v3(x, y1, zf), v3(x + 5.0f, y0, zf)}, r[3] = {v3(x + 5.0f, y0, zb), v3(x, y1, zb), v3(x - 5.0f, y0, zb)};
        mb_tri(mb, f, uv, c), mb_tri(mb, r, uv, c);
        Mat4 m = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, 0, z, 1}};
        cem_skull(mb, &m, y0 + 0.75f, -6.0f, 1.3f);
    }
    mb_box(mb, v3(x - 1.7f, b, z - 3.75f), v3(x + 1.7f, b + 5.2f, z - 3.6f), 0x3a4a44); /* the door, its bars */
    for (int k = 0; k < 4; k++) rod(mb, v3(x - 1.25f + k * 0.8f, b + 0.4f, z - 3.8f), v3(x - 1.25f + k * 0.8f, b + 4.8f, z - 3.8f), 0.09f, 0.09f, 5, 0x1c2422);
    cbox(v3(CEM_X + x - 5.2f, lo, CEM_Z + z - 6.2f), v3(CEM_X + x + 5.2f, b, CEM_Z + z + 4.8f));
    cbox(v3(CEM_X + x - 4.4f, b, CEM_Z + z - 3.6f), v3(CEM_X + x + 4.4f, b + 7.7f, CEM_Z + z + 4.2f));
    if (g_w->nflamp < (int)(sizeof g_w->flamp / sizeof *g_w->flamp)) { /* a lamp over the door at night */
        g_w->flamp[g_w->nflamp] = v3(CEM_X + x, b + 6.2f, CEM_Z + z - 4.0f);
        g_w->flamp_pool[g_w->nflamp++] = v3(CEM_X + x, b, CEM_Z + z - 6.5f);
    }
}

/* the road north of the cemetery: the sample its path goes to (-1: none) */
static int cem_road(void) {
    f32 gx = CEM_X, gz = CEM_Z - CEM_HZ, bd = 230.0f * 230.0f;
    int b = -1;
    for (int p = 0; p < g_npath; p++) {
        f32 dx = g_ic.x + g_path[p].x - gx, dz = g_ic.z + g_path[p].z - gz, d = dx * dx + dz * dz;
        if (!g_path[p].tunnel && !g_path[p].board && fabsf(dx) < 14.0f && dz < -10.0f && d < bd) bd = d, b = p; /* (straight north, between the houses) */
    }
    return b;
}
/* (before the ground is final) the bank between that road and the houses: a gentle slope where the path comes down */
#define CEM_SLOPE 46.0f
static void cem_grade(void) {
    int b = cem_road();
    if (b < 0) return;
    f32 rx = g_path[b].x, rz = g_path[b].z, dx = CEM_X - g_ic.x - rx, dz = CEM_Z - CEM_HZ - g_ic.z - rz, l = sqrtf(dx * dx + dz * dz) + 1e-3f, r0 = ROAD_HW - 2.0f, r1 = ROAD_HW + CEM_SLOPE;
    if (l < r1 + 10.0f) return;
    dx /= l, dz /= l;
    if (plat_getenv("BRW_SITES")) for (f32 t = 14.0f; t < r1 + 20.0f; t += 6.0f) LOG("cemetery slope: %.0f from the road %.1f high (road %.1f)", t, isl_h(rx + dx * t, rz + dz * t), g_path[b].h);
    rx -= dz * 8.0f, rz += dx * 8.0f; /* (wider towards the gun shop: the petrol station's yard is on the other side) */
    grade(rx + dx * r0, rz + dz * r0, rx + dx * r1, rz + dz * r1, 17.0f, 10.0f);
}

static void cemetery(void) {
    MeshBuilder mb;
    g_cem_r = 0x6d0b1u;
    { /* the paths: a cross with a square round the monument, and from every gate on to the nearest path outside */
        Vec3 o = v3(CEM_X - g_ic.x, 0, CEM_Z - g_ic.z), to[4];
        static const f32 dir[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
        for (int k = 0; k < 4; k++) {
            f32 gx = CEM_X + dir[k][0] * CEM_HX, gz = CEM_Z + dir[k][1] * CEM_HZ, bd = 42.0f;
            to[k] = v3(gx + dir[k][0] * 5.0f, 0, gz + dir[k][1] * 5.0f);
            for (int i = 0; i < g_w->nwalk; i++) {
                f32 dx = g_w->walk[i].x - gx, dz = g_w->walk[i].z - gz, d = sqrtf(dx * dx + dz * dz) + 1e-3f;
                if (d < bd && (dx * dir[k][0] + dz * dir[k][1]) / d > 0.6f && fabsf(g_w->walk[i].y - cem_h(gx - CEM_X, gz - CEM_Z)) < 6.0f) bd = d, to[k] = g_w->walk[i];
            }
        }
        memset(g_cem_path, 0, sizeof g_cem_path);
        { /* the north gate: a pavement to the road by the pirates' base; the east gate: to the promenade by the beach */
            f32 gx = CEM_X, gz = CEM_Z - CEM_HZ, bd;
            int b = cem_road();
            if (b >= 0) {
                f32 l = sqrtf(v3_dist2_xz(v3(g_ic.x + g_path[b].x, 0, g_ic.z + g_path[b].z), v3(gx, 0, gz))), rx = g_ic.x + g_path[b].x, rz = g_ic.z + g_path[b].z, t = (ROAD_HW - 1.0f) / l;
                to[0] = v3(rx + (gx - rx) * t, 0, rz + (gz - rz) * t);
            }
            gx = CEM_X + CEM_HX, gz = CEM_Z, bd = 90.0f * 90.0f, b = -1;
            for (int p = 0; p < g_ncw; p++) {
                f32 dx = g_ic.x + g_cw[p].x - gx, dz = g_ic.z + g_cw[p].z - gz, d = dx * dx + dz * dz;
                if (g_cw[p].y > -999.0f && dx > 4.0f && d < bd) bd = d, b = p;
            }
            if (b >= 0) to[3] = v3(g_ic.x + g_cw[b].x, 0, g_ic.z + g_cw[b].z);
            for (int k = 0; k < 2; k++) {
                int q = k ? 3 : 0;
                g_cem_path[k][0] = CEM_X + dir[q][0] * CEM_HX, g_cem_path[k][1] = CEM_Z + dir[q][1] * CEM_HZ, g_cem_path[k][2] = to[q].x, g_cem_path[k][3] = to[q].z;
            }
        }
        if (!mb_begin(&mb, g_a, 250.0f)) return;
        f32 reach = 40.0f;
        int nfp = g_nfp; /* (not kept in the list of paths: it would change what the scattering does elsewhere) */
        for (int k = 0; k < 4; k++) {
            f32 gx = dir[k][0] * CEM_HX, gz = dir[k][1] * CEM_HZ;
            footpath(&mb, o, to[k].x - g_ic.x, to[k].z - g_ic.z, o.x + gx, o.z + gz);
            reach = MAX(reach, sqrtf((to[k].x - CEM_X) * (to[k].x - CEM_X) + (to[k].z - CEM_Z) * (to[k].z - CEM_Z)) + 6.0f);
            g_w->walk_brk[g_w->nwalk - 1] = 0; /* (on through the gate) */
            footpath(&mb, o, o.x + gx, o.z + gz, o.x + dir[k][0] * 5.0f, o.z + dir[k][1] * 5.0f);
            if (plat_getenv("BRW_SITES")) LOG("cemetery: gate %d at %.0f %.0f, path to %.0f %.0f", k, CEM_X + gx, CEM_Z + gz, to[k].x, to[k].z);
        }
        static const f32 cn[5][2] = {{-5, -5}, {5, -5}, {5, 5}, {-5, 5}, {-5, -5}};
        for (int k = 0; k < 4; k++) footpath(&mb, o, o.x + cn[k][0], o.z + cn[k][1], o.x + cn[k + 1][0], o.z + cn[k + 1][1]);
        g_nfp = nfp;
        Model *m = mb_finish(&mb, "cemetery paths");
        if (m) add_inst(m, m4_translate(v3(CEM_X, 0, CEM_Z)), v3(CEM_X, cem_h(0, 0), CEM_Z), reach);
    }
    for (int k = 0; k < 4; k++) { /* street lamps by the crossing (before it is cleared) */
        f32 x = (k & 1) ? 8.2f : -8.2f, z = (k & 2) ? 8.2f : -8.2f, by = g_by;
        if (k == 1 || k == 2) continue;
        g_by = cem_h(x, z);
        town_lamp(v3(CEM_X, 0, CEM_Z), x, z);
        g_by = by;
    }
    g_cem_on = 1;
    if (!mb_begin(&mb, g_a, 60.0f)) return;
    cem_fence(&mb);
    int n = 0;
    g_w->ngrave = 0;
    g_w->cem_c = v3(CEM_X, cem_h(0, 0), CEM_Z);
    for (int qx = -1; qx <= 1; qx += 2)
        for (int qz = -1; qz <= 1; qz += 2)
            for (int i = 0; i < 2; i++)
                for (int j = 0; j < 2; j++) { /* few and well apart: each one is a place to stand at (World.grave) */
                    f32 x = qx * (10.5f + i * 9.0f), z = qz * (8.8f + j * 9.6f) + (qz > 0 ? 3.4f : 0.8f);
                    if (qx > 0 && qz > 0 && j == 1) continue;           /* the mausoleum */
                    if (qx < 0 && qz > 0 && i == 0 && j == 1) continue; /* a dead tree */
                    int kind = (int)cem_rnd(0, 6.99f);
                    int open = qx < 0 && qz > 0 && i == 1 && j == 1;
                    cem_grave(&mb, x + cem_rnd(-0.25f, 0.25f), z, 1.0f, kind >= 5 ? 0 : kind, open ? 0 : 1 + (cem_rnd(0, 1) < 0.35f));
                    n++;
                    if (!open && g_w->ngrave < (int)(sizeof g_w->grave / sizeof *g_w->grave)) g_w->grave_hw[g_w->ngrave] = kind == 1 || kind == 4 ? 0.4f : 0.95f, g_w->grave[g_w->ngrave++] = v3(CEM_X + x, cem_h(x, z), CEM_Z + z);
                    if (open) { /* an open grave: a dark hole in a rim of planks, the earth beside it, a spade in it */
                        f32 gz = z - 2.9f, g = cem_h(x, gz);
                        mb_box(&mb, v3(x - 1.4f, g - 0.6f, gz - 2.1f), v3(x + 1.4f, g + 0.2f, gz + 2.1f), 0x6a4c30);
                        mb_box(&mb, v3(x - 1.1f, g, gz - 1.8f), v3(x + 1.1f, g + 0.24f, gz + 1.8f), 0x0c0a0a);
                        mb_box(&mb, v3(x + 1.6f, g - 0.5f, gz - 1.5f), v3(x + 3.0f, g + 0.7f, gz + 1.5f), 0x5a4028);
                        mb_box(&mb, v3(x + 1.9f, g + 0.7f, gz - 0.9f), v3(x + 2.7f, g + 1.2f, gz + 0.8f), 0x6a4c30);
                        cem_branch(&mb, v3(x + 2.3f, g + 0.9f, gz), v3(x + 2.0f, g + 4.0f, gz + 0.5f), 0.1f);
                        mb_box(&mb, v3(x + 1.6f, g + 3.95f, gz + 0.4f), v3(x + 2.4f, g + 4.15f, gz + 0.6f), 0x4a3c34);
                    }
                }
    cem_mausoleum(&mb, 17.0f, 17.0f);
    cem_tree(&mb, -23.5f, -20.5f), cem_tree(&mb, 23.5f, -20.5f), cem_tree(&mb, -7.0f, 21.0f);
    { /* the monument where the paths meet: three steps, a pillar with an anchor on it, skulls on two sides */
        f32 g = cem_h(0, 0);
        for (int k = 0; k < 3; k++) mb_box(&mb, v3(-2.7f + k * 0.6f, g - 1.0f, -2.7f + k * 0.6f), v3(2.7f - k * 0.6f, g + 0.5f + k * 0.5f, 2.7f - k * 0.6f), k & 1 ? 0x7b807b : 0x989c94);
        mb_box(&mb, v3(-1.1f, g + 1.5f, -1.1f), v3(1.1f, g + 6.0f, 1.1f), 0xa3a39a);
        mb_box(&mb, v3(-1.4f, g + 6.0f, -1.4f), v3(1.4f, g + 6.5f, 1.4f), 0x7b807b);
        Mat4 m = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, g, 0, 1}}, r = {{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, g, 0, 1}};
        cem_skull(&mb, &m, 3.6f, -1.1f, 1.5f), cem_skull(&mb, &r, 3.6f, -1.1f, 1.5f);
        const u32 A = 0x3a3e46; /* the anchor */
        mb_box(&mb, v3(-0.22f, g + 6.5f, -0.22f), v3(0.22f, g + 11.0f, 0.22f), A);
        mb_box(&mb, v3(-1.2f, g + 9.9f, -0.2f), v3(1.2f, g + 10.3f, 0.2f), A);
        mb_box(&mb, v3(-0.5f, g + 11.0f, -0.2f), v3(0.5f, g + 11.35f, 0.2f), A);
        cem_branch(&mb, v3(0, g + 6.8f, 0), v3(1.9f, g + 8.0f, 0), 0.24f), cem_branch(&mb, v3(0, g + 6.8f, 0), v3(-1.9f, g + 8.0f, 0), 0.24f);
        cbox(v3(CEM_X - 2.1f, g - 1.0f, CEM_Z - 2.1f), v3(CEM_X + 2.1f, g + 1.5f, CEM_Z + 2.1f));
        cbox(v3(CEM_X - 1.2f, g + 1.5f, CEM_Z - 1.2f), v3(CEM_X + 1.2f, g + 6.5f, CEM_Z + 1.2f));
    }
    int nt = mb.ni / 3;
    Model *m = mb_finish(&mb, "cemetery");
    if (m) add_inst(m, m4_translate(v3(CEM_X, 0, CEM_Z)), v3(CEM_X, cem_h(0, 0) + 4.0f, CEM_Z), 42.0f);
    LOG("cemetery: %d graves, %d triangles", n, nt);
}
