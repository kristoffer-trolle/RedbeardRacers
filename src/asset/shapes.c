/* Round and slanted shapes - see shapes.h */
#include "shapes.h"
#include <math.h>

#define TAU 6.2831853f

void sh_rod(MeshBuilder *mb, Vec3 a, Vec3 b, f32 r0, f32 r1, int n, u32 rgb, int caps) {
    Vec3 d = v3_norm(v3_sub(b, a)), s = v3_norm(v3_cross(d, fabsf(d.y) > 0.9f ? v3(1, 0, 0) : v3(0, 1, 0))), u = v3_cross(s, d);
    for (int k = 0; k < n; k++) {
        f32 a0 = TAU * (f32)k / (f32)n, a1 = TAU * (f32)(k + 1) / (f32)n;
        Vec3 p = v3_add(v3_scale(u, cosf(a0)), v3_scale(s, sinf(a0))), q = v3_add(v3_scale(u, cosf(a1)), v3_scale(s, sinf(a1)));
        f32 sh = 0.78f + 0.1f * (p.y + q.y);
        mb_quad(mb, v3_add(a, v3_scale(p, r0)), v3_add(b, v3_scale(p, r1)), v3_add(b, v3_scale(q, r1)), v3_add(a, v3_scale(q, r0)), rgb, sh);
        if (r1 > 0.01f) mb_quad(mb, b, v3_add(b, v3_scale(q, r1)), v3_add(b, v3_scale(p, r1)), b, rgb, sh * 0.85f);
        if (caps && r0 > 0.01f) mb_quad(mb, a, v3_add(a, v3_scale(p, r0)), v3_add(a, v3_scale(q, r0)), a, rgb, sh * 0.8f);
    }
}
void sh_turn(MeshBuilder *mb, Vec3 p, int n, f32 r0, f32 r1, f32 h, u32 rgb, int lid) {
    for (int k = 0; k < n; k++) {
        f32 a0 = TAU * (f32)k / (f32)n, a1 = TAU * (f32)(k + 1) / (f32)n, am = (a0 + a1) * 0.5f;
        Vec3 c0 = v3(cosf(a0), 0, sinf(a0)), c1 = v3(cosf(a1), 0, sinf(a1)), t = v3(p.x, p.y + h, p.z);
        mb_quad(mb, v3_add(p, v3_scale(c0, r0)), v3_add(t, v3_scale(c0, r1)), v3_add(t, v3_scale(c1, r1)), v3_add(p, v3_scale(c1, r0)), rgb,
                0.76f + 0.1f * cosf(am) - 0.09f * sinf(am));
        if (lid) mb_quad(mb, t, v3_add(t, v3_scale(c1, r1)), v3_add(t, v3_scale(c0, r1)), t, rgb, 1.0f);
    }
}
void sh_ball(MeshBuilder *mb, Vec3 c, f32 r, f32 ry, int n, u32 rgb) {
    const int m = n > 8 ? 5 : 4;
    for (int j = 0; j < m; j++)
        for (int k = 0; k < n; k++) {
            f32 e0 = -1.5707963f + 3.1415927f * (f32)j / (f32)m, e1 = -1.5707963f + 3.1415927f * (f32)(j + 1) / (f32)m;
            f32 a0 = TAU * (f32)k / (f32)n, a1 = TAU * (f32)(k + 1) / (f32)n;
            Vec3 p[4] = {v3(cosf(e0) * cosf(a0), sinf(e0), cosf(e0) * sinf(a0)), v3(cosf(e1) * cosf(a0), sinf(e1), cosf(e1) * sinf(a0)),
                         v3(cosf(e1) * cosf(a1), sinf(e1), cosf(e1) * sinf(a1)), v3(cosf(e0) * cosf(a1), sinf(e0), cosf(e0) * sinf(a1))};
            for (int q = 0; q < 4; q++) p[q] = v3(c.x + p[q].x * r, c.y + p[q].y * ry, c.z + p[q].z * r);
            mb_quad(mb, p[0], p[1], p[2], p[3], rgb, 0.8f + 0.2f * sinf((e0 + e1) * 0.5f) + 0.05f * cosf(a0));
        }
}
void sh_prof(MeshBuilder *mb, const f32 (*xy)[2], int n, f32 z0, f32 z1, u32 rgb, int flat) {
#define PT(i, z) (flat ? v3(xy[i][0], (z), -xy[i][1]) : v3(xy[i][0], xy[i][1], (z)))
    for (int k = 1; k + 1 < n; k += 2) {
        int e = k + 2 < n ? k + 2 : k + 1; /* (two triangles at a time) */
        mb_quad(mb, PT(0, z1), PT(k, z1), PT(k + 1, z1), PT(e, z1), rgb, flat ? 1.0f : 0.82f);
        mb_quad(mb, PT(e, z0), PT(k + 1, z0), PT(k, z0), PT(0, z0), rgb, flat ? 0.6f : 0.9f);
    }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        f32 dx = xy[j][0] - xy[i][0], dy = xy[j][1] - xy[i][1], l = sqrtf(dx * dx + dy * dy) + 1e-6f;
        mb_quad(mb, PT(i, z0), PT(j, z0), PT(j, z1), PT(i, z1), rgb, flat ? 0.78f : 0.8f - 0.2f * dx / l);
    }
