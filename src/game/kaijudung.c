/* The Brickosaurus' lumps of lava (see kaijudung.h) */
#include "kaijudung.h"
#include "atmos.h"
#include "../asset/arttex.h"
#include "../asset/meshbuild.h"
#include "../asset/model.h"
#include "../platform/platform.h"
#include "../render/render.h"

#include <math.h>
#include <string.h>

#define TAU 6.2831853f
#define LEN 7.5f  /* the lump */
#define WIDE 1.8f /* it is as much wider than the model, not higher */
#define SEG 22    /* the pool: so many corners, */
#define RINGS 8   /* and rings */
#define DOTS 6

enum { D_NONE, D_OUT, D_FALL, D_LAVA, D_STONE };
static struct {
    int st;
    f32 t, k, vy, clock;
    Vec3 p; /* the lump's upper end; the pool's middle */
    Model *lump, *dots, *pool[2]; /* (lava, stone: made where it lands) */
    Arena ar;
    u32 tex;
} D;

void dung_init(Arena *a) {
    static const f32 prof[8][2] = {{0, 0.3f}, {-1.3f, 2.1f}, {-2.1f, 1.7f}, {-3.6f, 2.9f}, {-4.3f, 2.4f}, {-5.8f, 3.1f}, {-6.9f, 2.0f}, {-LEN, 0.4f}};
    memset(&D, 0, sizeof D);
    D.tex = texcache_get("gamedata/racec0r3/mmlava.brt");
    MeshBuilder mb;
    if (mb_begin(&mb, a, 10.0f)) {
        const int n = 9;
        mb_texture(&mb, D.tex);
        for (int j = 0; j < 7; j++)
            for (int k = 0; k < n; k++) {
                f32 a0 = TAU * k / n, a1 = TAU * (k + 1) / n, r0 = prof[j][1], r1 = prof[j + 1][1], y0 = prof[j][0], y1 = prof[j + 1][0];
                Vec3 p[4] = {v3(cosf(a0) * r1, y1, sinf(a0) * r1), v3(cosf(a0) * r0, y0, sinf(a0) * r0), v3(cosf(a1) * r0, y0, sinf(a1) * r0), v3(cosf(a1) * r1, y1, sinf(a1) * r1)};
                f32 u0 = 2.0f * k / n, u1 = 2.0f * (k + 1) / n, uv[8] = {u0, -y1 / 6, u0, -y0 / 6, u1, -y0 / 6, u1, -y1 / 6};
                u32 c0 = r0 < r1 ? 0x9A8078 : 0xF0D8C8, c1 = r1 < r0 ? 0x9A8078 : 0xF0D8C8, c[4] = {c1, c0, c0, c1};
                mb_quad4(&mb, p, uv, c);
            }
        D.lump = mb_finish(&mb, "lava lump");
    }
    if (mb_begin(&mb, a, 4.0f)) { /* the dots: DOTS x DOTS squares, 1 across in all, facing +z */
        static const u32 col[6] = {0x3C6B40, 0x4E8450, 0x2A4C30, 0xB8A070, 0x8A7850, 0x5E8A58};
        u32 r = 77u;
        for (int i = 0; i < DOTS * DOTS; i++) {
            r = r * 1664525u + 1013904223u;
            f32 s = 1.0f / DOTS, x = (i % DOTS) * s - 0.5f, y = (i / DOTS) * s - 0.5f;
            mb_quad(&mb, v3(x, y, 0), v3(x + s, y, 0), v3(x + s, y + s, 0), v3(x, y + s, 0), col[(r >> 20) % 6], 1.0f);
            mb_quad(&mb, v3(x, y + s, 0), v3(x + s, y + s, 0), v3(x + s, y, 0), v3(x, y, 0), col[(r >> 20) % 6], 1.0f);
        }
        D.dots = mb_finish(&mb, "censor dots");
    }
    size_t size = 26 << 10;
    void *mem = arena_alloc(a, size, 32);
    if (mem) arena_init(&D.ar, mem, size, "lava pool");
}
int dung_busy(void) { return D.st != D_NONE; }
void dung_out(Vec3 top, f32 k) {
    if (D.st > D_OUT) return;
    D.st = k > 0 ? D_OUT : D_NONE, D.p = top, D.k = k;
}
void dung_drop(void) {
    if (D.st == D_OUT) D.st = D_FALL, D.k = 1.0f, D.vy = -2.0f, D.t = 0;
}
int dung_lava(Vec3 *at, f32 *r) {
    if (D.st != D_LAVA) return 0;
    *at = D.p, *r = LAVA_R * MIN(1.0f, 0.25f + D.t * 1.2f);
    return 1;
}

