/* Small inline vector/matrix math. Matrices are column-major (OpenGL style);
 * the GX backend converts to its 3x4 row-major layout when uploading. */
#ifndef BRW_VMATH_H
#define BRW_VMATH_H

#include <math.h>
#include "base.h"

typedef struct { f32 x, y, z; } Vec3;
typedef struct { f32 m[16]; } Mat4;

static inline Vec3 v3(f32 x, f32 y, f32 z) { Vec3 r = {x, y, z}; return r; }
static inline Vec3 v3_add(Vec3 a, Vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline Vec3 v3_sub(Vec3 a, Vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline Vec3 v3_scale(Vec3 a, f32 s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline Vec3 v3_lerp(Vec3 a, Vec3 b, f32 t) { return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }
static inline f32 v3_dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline Vec3 v3_cross(Vec3 a, Vec3 b) {
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline f32 v3_len(Vec3 a) { return sqrtf(v3_dot(a, a)); }
static inline f32 v3_dist2_xz(Vec3 a, Vec3 b) { f32 dx = a.x - b.x, dz = a.z - b.z; return dx * dx + dz * dz; } /* (squared, on the ground) */
static inline f32 v3_dist_xz(Vec3 a, Vec3 b) { f32 dx = a.x - b.x, dz = a.z - b.z; return sqrtf(dx * dx + dz * dz); }
/* 19-12: a real number (not NaN / infinite) - by its bits: -ffast-math lets the compiler drop isfinite() and NaN compares */
static inline int f32_ok(f32 v) { union { f32 f; u32 u; } x; x.f = v; return (x.u & 0x7f800000u) != 0x7f800000u; }
static inline int v3_ok(Vec3 a) { return f32_ok(a.x) && f32_ok(a.y) && f32_ok(a.z); }
static inline Vec3 v3_norm(Vec3 a) {
    f32 l = v3_len(a);
    return l > 1e-6f ? v3_scale(a, 1.0f / l) : a;
}

static inline Mat4 m4_identity(void) {
    Mat4 r = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    return r;
}

static inline Mat4 m4_mul(const Mat4 *a, const Mat4 *b) {
    Mat4 r;
    for (int c = 0; c < 4; c++)
        for (int rr = 0; rr < 4; rr++)
            r.m[c * 4 + rr] = a->m[0 * 4 + rr] * b->m[c * 4 + 0] + a->m[1 * 4 + rr] * b->m[c * 4 + 1] +
                              a->m[2 * 4 + rr] * b->m[c * 4 + 2] + a->m[3 * 4 + rr] * b->m[c * 4 + 3];
    return r;
}

static inline Mat4 m4_translate(Vec3 t) {
    Mat4 r = m4_identity();
    r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
    return r;
}

static inline Mat4 m4_rot_y(f32 a) {
    Mat4 r = m4_identity();
    f32 c = cosf(a), s = sinf(a);
    r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c;
    return r;
}

static inline Mat4 m4_perspective(f32 fovy, f32 aspect, f32 zn, f32 zf) {
    Mat4 r = {{0}};
    f32 f = 1.0f / tanf(fovy * 0.5f);
    r.m[0] = f / aspect;
    r.m[5] = f;
    r.m[10] = (zf + zn) / (zn - zf);
    r.m[11] = -1.0f;
    r.m[14] = 2.0f * zf * zn / (zn - zf);
    return r;
}

static inline Mat4 m4_look_at(Vec3 eye, Vec3 at, Vec3 up) {
    Vec3 f = v3_norm(v3_sub(at, eye)), s = v3_norm(v3_cross(f, up)), u = v3_cross(s, f);
    Mat4 r = m4_identity();
    r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
    r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -v3_dot(s, eye); r.m[13] = -v3_dot(u, eye); r.m[14] = v3_dot(f, eye);
    return r;
}

typedef struct { f32 x, y, z, w; } Quat;

static inline Quat q_identity(void) { Quat q = {0, 0, 0, 1}; return q; }
static inline Quat q_axis_angle(Vec3 axis, f32 a) {
    f32 s = sinf(a * 0.5f);
    Quat q = {axis.x * s, axis.y * s, axis.z * s, cosf(a * 0.5f)};
    return q;
}
static inline Quat q_mul(Quat a, Quat b) {
    Quat r = {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
              a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
    return r;
}
/* normalized lerp with shortest-path sign fix (what the original engine does) */
static inline Quat q_nlerp(Quat a, Quat b, f32 t) {
    f32 d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w, s = d < 0 ? -1.0f : 1.0f;
    Quat r = {a.x + (s * b.x - a.x) * t, a.y + (s * b.y - a.y) * t, a.z + (s * b.z - a.z) * t, a.w + (s * b.w - a.w) * t};
    f32 l = sqrtf(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
    if (l > 1e-8f) { r.x /= l; r.y /= l; r.z /= l; r.w /= l; }
    return r;
}
/* rotation + translation -> column-major matrix */
static inline Mat4 m4_from_qt(Quat q, Vec3 t) {
    f32 xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z, xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z,
        wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    Mat4 m = {{1 - 2 * (yy + zz), 2 * (xy + wz), 2 * (xz - wy), 0, 2 * (xy - wz), 1 - 2 * (xx + zz), 2 * (yz + wx), 0,
               2 * (xz + wy), 2 * (yz - wx), 1 - 2 * (xx + yy), 0, t.x, t.y, t.z, 1}};
    return m;
}
static inline Vec3 m4_point(const Mat4 *m, Vec3 p) {
    return v3(m->m[0] * p.x + m->m[4] * p.y + m->m[8] * p.z + m->m[12],
              m->m[1] * p.x + m->m[5] * p.y + m->m[9] * p.z + m->m[13],
              m->m[2] * p.x + m->m[6] * p.y + m->m[10] * p.z + m->m[14]);
}

#endif