#undef PT
}
void sh_grip(MeshBuilder *mb, f32 y, f32 w, u32 rgb) {
    const f32 g[5][2] = {{0.18f, y}, {-0.3f, y}, {-0.46f, y - 0.62f}, {-0.36f, y - 0.78f}, {0.0f, y - 0.72f}};
    sh_prof(mb, g, 5, -w, w, rgb, 0);
}
void sh_barrels(MeshBuilder *mb, f32 x0, f32 x1, f32 y, f32 r, f32 thick, f32 a, f32 b) {
    for (int k = 0; k < 6; k++) {
        f32 an = (f32)k * 1.0471976f, dy = sinf(an) * r, dz = cosf(an) * r;
        sh_rod(mb, v3(x0, y + dy, dz), v3(x1, y + dy, dz), thick, thick, 5, 0x5C6064, 0);
    }
    sh_rod(mb, v3(a, y, 0), v3(a + 0.18f, y, 0), r + thick * 1.4f, r + thick * 1.4f, 9, 0x2E3032, 1);
    sh_rod(mb, v3(b, y, 0), v3(b + 0.18f, y, 0), r + thick * 1.4f, r + thick * 1.4f, 9, 0x2E3032, 1);
}
void sh_burger(MeshBuilder *mb, Vec3 p, f32 r) {
#define AT(h) v3(p.x, p.y + (h) * r, p.z)
    sh_turn(mb, AT(0), 10, r * 0.88f, r, r * 0.3f, 0xC98A42, 0);
    sh_turn(mb, AT(0.3f), 10, r * 1.05f, r * 1.05f, r * 0.24f, 0x5A3820, 1);
    { /* the cheese: a square slice, its corners hanging out */
        Vec3 c = AT(0.56f), q[4] = {v3(c.x - r * 1.25f, c.y - r * 0.12f, c.z), v3(c.x, c.y - r * 0.12f, c.z + r * 1.25f), v3(c.x + r * 1.25f, c.y - r * 0.12f, c.z), v3(c.x, c.y - r * 0.12f, c.z - r * 1.25f)};
        Vec3 t = v3(c.x, c.y + r * 0.12f, c.z);
        for (int k = 0; k < 4; k++) mb_quad(mb, t, q[k], q[(k + 1) & 3], t, 0xD9A52B, 1.0f);
    }
    for (int k = 0; k < 10; k++) { /* lettuce, its edge up and down */
        f32 a0 = TAU * (f32)k / 10.0f, a1 = TAU * (f32)(k + 1) / 10.0f, w0 = (k & 1) ? 0.1f : -0.08f;
        Vec3 c = AT(0.72f);
        mb_quad(mb, c, v3(c.x + cosf(a1) * r * 1.2f, c.y - w0 * r, c.z + sinf(a1) * r * 1.2f), v3(c.x + cosf(a0) * r * 1.2f, c.y + w0 * r, c.z + sinf(a0) * r * 1.2f), c, 0x4E8038, (k & 1) ? 1.0f : 0.86f);
    }
    sh_turn(mb, AT(0.68f), 10, r * 1.02f, r * 1.02f, r * 0.12f, 0xA8261C, 0);
    static const f32 br[5] = {1.0f, 1.02f, 0.86f, 0.52f, 0.0f}, by[5] = {0.78f, 0.95f, 1.2f, 1.38f, 1.44f};
    for (int k = 0; k < 4; k++) sh_turn(mb, AT(by[k]), 10, r * br[k], r * br[k + 1], (by[k + 1] - by[k]) * r, k > 1 ? 0xD79A50 : 0xC98A42, 0);
    for (int k = 0; k < 7; k++) { /* sesame */
        f32 a = (f32)k * 2.4f, q = 0.2f + 0.09f * (f32)k, h = 1.43f - q * q * 0.36f;
        Vec3 c = v3(p.x + cosf(a) * q * r, p.y + h * r, p.z + sinf(a) * q * r), t = v3(-sinf(a) * r * 0.04f, 0, cosf(a) * r * 0.04f);
        Vec3 o = v3(cosf(a) * r * 0.075f, -q * r * 0.055f, sinf(a) * r * 0.075f);
        mb_quad(mb, v3_sub(c, o), v3_add(c, t), v3_add(c, o), v3_sub(c, t), 0xF0E6C8, 1.0f);
    }
#undef AT
}
void sh_ice_cream(MeshBuilder *mb, Vec3 tip, f32 s) {
    static const u32 c[3] = {0xD98AA8, 0xEFE4C8, 0x6A4228};
    static const f32 r[3] = {0.4f, 0.35f, 0.28f}, y[3] = {1.18f, 1.58f, 1.92f};
    sh_turn(mb, tip, 8, 0.02f * s, 0.36f * s, 1.0f * s, 0xC8924C, 0);
    sh_turn(mb, v3(tip.x, tip.y + 0.92f * s, tip.z), 8, 0.38f * s, 0.4f * s, 0.14f * s, 0xB07C3C, 1);
    for (int k = 0; k < 3; k++) sh_ball(mb, v3(tip.x, tip.y + y[k] * s, tip.z), r[k] * s, r[k] * s * 0.85f, 8, c[k]);
    sh_ball(mb, v3(tip.x, tip.y + 2.22f * s, tip.z), 0.1f * s, 0.1f * s, 6, 0xA8261C);
}

