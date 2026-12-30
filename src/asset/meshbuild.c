#include "meshbuild.h"

#include <string.h>

#include "../render/render.h"

/* one shared scratch buffer; mb_finish copies the exact size into the arena.
 * Every triangle remembers its texture slot; mb_finish groups triangles by
 * texture so a block costs one draw per texture, however it was built. */
#define MB_MAX_V 65535
#define MB_MAX_T 65535
static BrmVert g_v[MB_MAX_V] __attribute__((aligned(32)));
static u16 g_i[MB_MAX_T * 3] __attribute__((aligned(32)));
static u8 g_tb[MB_MAX_T]; /* texture slot per triangle */
/* 19-12 (3DS memory): identical vertices (position, uv, colour, bone - the builder makes 4 per quad, so neighbours repeat each other) are
 * merged in mb_finish: ~43 % fewer vertices over the whole island (4 MB on the 3DS), nothing looks different */
#define MB_HASH 131072
static u16 g_vh[MB_HASH];   /* hash -> merged vertex (0xffff: empty) */
static u16 g_remap[MB_MAX_V];

/* baked light: top brightest, sides by facing, matches the ripper's sun roughly */
#define SH_TOP 1.0f
#define SH_PX 0.82f
#define SH_NX 0.62f
#define SH_PZ 0.72f
#define SH_NZ 0.9f

/* 21-12 (the unit tests): a coordinate beyond mb_begin's extent wrapped round (s16) to the other side of the model, and a full
 * builder dropped faces without a word - both are now counted and mb_finish names the model in the log */
static int g_outside, g_dropped;
static s16 fix16(f32 v) {
    long r = lrintf(v);
    if (r > 32767 || r < -32767) { g_outside++; r = r > 0 ? 32767 : -32767; }
    return (s16)r;
}

int mb_begin(MeshBuilder *mb, Arena *a, f32 extent) {
    memset(mb, 0, sizeof *mb);
    mb->a = a;
    mb->v = g_v;
    mb->idx = g_i;
    mb->maxv = MB_MAX_V;
    mb->maxi = MB_MAX_T * 3;
    int frac = 0;
    while (frac < 14 && extent * (f32)(1 << (frac + 1)) < 32000.0f) frac++;
    mb->frac = (s8)frac;
    mb->scale = (f32)(1 << frac);
    mb->uv_scale = 256.0f;
    mb->ntex = 1; /* slot 0 = untextured */
    mb->bmin = v3(1e30f, 1e30f, 1e30f);
    mb->bmax = v3(-1e30f, -1e30f, -1e30f);
    g_outside = g_dropped = 0;
    return 1;
}

void mb_texture(MeshBuilder *mb, u32 tex) {
    for (int i = 0; i < mb->ntex; i++)
        if (mb->texs[i] == tex) {
            mb->bucket = i;
            return;
        }
    if (mb->ntex >= 16) return; /* keep the last slot */
    mb->texs[mb->ntex] = tex;
    mb->bucket = mb->ntex++;
}

static u16 vert(MeshBuilder *mb, Vec3 p, f32 u, f32 t, u32 rgb, f32 shade) {
    BrmVert *v = &mb->v[mb->nv];
    v->pos[0] = fix16(p.x * mb->scale);
    v->pos[1] = fix16(p.y * mb->scale);
    v->pos[2] = fix16(p.z * mb->scale);
    v->uv[0] = (s16)CLAMP(lrintf(u * mb->uv_scale), -32767, 32767);
    v->uv[1] = (s16)CLAMP(lrintf(t * mb->uv_scale), -32767, 32767);
    v->rgba[0] = (u8)MIN(255.0f, ((rgb >> 16) & 255) * shade);
    v->rgba[1] = (u8)MIN(255.0f, ((rgb >> 8) & 255) * shade);
    v->rgba[2] = (u8)MIN(255.0f, (rgb & 255) * shade);
    v->rgba[3] = mb->alpha_rgb ? (u8)(rgb >> 24) : 255;
    v->bone = 0;
    mb->bmin = v3(MIN(mb->bmin.x, p.x), MIN(mb->bmin.y, p.y), MIN(mb->bmin.z, p.z));
    mb->bmax = v3(MAX(mb->bmax.x, p.x), MAX(mb->bmax.y, p.y), MAX(mb->bmax.z, p.z));
    return (u16)mb->nv++;
}

