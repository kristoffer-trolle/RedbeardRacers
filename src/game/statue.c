/* 20-12: Redbeard's gold statue - see statue.h.
 * Shape: the triangles of one frame's drawing of him (g_rcap), in his own space (side, up, forward). Voxelised into bricks
 * 1.2 x as tall as wide; a flood fill from outside finds what is inside; the shell = solid cells beside the outside. Each layer's
 * shell cells are joined into 1xN bricks (N <= 6, along x on even layers, z on odd, shifted: a running bond). Build order: layer
 * by layer, round the middle. The coins map onto the bricks (STATUE_COINS coins = all of them).
 * Drawing: two models - every finished hundred bricks in one ("base", rebuilt only when a hundred is full; at the end it is the whole
 * statue), the bricks after them in a small one rebuilt per coin. Only outer faces (+ the tops and the whole rim of the top two
 * layers being built); two gold textures made here (sides: a bevel frame and a sheen; tops: a stud per cell) = 2 draw calls a model.
 * The shine: twinkles on the bricks and a band of light running up the statue every few seconds (atmos glows). */
#include "lang.h"
#include "statue.h"
#include "atmos.h"
#include "combat.h"
#include "giga.h"
#include "../asset/meshbuild.h"
#include "../audio/audio.h"
#include "../render/render.h"
#include "../platform/platform.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TRI 1500
#define GX 48
#define GY 64
#define GZ 40
#define MAX_BRICK 3000
#define MAXL 6
#define CHUNK 100
#define BASE_KB 330 /* (first his triangles, 54 KB, and the voxel grid, 120 KB; then the finished hundreds' model) */
#define CUR_KB 40   /* (x 2, used in turn: the bricks after the last full hundred - never waits for the GPU) */
#define NEAR_R 8.0f
#define VIEW_T 2.5f     /* the camera stays out this long after the last coin */
#define VIEW_DIST_S 56.0f /* how far in front of the statue it goes (nearer if a house is in the way) */

enum { E_PX = 1, E_NX = 2, E_PZ = 4, E_NZ = 8, E_TOP = 16 };
typedef struct { u8 i, j, k, n, x, ex; f32 ord; } Brick;

static struct {
    int on, coins;
    Vec3 pos; f32 yaw, scale, cellk;
    int nb, ny, shown, base_n, taken;
    Vec3 (*tri)[3]; int ntri;
    Brick b[MAX_BRICK];
    int layer_end[GY]; /* index after the last brick of each layer */
    f32 cell, ch, cx, cz; /* in Redbeard's units: brick width, height; grid middle */
    Arena ab, ac[2];
    int cur_buf;
    f32 rb_t;
    Model *m_base, *m_cur;
    u32 tex_side, tex_top;
    Vec3 hero_pos, f, s;
    struct { Vec3 p; f32 t, life; } sp[10];
    f32 hold_t, hold_acc, no_gold_t, done_t;
    f32 view_t, view_k, view_d; /* 21-12: the camera on the whole statue: time left, how far out (0..1), its distance */
    u32 rng;
} S;

static u32 rnd(void) { S.rng = S.rng * 1664525u + 1013904223u; return S.rng >> 8; }
int statue_coins(void) { return S.coins; }
void statue_set_coins(int n) { S.coins = CLAMP(n, 0, STATUE_COINS); }

