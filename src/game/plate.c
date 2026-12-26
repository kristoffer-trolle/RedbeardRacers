/* 16-12: number plates on the cars (see plate.h) */
#include "plate.h"
#include "signboard.h"
#include "../asset/meshbuild.h"
#include "../render/render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PL_SLOTS 6
#define PL_MEM (14 * 1024)
#define PL_W 2.6f  /* the plate: 2.6 wide, 0.62 high (car units: an LR car is ~4.5 wide) */
#define PL_H 0.62f

typedef struct {
    char txt[PLATE_BYTES];
    Model *m;
    Arena a;
    u8 *mem;
    u32 used; /* the frame it was last drawn */
} PlateSlot;
static PlateSlot g_pl[PL_SLOTS];
static u32 g_frame = 10;

void plate_init(Arena *a) {
    for (int i = 0; i < PL_SLOTS; i++) {
        PlateSlot *s = &g_pl[i];
        if (!s->mem && (s->mem = (u8 *)arena_alloc(a, PL_MEM, 32))) arena_init(&s->a, s->mem, PL_MEM, "plate");
        s->m = NULL, s->txt[0] = 0, s->used = 0;
    }
}
void plate_frame(void) { g_frame++; }

/* the plate facing +x, centred on the origin: across it is -z (read from in front), up is y */
static Model *build(PlateSlot *s, const char *txt) {
    if (!s->mem) return NULL;
    if (s->m) r_model_release(s->m), s->m = NULL;
    r_gpu_wait(); /* (19-12 (3): the 3DS GPU may still be drawing the old model from this arena) */
    arena_reset_to(&s->a, 0);
    MeshBuilder mb;
    if (!mb_begin(&mb, &s->a, 3.0f)) return NULL;
    const f32 W = PL_W * 0.5f, H = PL_H * 0.5f, T = 0.06f;
    mb_box(&mb, v3(-T, -H, -W), v3(0, H, W), 0xC8241C); /* the red edge (the back of the plate) */
    /* (quads: bottom right, top right, top left, bottom left as seen from in front; right = -z) */
    mb_quad(&mb, v3(0.005f, -H + 0.05f, -W + 0.05f), v3(0.005f, H - 0.05f, -W + 0.05f), v3(0.005f, H - 0.05f, W - 0.05f), v3(0.005f, -H + 0.05f, W - 0.05f), 0xF8F8F8, 1.0f);
    mb_quad(&mb, v3(0.01f, -H + 0.05f, W - 0.3f), v3(0.01f, H - 0.05f, W - 0.3f), v3(0.01f, H - 0.05f, W - 0.05f), v3(0.01f, -H + 0.05f, W - 0.05f), 0x1f4fb8, 1.0f); /* the blue strip */
    /* the letters: decode the UTF-8, the same blocky 3x5 letters as the signs */
    u32 ch[PLATE_LEN];
    int n = 0, cols = 0;
    for (const unsigned char *p = (const unsigned char *)txt; *p && n < PLATE_LEN;) {
        u32 c = *p++;
        if (c >= 0xC0 && (*p & 0xC0) == 0x80) c = ((c & 0x1F) << 6) | (*p++ & 0x3F);
        if ((c = signboard_char(c))) ch[n++] = c;
    }
    for (int i = 0; i < n; i++) {
        int w;
        signboard_glyph(ch[i], &w);
        cols += w + 1;
    }
    if (cols) cols--;
    const f32 avail = PL_W - 0.45f; /* (right of the blue strip) */
    f32 px = MIN(0.085f, cols ? avail / (f32)cols : 0.085f), u0 = -W + 0.3f + (avail - cols * px) * 0.5f + 0.02f, ytop = 2.5f * px;
    int at = 0;
    for (int i = 0; i < n; i++) {
        int w;
        const char *g = signboard_glyph(ch[i], &w);
        for (int r = 0; r < 5; r++)
            for (int q = 0; q < w;) {
                if (g[r * w + q] != '1') { q++; continue; }
                int e = q;
                while (e < w && g[r * w + e] == '1') e++;
                f32 ua = u0 + (at + q) * px, ub = u0 + (at + e) * px, y1 = ytop - r * px, y0 = y1 - px;
                mb_quad(&mb, v3(0.012f, y0, -ub), v3(0.012f, y1, -ub), v3(0.012f, y1, -ua), v3(0.012f, y0, -ua), 0x141414, 1.0f);
                q = e;
            }
        at += w + 1;
    }
    s->m = mb_finish(&mb, "plate");
    snprintf(s->txt, sizeof s->txt, "%s", txt);
    return s->m;
}

static Model *plate_model(const char *txt) {
    int free_s = -1;
    for (int i = 0; i < PL_SLOTS; i++) {
        if (g_pl[i].m && !strcmp(g_pl[i].txt, txt)) { g_pl[i].used = g_frame; return g_pl[i].m; }
        /* (a slot not drawn for two frames can be made again: the graphics chip has finished with it) */
        if (g_frame - g_pl[i].used >= 3 && (free_s < 0 || g_pl[i].used < g_pl[free_s].used)) free_s = i;
    }
    if (free_s < 0) return NULL;
    g_pl[free_s].used = g_frame;
    return build(&g_pl[free_s], txt);
}