/* the pool lies on the ground as it is there: its corners at the ground's height */
static void pool(const World *w) {
    for (int i = 0; i < 2; i++) if (D.pool[i]) r_model_release(D.pool[i]), D.pool[i] = NULL;
    if (!D.ar.base) return;
    r_gpu_wait(); /* (the 3DS GPU may still be drawing the last one from this arena) */
    arena_reset_to(&D.ar, 0);
    Vec3 q[RINGS + 1][SEG];
    for (int j = 0; j <= RINGS; j++)
        for (int k = 0; k < SEG; k++) {
            f32 a = TAU * k / SEG, r = LAVA_R * j / RINGS * (1.0f + (j == RINGS ? 0.09f * sinf(a * 5.0f + 1.0f) + 0.06f * sinf(a * 3.0f) : 0));
            Vec3 v = v3(cosf(a) * r, 0, sinf(a) * r);
            GroundHit g;
            f32 top = -18.0f;
            for (int e = -1; e <= 1; e++) { /* (the highest close by: no bank sticks up through it) */
                f32 s = r > 0 ? MAX(0.0f, 1.0f + e * 2.4f / r) : 1.0f;
                if (world_ground(w, D.p.x + v.x * s, D.p.z + v.z * s, D.p.y + 5.0f, &g)) top = MAX(top, MIN(g.y - D.p.y, 5.0f));
            }
            v.y = top;
            v.y += j == RINGS ? 0.1f : 0.55f;
            q[j][k] = v;
        }
    u32 plain = art_tex(ART_PLAIN);
    for (int i = 0; i < 2; i++) {
        MeshBuilder mb;
        if (!mb_begin(&mb, &D.ar, LAVA_R * 1.3f)) return;
        if (i) mb_plain(plain), mb_plain_kind(PLAIN_STONE);
        else mb_texture(&mb, D.tex);
        for (int j = 0; j < RINGS; j++)
            for (int k = 0; k < SEG; k++) {
                int m = (k + 1) % SEG;
                Vec3 p[4] = {q[j][k], q[j + 1][k], q[j + 1][m], q[j][m]};
                if (i) { mb_quad(&mb, p[0], p[1], p[2], p[3], (j * 5 + k * 3) % 4 ? 0x2C2A2A : 0x3A3634, 1.0f); continue; }
                f32 uv[8];
                for (int c = 0; c < 4; c++) uv[c * 2] = p[c].x / 12.0f, uv[c * 2 + 1] = p[c].z / 12.0f;
                u32 rim = j == RINGS - 1 ? 0x70503C : 0xffffff, c4[4] = {0xffffff, rim, rim, 0xffffff};
                mb_quad4(&mb, p, uv, c4);
            }
        if (i) mb_plain(0);
        D.pool[i] = mb_finish(&mb, i ? "cooled lava" : "lava pool");
    }
    if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: the lava pool takes %d of %d bytes", (int)D.ar.used, (int)D.ar.size);
}

int dung_update(Play *p, f32 dt, Vec3 *at) {
    D.clock += dt, D.t += dt;
    if (D.st == D_FALL) {
        GroundHit g;
        D.vy -= 32.0f * dt, D.p.y += D.vy * dt;
        f32 y = world_ground(p->w, D.p.x, D.p.z, D.p.y + 1.0f, &g) ? g.y : -1e9f;
        if (y < p->w->sea_level - 0.5f && D.p.y - LEN < p->w->sea_level) { D.st = D_NONE; return 0; } /* (into the sea: gone) */
        if (D.p.y - LEN > y && D.t < 4.0f) return 0;
        D.p.y = y, D.st = D_LAVA, D.t = 0;
        pool(p->w);
        *at = D.p;
        if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: lava on the ground at %.0f %.1f %.0f", D.p.x, D.p.y, D.p.z);
        return 1;
    }
    if (D.st == D_LAVA && D.t >= LAVA_T) {
        D.st = D_STONE, D.t = 0;
        if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: the lava is stone");
    } else if (D.st == D_STONE && D.t >= STONE_T) {
        D.st = D_NONE;
        if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: the stone is gone");
    }
    return 0;
}