void sh_coin(MeshBuilder *mb, Vec3 c, f32 r, f32 t, int n) {
    const f32 ri = r * 0.76f, z = t * 0.55f; /* the rim's inner edge; the middle's height */
    for (int k = 0; k < n; k++) {
        f32 a0 = TAU * (f32)k / (f32)n, a1 = TAU * (f32)(k + 1) / (f32)n, am = 0.5f * (a0 + a1), up = sinf(am);
#define ON(a_, r_, z_) v3_add(c, v3(cosf(a_) * (r_), sinf(a_) * (r_), z_))
        for (int s = 1; s >= -1; s -= 2) { /* both faces (the other one wound the other way) */
            f32 b0 = s > 0 ? a0 : a1, b1 = s > 0 ? a1 : a0, d = (f32)s;
            mb_quad(mb, ON(b0, ri, t * d), ON(b0, r, t * d), ON(b1, r, t * d), ON(b1, ri, t * d), 0xF0C040, 0.94f + 0.08f * up); /* the rim */
            mb_quad(mb, ON(b0, ri, z * d), ON(b0, ri, t * d), ON(b1, ri, t * d), ON(b1, ri, z * d), 0xA87418, 0.86f - 0.2f * up); /* down to the middle */
            mb_quad(mb, v3_add(c, v3(0, 0, z * d)), ON(b0, ri, z * d), ON(b1, ri, z * d), v3_add(c, v3(0, 0, z * d)), 0xDCA02C, 1.0f);
        }
        mb_quad(mb, ON(a0, r, -t), ON(a1, r, -t), ON(a1, r, t), ON(a0, r, t), k & 1 ? 0xB07A1C : 0xE0A830, 0.9f + 0.1f * up); /* the edge's ridges */
#undef ON
    }
}