/* ---- textures (gold; the vertex colours only shade them) ---- */
static void put(u8 *px, int w, int x, int y, int r, int g, int b) {
    u8 *p = &px[(y * w + x) * 4];
    p[0] = (u8)CLAMP(r, 0, 255), p[1] = (u8)CLAMP(g, 0, 255), p[2] = (u8)CLAMP(b, 0, 255), p[3] = 255;
}
static void gold(f32 k, int *r, int *g, int *b) { /* k 0 = deep shadow .. 1 = white-hot highlight */
    static const f32 c[5][3] = {{84, 44, 4}, {170, 100, 14}, {228, 150, 30}, {255, 204, 80}, {255, 246, 205}};
    k = CLAMP(k, 0.0f, 1.0f) * 4.0f;
    int i = MIN(3, (int)k);
    f32 t = k - i;
    *r = (int)(c[i][0] + (c[i + 1][0] - c[i][0]) * t), *g = (int)(c[i][1] + (c[i + 1][1] - c[i][1]) * t), *b = (int)(c[i][2] + (c[i + 1][2] - c[i][2]) * t);
}
static u32 side_texture(void) { /* 64 x 32, row 0 = the brick's bottom */
    enum { W = 64, H = 32 };
    static u8 px[W * H * 4];
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            f32 v = (y + 0.5f) / H, k = 0.44f + 0.2f * v; /* lighter towards the top */
            f32 sh = fmodf(x * 0.55f + y * 1.0f + 200.0f, 48.0f); /* a diagonal sheen */
            if (sh < 7.0f) k += 0.32f * sinf(sh / 7.0f * 3.14159f);
            k += ((x * 7 + y * 13) % 5) * 0.006f; /* (a little grain) */
            if (y >= H - 2) k = 0.93f;            /* the top edge catches the light */
            else if (y >= H - 4) k = 0.82f;
            if (y <= 1) k = 0.12f;                /* the seam under it */
            else if (y <= 3) k = 0.3f;
            if (x <= 0 || x >= W - 1) k = MIN(k, 0.18f); /* the ends */
            else if (x <= 2) k = MAX(k, 0.78f);
            else if (x >= W - 3) k = MIN(k, 0.38f);
            int r, g, b;
            gold(k, &r, &g, &b);
            put(px, W, x, y, r, g, b);
        }
    return r_texture_create_rgba(W, H, px);
}
static u32 top_texture(void) { /* 32 x 32: one stud */
    enum { W = 32, H = 32 };
    static u8 px[W * H * 4];
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            f32 dx = x + 0.5f - 16.0f, dy = y + 0.5f - 16.0f, d = sqrtf(dx * dx + dy * dy);
            f32 k = 0.62f + ((x * 5 + y * 11) % 4) * 0.006f;
            f32 ds = sqrtf((dx - 2.0f) * (dx - 2.0f) + (dy + 2.0f) * (dy + 2.0f));
            if (ds < 10.5f && d >= 9.0f) k = 0.3f;           /* the stud's shadow */
            if (d < 9.0f) {
                k = 0.74f + 0.12f * (-dx + dy) / 9.0f;        /* its top, lit from one side */
                if (d > 7.2f) k = (-dx + dy) > 0 ? 0.97f : 0.45f; /* its rim */
                f32 hx = dx + 3.5f, hy = dy - 3.5f;
                if (hx * hx + hy * hy < 5.0f) k = 0.98f;      /* a highlight */
            }
            if (x == 0 || y == 0) k = 0.2f;                   /* the seams between cells */
            else if (x == W - 1 || y == H - 1) k = MAX(k, 0.8f);
            int r, g, b;
            gold(k, &r, &g, &b);
            put(px, W, x, y, r, g, b);
        }
    return r_texture_create_rgba(W, H, px);
}

/* ---- the shape ---- */
static void cap(const Model *m, const Mat4 *world, const Mat4 *bones, int nb) {
    const BrmHeader *h = m->h;
    f32 ps = 1.0f / (f32)(1 << h->pos_frac);
    for (int pi = 0; pi < h->nparts; pi++) {
        const BrmPart *pt = &m->parts[pi];
        for (u32 k = 0; k + 2 < pt->count && S.ntri < MAX_TRI; k += 3) {
            for (int c = 0; c < 3; c++) {
                const BrmVert *v = &m->verts[m->idx[pt->first + k + c]];
                Vec3 p = v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps);
                if (bones) p = m4_point(&bones[v->bone < nb ? v->bone : 0], p);
                p = v3_sub(m4_point(world, p), S.hero_pos);
                S.tri[S.ntri][c] = v3(v3_dot(p, S.s), p.y, v3_dot(p, S.f)); /* his side, up, forward */
            }
            S.ntri++;
        }
    }
}
void statue_capture_begin(const Play *p) {
    if (!S.on || S.taken || p->frame < 30 || p->pl->in_car) return;
    const Actor *a = &p->pl->hero;
    /* his own front: from his hands (they hang at his sides) - right minus left = his right; the statue's +z = his front, +x = his left */
    Vec3 r = v3_sub(actor_hand_s(a, 1), actor_hand_s(a, 0));
    r.y = 0;
    if (v3_len(r) < 1e-3f) return;
    r = v3_norm(r);
    S.f = v3_cross(v3(0, 1, 0), r);
    S.s = v3_scale(r, -1.0f);
    S.hero_pos = a->pos;
    S.ntri = 0;
    g_rcap = cap;
}
void statue_capture_end(void) {
    if (g_rcap != cap) return;
    g_rcap = NULL;
    S.taken = 1;
    LOG("statue: Redbeard's shape taken: %d triangles", S.ntri);
}