static Mat4 at_scaled(Vec3 p, f32 s, f32 sy) { return (Mat4){{s, 0, 0, 0, 0, sy, 0, 0, 0, 0, s, 0, p.x, p.y, p.z, 1}}; }
void dung_draw(const Play *p) {
    if (D.st == D_NONE || world_planet_hides(p->w, p->eye, D.p) || v3_dist_xz(D.p, p->eye) > 700.0f) return;
    if (D.st == D_OUT || D.st == D_FALL) {
        Mat4 m = at_scaled(D.p, WIDE * (0.55f + 0.45f * D.k), D.k);
        if (D.lump) r_draw_model(D.lump, &m);
        return;
    }
    f32 k = D.st == D_LAVA ? MIN(1.0f, 0.25f + D.t * 1.2f) : 1.0f, gone = D.st == D_STONE ? CLAMP(D.t - (STONE_T - 1.5f), 0.0f, 1.5f) / 1.5f : 0;
    const Model *pm = D.pool[D.st == D_STONE];
    Mat4 m = at_scaled(v3(D.p.x, D.p.y - gone * 0.8f, D.p.z), k * (1.0f - gone), k * (1.0f - gone));
    if (pm) r_draw_model(pm, &m);
    if (D.st != D_LAVA) return;
    if (D.t < 1.2f && D.lump) { /* the lump melts into it */
        f32 u = 1.0f - D.t / 1.2f;
        m = at_scaled(v3(D.p.x, D.p.y + LEN * u, D.p.z), WIDE * (1.7f - 0.7f * u), u);
        r_draw_model(D.lump, &m);
    }
    if (D.t < 0.8f)
        for (int i = 0; i < 12; i++) {
            f32 a = i * 2.4f, v = 14.0f + (i % 4) * 5.0f;
            combat_fireball(v3(D.p.x + cosf(a) * v * D.t, D.p.y + 1.0f + (14.0f + (i % 3) * 5.0f) * D.t - 26.0f * D.t * D.t, D.p.z + sinf(a) * v * D.t), 1.6f * (1.0f - D.t));
        }
    for (int i = 0; i < 10; i++) { /* it bubbles */
        f32 q = D.clock * 0.7f + i * 0.37f, a = (floorf(q) * 5.0f + i) * 2.4f, r = LAVA_R * k * (0.15f + 0.08f * i), u = q - floorf(q);
        combat_fireball(v3(D.p.x + cosf(a) * r, D.p.y + 0.6f + u * 2.2f, D.p.z + sinf(a) * r), 1.1f * sinf(u * 3.14159f));
    }
}
void dung_glow(const Play *p) {
    if (D.st < D_FALL || D.st > D_LAVA || world_planet_hides(p->w, p->eye, D.p)) return;
    if (D.st == D_FALL) { atmos_oglow(v3_add(D.p, v3(0, -LEN * 0.5f, 0)), 7.0f, 0.7f, 400.0f); return; }
    f32 k = MIN(1.0f, 0.25f + D.t * 1.2f), b = 0.6f * MIN(1.0f, (LAVA_T - D.t) * 0.5f);
    for (int i = 0; i < 6; i++) atmos_oglow(v3(D.p.x + cosf(i * 1.0472f) * LAVA_R * 0.6f * k, D.p.y + 1.0f, D.p.z + sinf(i * 1.0472f) * LAVA_R * 0.6f * k), 20.0f, b, 400.0f);
}
void dung_censor(const Play *p, Vec3 at, f32 size) {
    if (!D.dots) return;
    Vec3 f = v3_norm(v3_sub(p->eye, at)), r = v3_norm(v3_cross(v3(0, 1, 0), f)), u = v3_cross(f, r), c = v3_add(at, v3_scale(f, size * 0.8f));
    for (int turn = (int)(D.clock * 7.0f) & 3; turn > 0; turn--) { Vec3 o = r; r = u, u = v3_scale(o, -1.0f); } /* (four looks of one model) */
    Mat4 m = {{r.x * size, r.y * size, r.z * size, 0, u.x * size, u.y * size, u.z * size, 0, f.x, f.y, f.z, 0, c.x, c.y, c.z, 1}};
    r_draw_model(D.dots, &m);
}