static void emit(MeshBuilder *mb, int slot, Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, f32 u0, f32 v0, f32 u1,
                 f32 v1, u32 rgb, f32 shade) {
    if (mb->nv + 4 > mb->maxv || mb->ni + 6 > mb->maxi) { g_dropped++; return; }
    u16 a = vert(mb, p0, u0, v0, rgb, shade), b = vert(mb, p1, u0, v1, rgb, shade),
        c = vert(mb, p2, u1, v1, rgb, shade), d = vert(mb, p3, u1, v0, rgb, shade);
    u16 *o = mb->idx + mb->ni;
    o[0] = a; o[1] = b; o[2] = c; o[3] = a; o[4] = c; o[5] = d;
    g_tb[mb->ni / 3] = (u8)slot;
    g_tb[mb->ni / 3 + 1] = (u8)slot;
    mb->ni += 6;
}

void mb_quad4(MeshBuilder *mb, const Vec3 p[4], const f32 uv[8], const u32 rgb[4]) {
    if (mb->nv + 4 > mb->maxv || mb->ni + 6 > mb->maxi) { g_dropped++; return; }
    u16 i[4];
    for (int k = 0; k < 4; k++) i[k] = vert(mb, p[k], uv[k * 2], uv[k * 2 + 1], rgb[k], 1.0f);
    u16 *o = mb->idx + mb->ni;
    o[0] = i[0]; o[1] = i[1]; o[2] = i[2]; o[3] = i[0]; o[4] = i[2]; o[5] = i[3];
    g_tb[mb->ni / 3] = (u8)mb->bucket;
    g_tb[mb->ni / 3 + 1] = (u8)mb->bucket;
    mb->ni += 6;
}

void mb_tri(MeshBuilder *mb, const Vec3 p[3], const f32 uv[6], const u32 rgb[3]) {
    if (mb->nv + 3 > mb->maxv || mb->ni + 3 > mb->maxi) { g_dropped++; return; }
    u16 *o = mb->idx + mb->ni;
    for (int k = 0; k < 3; k++) o[k] = vert(mb, p[k], uv[k * 2], uv[k * 2 + 1], rgb[k], 1.0f);
    g_tb[mb->ni / 3] = (u8)mb->bucket;
    mb->ni += 3;
}