static int cmp_brick(const void *a, const void *b) {
    f32 x = ((const Brick *)a)->ord, y = ((const Brick *)b)->ord;
    return x < y ? -1 : x > y;
}
/* grid values: 0 empty, 1 surface, 2 outside */
static void voxelise(void) {
    u8 *g = (u8 *)arena_alloc(&S.ab, GX * GY * GZ, 4); /* (after his triangles) */
    if (!g || !S.ntri) { LOG("statue: no room / no shape"); return; }
    memset(g, 0, GX * GY * GZ);
    Vec3 mn = v3(1e9f, 1e9f, 1e9f), mx = v3(-1e9f, -1e9f, -1e9f);
    for (int t = 0; t < S.ntri; t++)
        for (int c = 0; c < 3; c++) {
            Vec3 q = S.tri[t][c];
            mn = v3(MIN(mn.x, q.x), MIN(mn.y, q.y), MIN(mn.z, q.z)), mx = v3(MAX(mx.x, q.x), MAX(mx.y, q.y), MAX(mx.z, q.z));
        }
    f32 c = S.cellk, ch = c * 1.2f;
    int nx = MIN(GX, (int)((mx.x - mn.x) / c) + 3), ny = MIN(GY, (int)((mx.y - mn.y) / ch) + 3), nz = MIN(GZ, (int)((mx.z - mn.z) / c) + 3);
    f32 ox = (mn.x + mx.x) * 0.5f - nx * c * 0.5f, oz = (mn.z + mx.z) * 0.5f - nz * c * 0.5f, oy = mn.y - ch;
#define G(i, j, k) g[((j) * GZ + (k)) * GX + (i)]
    for (int t = 0; t < S.ntri; t++) { /* the surface: points all over each triangle */
        Vec3 a = S.tri[t][0], e1 = v3_sub(S.tri[t][1], a), e2 = v3_sub(S.tri[t][2], a);
        f32 l = MAX(MAX(v3_len(e1), v3_len(e2)), v3_len(v3_sub(e1, e2)));
        int n = MIN(200, (int)(l / (c * 0.3f)) + 2);
        for (int u = 0; u <= n; u++)
            for (int v = 0; v <= n - u; v++) {
                Vec3 q = v3_add(a, v3_add(v3_scale(e1, (f32)u / n), v3_scale(e2, (f32)v / n)));
                int i = (int)((q.x - ox) / c), j = (int)((q.y - oy) / ch), k = (int)((q.z - oz) / c);
                if (i >= 0 && i < nx && j >= 0 && j < ny && k >= 0 && k < nz) G(i, j, k) = 1;
            }
    }
    /* outside: from the grid's edge through empty cells (sweeps back and forth until nothing changes) */
    for (int j = 0; j < ny; j++)
        for (int k = 0; k < nz; k++)
            for (int i = 0; i < nx; i++)
                if ((i == 0 || j == 0 || k == 0 || i == nx - 1 || j == ny - 1 || k == nz - 1) && !G(i, j, k)) G(i, j, k) = 2;
    for (int pass = 0, ch_ = 1; ch_ && pass < 200; pass++) {
        ch_ = 0;
        for (int jj = 1; jj < ny - 1; jj++)
            for (int kk = 1; kk < nz - 1; kk++)
                for (int ii = 1; ii < nx - 1; ii++) {
                    int i = pass & 1 ? nx - 1 - ii : ii, j = pass & 1 ? ny - 1 - jj : jj, k = pass & 1 ? nz - 1 - kk : kk;
                    if (G(i, j, k)) continue;
                    if (G(i - 1, j, k) == 2 || G(i + 1, j, k) == 2 || G(i, j - 1, k) == 2 || G(i, j + 1, k) == 2 || G(i, j, k - 1) == 2 || G(i, j, k + 1) == 2)
                        G(i, j, k) = 2, ch_ = 1;
                }
    }
#define OUT(i, j, k) ((i) < 0 || (j) < 0 || (k) < 0 || (i) >= nx || (j) >= ny || (k) >= nz || G(i, j, k) == 2)
#define SHELL(i, j, k) (!OUT(i, j, k) && (OUT((i) + 1, j, k) || OUT((i) - 1, j, k) || OUT(i, (j) + 1, k) || OUT(i, (j) - 1, k) || OUT(i, j, (k) + 1) || OUT(i, j, (k) - 1)))
    S.nb = 0;
    int cells = 0;
    for (int j = 0; j < ny; j++) {
        int along_x = !(j & 1);
        int na = along_x ? nz : nx, nr = along_x ? nx : nz;
        for (int a = 0; a < na; a++) {
            int run0 = -1;
            for (int r = 0; r <= nr; r++) {
                int i = along_x ? r : a, k = along_x ? a : r;
                int in = r < nr && SHELL(i, j, k);
                if (in) { cells++; if (run0 < 0) run0 = r; continue; }
                if (run0 < 0) continue;
                int len = r - run0, pos = 0, first = ((j >> 1) + a) & 1 ? 2 : 3;
                while (pos < len && S.nb < MAX_BRICK) {
                    int L = MIN(pos ? MAXL : first, len - pos);
                    if (len - pos - L == 1 && L > 2) L--; /* (no lone 1x1 at the end if it can be helped) */
                    Brick *b = &S.b[S.nb++];
                    b->j = (u8)j, b->n = (u8)L, b->x = (u8)along_x;
                    b->i = (u8)(along_x ? run0 + pos : a), b->k = (u8)(along_x ? a : run0 + pos);
                    b->ex = 0;
                    for (int t = 0; t < L; t++) {
                        int ci = b->i + (along_x ? t : 0), ck = b->k + (along_x ? 0 : t);
                        if (OUT(ci + 1, j, ck)) b->ex |= E_PX;
                        if (OUT(ci - 1, j, ck)) b->ex |= E_NX;
                        if (OUT(ci, j, ck + 1)) b->ex |= E_PZ;
                        if (OUT(ci, j, ck - 1)) b->ex |= E_NZ;
                        if (OUT(ci, j + 1, ck)) b->ex |= E_TOP;
                    }
                    f32 mi = b->i + (along_x ? L * 0.5f : 0.5f) - nx * 0.5f, mk = b->k + (along_x ? 0.5f : L * 0.5f) - nz * 0.5f;
                    b->ord = j * 10.0f + (atan2f(mk, mi) + 3.14159f) / 6.2832f;
                    pos += L;
                }
                run0 = -1;
            }
        }
    }
    qsort(S.b, S.nb, sizeof S.b[0], cmp_brick);
    for (int j = 0; j < GY; j++) S.layer_end[j] = 0;
    for (int n = 0; n < S.nb; n++) S.layer_end[S.b[n].j] = n + 1;
    for (int j = 1; j < GY; j++) S.layer_end[j] = MAX(S.layer_end[j], S.layer_end[j - 1]);
    S.ny = ny, S.cell = c, S.ch = ch, S.cx = nx * 0.5f, S.cz = nz * 0.5f;
    arena_reset_to(&S.ab, 0); /* (his triangles and the grid are done with) */
    LOG("statue: grid %dx%dx%d (cell %.3f), shell %d cells -> %d bricks", nx, ny, nz, c, cells, S.nb);
#undef G
#undef OUT
#undef SHELL
}