/* 16-12 (the back plate hung in the air): the body's real back and front at the plate's height - its box reaches as far
 * as a spoiler or a chest up on top, so cut the triangles to the plate's band (y +- its height, z across the middle) and take the
 * lowest and highest x of what is left. Worked out once per body (a few cached). */
typedef struct { const Model *m; f32 key[3]; f32 lo, hi; } PlateEnds;
static PlateEnds g_pe[16];
static int g_npe;
static int pe_clip(Vec3 *in, int n, Vec3 *out, int axis, f32 v, f32 sg) { /* keep the side where sg * (p - v) >= 0 */
    int k = 0;
    for (int i = 0; i < n; i++) {
        Vec3 a = in[i], b = in[(i + 1) % n];
        f32 da = sg * ((&a.x)[axis] - v), db = sg * ((&b.x)[axis] - v);
        if (da >= 0) out[k++] = a;
        if ((da >= 0) != (db >= 0)) { f32 t = da / (da - db); out[k++] = v3_add(a, v3_scale(v3_sub(b, a), t)); }
    }
    return k;
}
static void plate_ends(const CarVis *cv, f32 y, f32 zc, f32 blo, f32 bhi, f32 out[2]) {
    const Model *m = cv->body;
    f32 key[3] = {y, zc, cv->has_pre ? cv->pre.m[12] + cv->pre.m[0] : 0.0f};
    for (int i = 0; i < g_npe; i++)
        if (g_pe[i].m == m && g_pe[i].key[0] == key[0] && g_pe[i].key[1] == key[1] && g_pe[i].key[2] == key[2]) { out[0] = g_pe[i].lo, out[1] = g_pe[i].hi; return; }
    f32 ps = 1.0f / (f32)(1 << m->h->pos_frac), lo = 1e9f, hi = -1e9f, ya = y - PL_H * 0.5f, yb = y + PL_H * 0.5f, za = zc - PL_W * 0.3f, zb = zc + PL_W * 0.3f;
    for (u32 t = 0; t + 2 < m->h->nidx; t += 3) {
        Vec3 p[12], q[12];
        for (int j = 0; j < 3; j++) {
            const BrmVert *v = &m->verts[m->idx[t + j]];
            p[j] = v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps);
            if (cv->has_pre) p[j] = m4_point(&cv->pre, p[j]);
        }
        int n = pe_clip(p, 3, q, 1, ya, 1.0f);
        n = pe_clip(q, n, p, 1, yb, -1.0f);
        n = pe_clip(p, n, q, 2, za, 1.0f);
        n = pe_clip(q, n, p, 2, zb, -1.0f);
        for (int j = 0; j < n; j++) lo = MIN(lo, p[j].x), hi = MAX(hi, p[j].x);
    }
    if (lo > hi || lo < blo - 0.01f) lo = blo, hi = bhi; /* (nothing there: the box) */
    PlateEnds *e = &g_pe[g_npe < 16 ? g_npe++ : (int)(g_frame % 16)];
    *e = (PlateEnds){m, {key[0], key[1], key[2]}, lo, hi};
    out[0] = lo, out[1] = hi;
}

void plate_draw(const CarVis *cv, const Mat4 *world, const char *txt) {
    if (!txt || !txt[0] || !cv || !cv->body) return;
    Model *m = plate_model(txt);
    if (!m) return;
    /* the body's box in the car's (lifted) space - through its pre-turn for the cars made of props */
    const f32 *bn = cv->body->h->bmin, *bx = cv->body->h->bmax;
    Vec3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f);
    for (int k = 0; k < 8; k++) {
        Vec3 c = v3((k & 1) ? bx[0] : bn[0], (k & 2) ? bx[1] : bn[1], (k & 4) ? bx[2] : bn[2]);
        if (cv->has_pre) c = m4_point(&cv->pre, c);
        lo = v3(MIN(lo.x, c.x), MIN(lo.y, c.y), MIN(lo.z, c.z)), hi = v3(MAX(hi.x, c.x), MAX(hi.y, c.y), MAX(hi.z, c.z));
    }
    Mat4 body = carvis_body_xf(cv, world);
    f32 y = lo.y + MIN(0.3f * (hi.y - lo.y), 1.2f) + PL_H * 0.5f, zc = (lo.z + hi.z) * 0.5f;
    f32 ends[2];
    plate_ends(cv, y, zc, lo.x, hi.x, ends);
    for (int e = 0; e < 2; e++) { /* front (+x) and back (turned round) */
        Mat4 at = e ? (Mat4){{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, ends[0] - 0.02f, y, zc, 1}} : m4_translate(v3(ends[1] + 0.02f, y, zc));
        Mat4 x = m4_mul(&body, &at);
        r_draw_model(m, &x);
    }
}