static u32 g_plain;
static int g_plain_kind = -1;
#define PLAIN_MIN 1.0f /* (area) */
void mb_plain(u32 tex) { g_plain = tex, g_plain_kind = -1; }
void mb_plain_kind(int kind) { g_plain_kind = kind; }
static int plain_kind(u32 rgb) {
    int r = rgb >> 16 & 255, g = rgb >> 8 & 255, b = rgb & 255, hi = MAX(r, MAX(g, b)), lo = MIN(r, MIN(g, b));
    if ((hi - lo) * 6 < hi) return hi < 200 ? PLAIN_STONE : PLAIN_PAINT;                                            /* grey; white is paint */
    if (r == hi && b == lo && hi < 215 && (g - b) * 4 > (r - b) && (g - b) * 10 < (r - b) * 8) return PLAIN_WOOD; /* brown, tan */
    return PLAIN_PAINT;
}
/* a piece of the surface's 64 x 64 square, the grain along the face's longer side, another piece for every face */
static int plain_quad(MeshBuilder *mb, const Vec3 p[4], u32 rgb, f32 shade) {
    int was = mb->bucket, slot;
    mb_texture(mb, g_plain), slot = mb->bucket, mb->bucket = was;
    if (mb->texs[slot] != g_plain) return 0; /* (no slot left) */
    if (mb->nv + 4 > mb->maxv || mb->ni + 6 > mb->maxi) { g_dropped++; return 1; }
    const f32 UNIT = 5.0f, CELL = 60.0f / 128.0f;
    int kind = g_plain_kind >= 0 ? g_plain_kind : plain_kind(rgb);
    f32 a = MAX(v3_len(v3_sub(p[1], p[0])), v3_len(v3_sub(p[2], p[3]))), b = MAX(v3_len(v3_sub(p[3], p[0])), v3_len(v3_sub(p[2], p[1])));
    int along = a >= b; /* v (the grain) goes p0 -> p1, or p0 -> p3 */
    f32 su = MIN(1.0f, (along ? b : a) / UNIT) * CELL, sv = MIN(1.0f, (along ? a : b) / UNIT) * CELL;
    if (a * b < PLAIN_MIN) su = sv = 0; /* a tiny face: one point of it (atlas.py keeps it even), so its corners are still shared with its neighbours' (memory) */
    int h = a * b < PLAIN_MIN ? 5 : (int)(p[0].x * 13.0f + p[2].z * 29.0f + p[1].y * 7.0f + p[2].x * 5.0f) & 15;
    f32 u = (f32)(kind & 1) * 0.5f + 2.0f / 128.0f + (CELL - su) * (f32)(h & 3) / 3.0f;
    f32 v = (f32)(kind >> 1) * 0.5f + 2.0f / 128.0f + (CELL - sv) * (f32)(h >> 2) / 3.0f;
    u16 i[4];
    for (int k = 0; k < 4; k++) {
        int e1 = k == 1 || k == 2, e3 = k >= 2; /* (this corner: far along p0 -> p1, far along p0 -> p3) */
        i[k] = vert(mb, p[k], u + ((along ? e3 : e1) ? su : 0), v + ((along ? e1 : e3) ? sv : 0), rgb, shade);
    }
    u16 *o = mb->idx + mb->ni;
    o[0] = i[0], o[1] = i[1], o[2] = i[2], o[3] = i[0], o[4] = i[2], o[5] = i[3];
    g_tb[mb->ni / 3] = g_tb[mb->ni / 3 + 1] = (u8)slot;
    mb->ni += 6;
    return 1;
}

void mb_quad(MeshBuilder *mb, Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, u32 rgb, f32 shade) {
    if (g_plain && !mb->alpha_rgb) {
        const Vec3 p[4] = {p0, p1, p2, p3};
        if (plain_quad(mb, p, rgb, shade)) return;
    }
    emit(mb, 0, p0, p1, p2, p3, 0, 0, 0, 0, rgb, shade);
}

void mb_quad_uv(MeshBuilder *mb, Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, f32 u0, f32 v0, f32 u1, f32 v1,
                u32 rgb, f32 shade) {
    emit(mb, mb->bucket, p0, p1, p2, p3, u0, v0, u1, v1, rgb, shade);
}

void mb_box(MeshBuilder *mb, Vec3 n, Vec3 x, u32 rgb) { /* untextured */
    mb_quad(mb, v3(n.x, x.y, n.z), v3(n.x, x.y, x.z), v3(x.x, x.y, x.z), v3(x.x, x.y, n.z), rgb, SH_TOP);
    mb_quad(mb, v3(x.x, n.y, n.z), v3(x.x, x.y, n.z), v3(x.x, x.y, x.z), v3(x.x, n.y, x.z), rgb, SH_PX);
    mb_quad(mb, v3(n.x, n.y, x.z), v3(n.x, x.y, x.z), v3(n.x, x.y, n.z), v3(n.x, n.y, n.z), rgb, SH_NX);
    mb_quad(mb, v3(x.x, n.y, x.z), v3(x.x, x.y, x.z), v3(n.x, x.y, x.z), v3(n.x, n.y, x.z), rgb, SH_PZ);
    mb_quad(mb, v3(n.x, n.y, n.z), v3(n.x, x.y, n.z), v3(x.x, x.y, n.z), v3(x.x, n.y, n.z), rgb, SH_NZ);
}