static void brick_mesh(MeshBuilder *mb, int from, int to, int pass) {
    f32 w = S.cell * S.scale, h = S.ch * S.scale;
    int top_layer = S.b[to - 1].j;
    for (int q = from; q < to; q++) {
        const Brick *b = &S.b[q];
        f32 x0 = (b->i - S.cx) * w, z0 = (b->k - S.cz) * w, y0 = (b->j - 1) * h;
        f32 x1 = x0 + w * (b->x ? b->n : 1), z1 = z0 + w * (b->x ? 1 : b->n), y1 = y0 + h;
        f32 jit = 0.84f + 0.16f * (f32)((q * 2654435761u) % 1000u) / 1000.0f; /* each brick a little different */
        u32 c = (u32)(255 * jit);
        u32 rgb = c << 16 | c << 8 | c;
        int ex = b->ex;
        if (b->j >= top_layer - 1) ex |= E_PX | E_NX | E_PZ | E_NZ; /* (the rim being built: all round) */
        if (pass == 1) {
            int open = b->j >= top_layer - 1 || S.layer_end[MIN(GY - 1, b->j + 1)] > to; /* (the layer over it is not finished) */
            if (!(ex & E_TOP) && !open) continue;
            mb_quad_uv(mb, v3(x0, y1, z0), v3(x0, y1, z1), v3(x1, y1, z1), v3(x1, y1, z0), 0, 0, (x1 - x0) / w, (z1 - z0) / w, rgb, 1.0f);
            continue;
        }
        if (ex & E_PX) mb_quad_uv(mb, v3(x1, y0, z1), v3(x1, y1, z1), v3(x1, y1, z0), v3(x1, y0, z0), 0, 0, 1, 1, rgb, 0.8f);
        if (ex & E_NX) mb_quad_uv(mb, v3(x0, y0, z0), v3(x0, y1, z0), v3(x0, y1, z1), v3(x0, y0, z1), 0, 0, 1, 1, rgb, 0.62f);
        if (ex & E_PZ) mb_quad_uv(mb, v3(x0, y0, z1), v3(x0, y1, z1), v3(x1, y1, z1), v3(x1, y0, z1), 0, 0, 1, 1, rgb, 0.95f);
        if (ex & E_NZ) mb_quad_uv(mb, v3(x1, y0, z0), v3(x1, y1, z0), v3(x0, y1, z0), v3(x0, y0, z0), 0, 0, 1, 1, rgb, 0.72f);
    }
}
static Model *make_model(Arena *a, int from, int to, const char *name) {
    if (to <= from) return NULL;
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 60.0f)) return NULL;
    for (int pass = 0; pass < 2; pass++) { /* the sides, then the tops (one texture each: two draw calls) */
        mb_texture(&mb, pass ? S.tex_top : S.tex_side);
        brick_mesh(&mb, from, to, pass);
    }
    return mb_finish(&mb, name);
}
/* the bricks shown for the coins given; the finished hundreds in one model (rebuilt when a hundred is full), the rest in the other */
static void rebuild(void) {
    int shown = S.coins >= STATUE_COINS ? S.nb : (int)((long)S.coins * S.nb / STATUE_COINS);
    if (shown == S.shown && (S.m_base || S.m_cur || !shown)) return;
    int base_n = shown >= S.nb ? S.nb : shown / CHUNK * CHUNK;
    if (base_n == S.base_n && S.m_base && S.rb_t < 0.066f) return; /* (X held: the small model at most ~15 times a second) */
    S.rb_t = 0;
    if (base_n != S.base_n || (!S.m_base && base_n)) {
        r_gpu_wait(); /* (3DS: the GPU may still read last frame's model - only once a hundred) */
        if (S.m_base) r_model_release(S.m_base);
        arena_reset_to(&S.ab, 0);
        S.m_base = make_model(&S.ab, 0, base_n, "gold statue");
        S.base_n = base_n;
        if (S.m_base) LOG("statue: %d bricks in one model: %u verts, %u tris, %u KB of %d", base_n, S.m_base->h->nverts, S.m_base->h->nidx / 3,
                          (unsigned)(arena_mark(&S.ab) >> 10), BASE_KB);
    }
    /* the small model: built into the other of two buffers - the GPU may still be drawing last frame's from this one (3DS) */
    if (S.m_cur) r_model_release(S.m_cur);
    S.cur_buf ^= 1;
    arena_reset_to(&S.ac[S.cur_buf], 0);
    S.m_cur = make_model(&S.ac[S.cur_buf], base_n, shown, "gold statue top");
    S.shown = shown;
}

void statue_init(Arena *a) {
    memset(&S, 0, sizeof S);
    void *mb = arena_alloc(a, BASE_KB * 1024, 32), *mc = arena_alloc(a, 2 * CUR_KB * 1024, 32);
    if (!mb || !mc) { LOG("statue: no room"); return; }
    arena_init(&S.ab, mb, BASE_KB * 1024, "statue");
    arena_init(&S.ac[0], mc, CUR_KB * 1024, "statue top");
    arena_init(&S.ac[1], (u8 *)mc + CUR_KB * 1024, CUR_KB * 1024, "statue top 2");
    S.tri = (Vec3(*)[3])arena_alloc(&S.ab, sizeof(Vec3) * 3 * MAX_TRI, 4);
    S.scale = plat_getenv("BRW_STATUE_S") ? (f32)atof(plat_getenv("BRW_STATUE_S")) : 5.0f;
    S.cellk = plat_getenv("BRW_STATUE_CELL") ? (f32)atof(plat_getenv("BRW_STATUE_CELL")) : 0.11f;
    S.rng = 12345;
    S.tex_side = side_texture();
    S.tex_top = top_texture();
    S.shown = -1;
    S.on = 1;
}

static int near_emblem(const Play *p) {
    const World *w = p->w;
    if (!S.on || !w->statue_on || p->pl->in_car || !p->have_hero) return 0;
    Vec3 h = p->pl->hero.pos, e = w->statue_emb;
    return (h.x - e.x) * (h.x - e.x) + (h.z - e.z) * (h.z - e.z) < NEAR_R * NEAR_R && fabsf(h.y - e.y) < 4.0f;
}
static void give(Play *p) {
    Combat *c = p->cmb;
    if (S.coins >= STATUE_COINS) return;
    if (c->gold <= 0) {
        if (S.no_gold_t <= 0) {
            snprintf(c->msg, sizeof c->msg, "[GOLD][X] YOU HAVE NO MORE GOLD");
            c->msg_t = 2.0f;
            if (p->sfx->cancel) snd_play(p->sfx->cancel, 0.8f, 1.0f, 0, 0);
        }
        S.no_gold_t = 1.0f;
        return;
    }
    c->gold--, S.coins++;
    S.view_t = VIEW_T;
    if (p->sfx->coin) snd_play(p->sfx->coin, 0.8f, 0.9f + 0.4f * S.coins / STATUE_COINS, 0, 0);
    if (S.coins >= STATUE_COINS) {
        snprintf(c->msg, sizeof c->msg, "[STAR][OK] THE STATUE IS FINISHED! [STAR]");
        c->msg_t = 5.0f;
        S.done_t = S.view_t = 6.0f;
        if (p->sfx->magic) snd_play(p->sfx->magic, 1.0f, 1.0f, 0, 0);
        if (p->sfx->laugh[0]) snd_play(p->sfx->laugh[0], 1.0f, 1.0f, 0, 0);
    } else if (S.coins % 100 == 0) {
        snprintf(c->msg, sizeof c->msg, "[STAR] %d / %d", S.coins, STATUE_COINS);
        c->msg_t = 2.0f;
        if (p->sfx->magic) snd_play(p->sfx->magic, 0.7f, 1.2f, 0, 0);
    }
}
int statue_input(Play *p, u32 pressed, u32 held, f32 dt) {
    if (!near_emblem(p) || S.coins >= STATUE_COINS) { S.hold_t = 0; return 0; }
    if (TESTENV("BRW_STATUE_HOLD") && p->frame >= atoi(TESTENV("BRW_STATUE_HOLD"))) held |= BTN_X, pressed |= (p->frame == atoi(TESTENV("BRW_STATUE_HOLD")) ? BTN_X : 0);
    int used = 0;
    if (pressed & BTN_X) { give(p); S.hold_t = 0, S.hold_acc = 0; used = 1; }
    else if (held & BTN_X) { /* held: one coin after another, faster and faster (up to 25 a second) */
        S.hold_t += dt;
        if (S.hold_t > 0.4f) {
            S.hold_acc += dt * MIN(25.0f, 6.0f + S.hold_t * 6.0f);
            while (S.hold_acc >= 1.0f) { S.hold_acc -= 1.0f; give(p); }
        }
        used = 1;
    } else S.hold_t = 0;
    return used;
}
const char *statue_hint(const Play *p) {
    static char t[160];
    if (!near_emblem(p) || S.coins >= STATUE_COINS) return NULL;
    snprintf(t, sizeof t, T("[GOLD] PRESS {X}: BUILD A BRICK  %d/%d"), S.coins, STATUE_COINS);
    return t;
}