void mb_box_tiled(MeshBuilder *mb, Vec3 n, Vec3 x, u32 rgb, f32 t) {
    int s = mb->bucket;
    f32 sx = (x.x - n.x) / t, sy = (x.y - n.y) / t, sz = (x.z - n.z) / t, ox = n.x / t, oz = n.z / t;
    emit(mb, s, v3(n.x, x.y, n.z), v3(n.x, x.y, x.z), v3(x.x, x.y, x.z), v3(x.x, x.y, n.z), ox, oz, ox + sx, oz + sz, rgb, SH_TOP);
    emit(mb, s, v3(x.x, n.y, n.z), v3(x.x, x.y, n.z), v3(x.x, x.y, x.z), v3(x.x, n.y, x.z), oz, sy, oz + sz, 0, rgb, SH_PX);
    emit(mb, s, v3(n.x, n.y, x.z), v3(n.x, x.y, x.z), v3(n.x, x.y, n.z), v3(n.x, n.y, n.z), oz + sz, sy, oz, 0, rgb, SH_NX);
    emit(mb, s, v3(x.x, n.y, x.z), v3(x.x, x.y, x.z), v3(n.x, x.y, x.z), v3(n.x, n.y, x.z), ox + sx, sy, ox, 0, rgb, SH_PZ);
    emit(mb, s, v3(n.x, n.y, n.z), v3(n.x, x.y, n.z), v3(x.x, x.y, n.z), v3(x.x, n.y, n.z), ox, sy, ox + sx, 0, rgb, SH_NZ);
}

void mb_brick(MeshBuilder *mb, Vec3 n, Vec3 x, u32 rgb, f32 pitch) {
    mb_box(mb, n, x, rgb);
    int cx = (int)((x.x - n.x) / pitch), cz = (int)((x.z - n.z) / pitch);
    if (cx < 1 || cz < 1 || cx * cz > 64) return; /* studs only where they are cheap */
    f32 ox = n.x + ((x.x - n.x) - cx * pitch) * 0.5f, oz = n.z + ((x.z - n.z) - cz * pitch) * 0.5f;
    f32 r = pitch * 0.3f, hgt = pitch * 0.2f;
    for (int i = 0; i < cx; i++)
        for (int k = 0; k < cz; k++) {
            f32 sx = ox + (i + 0.5f) * pitch, sz = oz + (k + 0.5f) * pitch;
            mb_box(mb, v3(sx - r, x.y, sz - r), v3(sx + r, x.y + hgt, sz + r), rgb);
        }
}

u32 g_mb_bytes[3]; /* (test BRW_MEMMAP: vertices, indices, models built so far) */