void statue_update(Play *p, f32 dt) {
    if (!S.on || !p->w->statue_on) return;
    S.pos = p->w->statue_base, S.yaw = p->w->statue_yaw;
    if (S.no_gold_t > 0) S.no_gold_t -= dt;
    if (S.done_t > 0) S.done_t -= dt;
    if (S.taken == 1) {
        S.taken = 2;
        voxelise();
        if (TESTENV("BRW_STATUE_N")) S.coins = CLAMP(atoi(TESTENV("BRW_STATUE_N")), 0, STATUE_COINS);
    }
    if (S.taken < 2 || !S.nb) return;
    S.rb_t += dt;
    rebuild();
    /* the twinkles: on the built bricks */
    for (int i = 0; i < 6 && S.shown > 0; i++) {
        if ((S.sp[i].t -= dt * (S.done_t > 0 ? 3.0f : 1.0f)) > 0) continue;
        const Brick *b = &S.b[rnd() % S.shown];
        f32 w = S.cell * S.scale, h = S.ch * S.scale;
        Vec3 l = v3((b->i - S.cx + 0.5f) * w, (b->j - 1) * h + h, (b->k - S.cz + 0.5f) * w);
        f32 c = cosf(S.yaw), s = sinf(S.yaw);
        S.sp[i].p = v3(S.pos.x + c * l.x + s * l.z, S.pos.y + l.y, S.pos.z - s * l.x + c * l.z);
        S.sp[i].life = S.sp[i].t = 0.5f + (rnd() % 1000) * 0.0012f;
    }
}

/* 21-12: a coin given - the camera glides out in front of the statue, so all of it (and what is still missing) is seen,
 * stays a little after the last coin and glides back. He walks off: back at once. */
void statue_view(const Play *p, Vec3 *eye, Vec3 *target, f32 dt) {
    if (S.view_t > 0) S.view_t -= dt;
    if (!near_emblem(p) || p->cmb->dead_t > 0 || giga_active()) S.view_t = 0;
    if (S.view_t <= 0 && S.view_k <= 0) return;
    Vec3 b = p->w->statue_base, g = p->w->statue_emb, f = v3(sinf(p->w->statue_yaw), 0, cosf(p->w->statue_yaw));
    f32 top = b.y + (S.nb ? (S.ny - 2) * S.ch * S.scale : 24.0f); /* (the finished statue's top) */
    Vec3 mid = v3(b.x, (g.y + top) * 0.5f - 3.5f, b.z); /* (a little low: Redbeard whole in the picture) */
    if (S.view_k <= 0) { /* it starts: how far out is there room? (from in front of the plinth, not inside it) */
        Vec3 from = v3_add(mid, v3_scale(f, 13.0f)), to = v3_add(mid, v3_scale(f, VIEW_DIST_S));
        f32 hit = world_raycast(p->w, from, to);
        S.view_d = hit < 1.0f ? MAX(24.0f, 13.0f + (VIEW_DIST_S - 13.0f) * hit - 2.0f) : VIEW_DIST_S;
    }
    S.view_k = CLAMP(S.view_k + (S.view_t > 0 ? dt / 0.8f : -dt / 0.7f), 0.0f, 1.0f);
    f32 k = S.view_k * S.view_k * (3.0f - 2.0f * S.view_k);
    Vec3 e = v3_add(mid, v3_scale(f, S.view_d));
    *eye = v3_add(*eye, v3_scale(v3_sub(e, *eye), k));
    *target = v3_add(*target, v3_scale(v3_sub(mid, *target), k));
}