Model *mb_finish(MeshBuilder *mb, const char *name) {
    Arena *a = mb->a;
    if (g_outside) LOG("mesh '%s': %d coordinates outside the extent (mb_begin's extent too small: clamped)", name ? name : "?", g_outside);
    if (g_dropped) LOG("mesh '%s': builder full, %d faces dropped", name ? name : "?", g_dropped);
    g_outside = g_dropped = 0;
    if (!mb->nv) return NULL;
    { /* merge identical vertices (in place: a vertex only moves down) */
        memset(g_vh, 0xff, sizeof g_vh);
        int nu = 0;
        for (int i = 0; i < mb->nv; i++) {
            const u8 *vb = (const u8 *)&mb->v[i];
            u32 hh = 2166136261u;
            for (int k = 0; k < (int)sizeof(BrmVert); k++) hh = (hh ^ vb[k]) * 16777619u;
            u32 j = hh & (MB_HASH - 1);
            while (g_vh[j] != 0xffff && memcmp(&mb->v[g_vh[j]], &mb->v[i], sizeof(BrmVert))) j = (j + 1) & (MB_HASH - 1);
            if (g_vh[j] == 0xffff) {
                if (nu != i) mb->v[nu] = mb->v[i];
                g_vh[j] = (u16)nu++;
            }
            g_remap[i] = g_vh[j];
        }
        for (int k = 0; k < mb->ni; k++) mb->idx[k] = g_remap[mb->idx[k]];
        mb->nv = nu;
    }
    /* group triangles by texture slot (counting sort), drop empty slots */
    int count[16] = {0}, np = 0, slot_part[16];
    int ntri = mb->ni / 3;
    for (int t = 0; t < ntri; t++) count[g_tb[t]]++;
    for (int s = 0; s < mb->ntex; s++) slot_part[s] = count[s] ? np++ : -1;
    BrmHeader *h = (BrmHeader *)arena_alloc(a, sizeof *h, 8);
    BrmMat *mat = (BrmMat *)arena_alloc(a, sizeof *mat * np, 4);
    BrmPart *part = (BrmPart *)arena_alloc(a, sizeof *part * np, 4);
    Model *m = (Model *)arena_alloc(a, sizeof *m, 8);
    u32 *tex = (u32 *)arena_alloc(a, sizeof(u32) * np, 4);
    BrmVert *v = (BrmVert *)arena_alloc(a, sizeof(BrmVert) * mb->nv, 32);
    u16 *idx = (u16 *)arena_alloc(a, sizeof(u16) * mb->ni, 32);
    g_mb_bytes[0] += sizeof(BrmVert) * mb->nv, g_mb_bytes[1] += sizeof(u16) * mb->ni, g_mb_bytes[2]++;
    if (!h || !mat || !part || !m || !tex || !v || !idx) return NULL;
    memcpy(v, mb->v, sizeof(BrmVert) * mb->nv);
    u32 first = 0;
    for (int s = 0; s < mb->ntex; s++) {
        int p = slot_part[s];
        if (p < 0) continue;
        memset(&mat[p], 0, sizeof mat[p]);
        mat[p].rgba[0] = mat[p].rgba[1] = mat[p].rgba[2] = mat[p].rgba[3] = 255;
        mat[p].flags = mb->texs[s] ? MAT_TEXTURED : 0;
        tex[p] = mb->texs[s];
        part[p].mat = (u16)p;
        part[p].bone = part[p].pad = 0;
        part[p].first = first;
        part[p].count = 0;
        for (int t = 0; t < ntri; t++)
            if (g_tb[t] == s) {
                memcpy(idx + first + part[p].count, mb->idx + t * 3, 6);
                part[p].count += 3;
            }
        first += part[p].count;
    }
    memset(h, 0, sizeof *h);
    memcpy(h->magic, "BRM1", 4);
    h->nverts = (u32)mb->nv;
    h->nidx = (u32)mb->ni;
    h->nparts = h->nmats = (u16)np;
    h->pos_frac = mb->frac;
    h->uv_frac = 8;
    h->bmin[0] = mb->bmin.x; h->bmin[1] = mb->bmin.y; h->bmin[2] = mb->bmin.z;
    h->bmax[0] = mb->bmax.x; h->bmax[1] = mb->bmax.y; h->bmax[2] = mb->bmax.z;
    f32 r = 0;
    for (int i = 0; i < 8; i++) {
        Vec3 c = v3(i & 1 ? mb->bmax.x : mb->bmin.x, i & 2 ? mb->bmax.y : mb->bmin.y, i & 4 ? mb->bmax.z : mb->bmin.z);
        r = MAX(r, v3_len(c));
    }
    h->radius = r;
    m->h = h;
    m->mats = mat;
    m->parts = part;
    m->verts = v;
    m->idx = idx;
    m->tex = tex;
    m->name = name;
    m->gpu = NULL;
    r_model_upload(m, a);
    return m;
}