static Mat4 statue_xf(void) {
    Mat4 xf = m4_rot_y(S.yaw);
    xf.m[12] = S.pos.x, xf.m[13] = S.pos.y, xf.m[14] = S.pos.z;
    return xf;
}
void statue_draw(Play *p) {
    if (!S.on || !p->w->statue_on || (!S.m_base && !S.m_cur)) return;
    Vec3 d = v3_sub(S.pos, p->eye);
    if (v3_len(d) > 950.0f) return;
    Mat4 xf = statue_xf();
    if (S.m_base) r_draw_model(S.m_base, &xf);
    if (S.m_cur) r_draw_model(S.m_cur, &xf);
}

void statue_lights(Play *p, f32 night) {
    if (!S.on || !p->w->statue_on || night < 0.05f) return;
    Vec3 d = v3_sub(S.pos, p->eye);
    if (v3_dot(d, d) > 600.0f * 600.0f) return;
    f32 hw = MAX(S.cx, S.cz) * S.cell * S.scale + 4.0f, h = (f32)MAX(S.ny, 1) * S.ch * S.scale * 0.55f;
    f32 c = cosf(S.yaw), sn = sinf(S.yaw);
    for (int k = 0; k < 4; k++) { /* a lamp at each corner, its warm light up the statue */
        f32 lx = (k & 1 ? 1.0f : -1.0f) * hw, lz = (k & 2 ? 1.0f : -1.0f) * hw;
        Vec3 q = v3(S.pos.x + c * lx + sn * lz, S.pos.y + 0.6f, S.pos.z - sn * lx + c * lz);
        atmos_glow(q, 2.6f * night, night);
        atmos_yglow_line(q, v3_lerp(q, v3(S.pos.x, S.pos.y + h, S.pos.z), 0.85f), 3.0f, 0.55f * night, 600.0f);
    }
    atmos_pool(v3(S.pos.x, S.pos.y - 0.6f, S.pos.z), (hw + 6.0f) * night);
}

/* the shine: twinkles, and a band of light running up the built part every 6 s (a few glows on one layer's outer bricks) */
void statue_glow(Play *p) {
    if (!S.on || !p->w->statue_on || S.shown <= 0) return;
    Vec3 d = v3_sub(S.pos, p->eye);
    if (v3_len(d) > 300.0f) return;
    f32 w = S.cell * S.scale, h = S.ch * S.scale, c = cosf(S.yaw), s = sinf(S.yaw);
    for (int i = 0; i < 6; i++) {
        if (S.sp[i].life <= 0) continue;
        f32 k = sinf(3.14159f * (1.0f - S.sp[i].t / S.sp[i].life));
        if (k > 0.05f) atmos_glow(S.sp[i].p, (0.4f + 2.0f * k) * S.scale / 4.0f, 1.0f);
    }
    int top = S.b[S.shown - 1].j;
    f32 per = S.done_t > 0 ? 1.5f : 6.0f, ph = fmodf((f32)p->now, per) / per * 1.4f;
    if (ph > 1.0f) return; /* (a pause between) */
    int L = 1 + (int)(ph * top);
    int a = L > 0 ? S.layer_end[L - 1] : 0, b = MIN(S.layer_end[L], S.shown);
    int n = b - a;
    for (int k = 0; k < 5 && n > 0; k++) {
        const Brick *br = &S.b[a + (k * n) / 5];
        if (!(br->ex & (E_PX | E_NX | E_PZ | E_NZ))) continue;
        f32 lx = (br->i - S.cx + (br->x ? br->n * 0.5f : 0.5f)) * w, lz = (br->k - S.cz + (br->x ? 0.5f : br->n * 0.5f)) * w;
        lx += (br->ex & E_PX ? 0.6f : br->ex & E_NX ? -0.6f : 0) * w, lz += (br->ex & E_PZ ? 0.6f : br->ex & E_NZ ? -0.6f : 0) * w;
        Vec3 q = v3(S.pos.x + c * lx + s * lz, S.pos.y + (br->j - 0.5f) * h, S.pos.z - s * lx + c * lz);
        atmos_glow(q, 1.5f * S.scale / 4.0f, 1.0f);
    }
}
