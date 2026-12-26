#include "model.h"

#include <math.h>
#include <string.h>

#include "../render/render.h"

#define TEX_SLOTS 4096 /* power of two, open addressing; at most half full */

typedef struct { u32 hash; u32 handle; } TexSlot;

static struct {
    Arena *arena;
    const char *root;
    TexSlot slots[TEX_SLOTS];
    int count;
} g_tex;

static u32 fnv1a(const char *s) {
    u32 h = 2166136261u;
    while (*s) h = (h ^ (u8)*s++) * 16777619u;
    return h ? h : 1;
}

void texcache_init(Arena *a, const char *data_root) {
    memset(&g_tex, 0, sizeof g_tex);
    g_tex.arena = a;
    g_tex.root = data_root;
}

typedef struct { char magic[4]; u16 w, h; u8 fmt, flags; u16 pad; } BrtHeader;

u32 texcache_get(const char *rel) {
    if (!rel || !rel[0]) return 0;
    u32 h = fnv1a(rel);
    u32 i = h & (TEX_SLOTS - 1);
    while (g_tex.slots[i].hash) {
        if (g_tex.slots[i].hash == h) return g_tex.slots[i].handle;
        i = (i + 1) & (TEX_SLOTS - 1);
    }
    if (g_tex.count >= TEX_SLOTS / 2) return 0;
    char path[256];
    snprintf(path, sizeof path, "%s/%s", g_tex.root, rel);
    /* pixel data only needs to live until uploaded: load, upload, rewind */
    size_t mark = arena_mark(g_tex.arena), size = 0;
    const BrtHeader *t = (const BrtHeader *)arena_load_file(g_tex.arena, path, &size);
    u32 handle = 0;
    if (t && size >= sizeof *t && !memcmp(t->magic, "BRT1", 4))
        /* Wii formats keep pixel data 32-byte aligned (GX DMA) */
        handle = r_texture_create(t->w, t->h, t->fmt, (const u8 *)t + (t->fmt ? 32 : sizeof *t));
    else
        LOG("texture missing: %s", path);
    arena_reset_to(g_tex.arena, mark);
    g_tex.slots[i].hash = h;
    g_tex.slots[i].handle = handle;
    g_tex.count++;
    return handle;
}

/* the 3DS's own 16-bit textures (fmt 2 RGBA5551 / 3 RGBA4, tools/make_3ds.py): 8x8 tiles in Morton order, rows from the top (v = 1) */
static void tex3ds_to_rgba(const u16 *s, int w, int h, int fmt, u8 *buf) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            u32 ty = (u32)(h - 1 - y), mx = (u32)x & 7, my = ty & 7;
            u32 m = (mx & 1) | ((my & 1) << 1) | ((mx & 2) << 1) | ((my & 2) << 2) | ((mx & 4) << 2) | ((my & 4) << 3);
            u16 c = s[((ty >> 3) * (u32)(w >> 3) + ((u32)x >> 3)) * 64 + m];
            u8 *q = buf + ((size_t)y * w + x) * 4;
            if (fmt == 3) q[0] = (u8)((c >> 12) * 17), q[1] = (u8)(((c >> 8) & 15) * 17), q[2] = (u8)(((c >> 4) & 15) * 17), q[3] = (u8)((c & 15) * 17);
            else q[0] = (u8)((c >> 11) * 255 / 31), q[1] = (u8)(((c >> 6) & 31) * 255 / 31), q[2] = (u8)(((c >> 1) & 31) * 255 / 31), q[3] = (c & 1) ? 255 : 0;
        }
}

/* A texture loaded and recoloured (not cached - call once): decodes RGBA8 (PC), the 3DS's 16-bit or the Wii's tiled RGB5A3 into RGBA8,
 * lets `map` change the n pixels, uploads it as a new texture. (Round 55: LEGO Racers' red dome panels made orange.) */
u32 texcache_get_mapped(const char *rel, void (*map)(u8 *rgba, int n)) {
    char path[256];
    snprintf(path, sizeof path, "%s/%s", g_tex.root, rel);
    size_t mark = arena_mark(g_tex.arena), size = 0;
    const BrtHeader *t = (const BrtHeader *)arena_load_file(g_tex.arena, path, &size);
    u32 handle = 0;
    if (t && size >= sizeof *t && !memcmp(t->magic, "BRT1", 4)) {
        int w = t->w, h = t->h;
        u8 *buf = (u8 *)arena_alloc(g_tex.arena, (size_t)w * h * 4, 32);
        if (buf) {
            if (t->fmt == 0) memcpy(buf, (const u8 *)t + sizeof *t, (size_t)w * h * 4);
            else if (t->fmt == 2 || t->fmt == 3) tex3ds_to_rgba((const u16 *)((const u8 *)t + 32), w, h, t->fmt, buf);
            else {
                const u16 *s = (const u16 *)((const u8 *)t + 32);
                for (int ty = 0; ty < h; ty += 4)
                    for (int tx = 0; tx < w; tx += 4)
                        for (int y = ty; y < ty + 4; y++)
                            for (int x = tx; x < tx + 4; x++) {
                                u16 c = *s++;
                                u8 *q = buf + ((size_t)y * w + x) * 4;
                                if (c & 0x8000) q[0] = (u8)(((c >> 10) & 31) * 255 / 31), q[1] = (u8)(((c >> 5) & 31) * 255 / 31), q[2] = (u8)((c & 31) * 255 / 31), q[3] = 255;
                                else q[3] = (u8)(((c >> 12) & 7) * 255 / 7), q[0] = (u8)(((c >> 8) & 15) * 17), q[1] = (u8)(((c >> 4) & 15) * 17), q[2] = (u8)((c & 15) * 17);
                            }
            }
            if (map) map(buf, w * h);
#if defined(GEKKO) || defined(__3DS__)
            handle = r_texture_create_rgba(w, h, buf);
#else
            handle = r_texture_create(w, h, 0, buf); /* (PC: filtered, like the ripped textures) */
#endif
        }
    } else
        LOG("texture missing: %s", path);
    arena_reset_to(g_tex.arena, mark);
    return handle;
}

#include "../core/vmath.h"

f32 model_min_y(const Model *m, const void *bones_, int nbones) {
    const Mat4 *bones = (const Mat4 *)bones_;
    f32 ps = 1.0f / (f32)(1 << m->h->pos_frac), mn = 1e30f;
    for (u32 i = 0; i < m->h->nverts; i++) {
        const BrmVert *v = &m->verts[i];
        Vec3 p = v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps);
        if (bones) p = m4_point(&bones[v->bone < nbones ? v->bone : 0], p);
        mn = MIN(mn, p.y);
    }
    return mn;
}

/* 18-12 (performance, mostly the 3DS: every part is a draw call there, ~11 us each): the parts put in order so that parts with the
 * same texture - above all the untextured ones, whose colour is in the vertices - lie side by side with their indices in one
 * run; the renderer then draws a run of them as one call. The part records stay (code finds parts by material: the face, the
 * textured bits); only their order and `first` change. Untextured first (opaque bodies), then each texture in the order it first
 * came (see-through bits still after the bodies). */
void model_sort_parts(Model *m, Arena *a) {
    const BrmHeader *h = m->h;
    int np = h->nparts;
    if (np < 2 || !m->tex) return;
    size_t mark = arena_mark(a);
    BrmPart *op = (BrmPart *)arena_alloc(a, sizeof(BrmPart) * (size_t)np, 4);
    u16 *oi = (u16 *)arena_alloc(a, sizeof(u16) * (h->nidx ? h->nidx : 1), 2);
    u32 *key = (u32 *)arena_alloc(a, sizeof(u32) * (size_t)np, 4);
    u8 *done = (u8 *)arena_alloc(a, (size_t)np, 1);
    if (!op || !oi || !key || !done) { arena_reset_to(a, mark); return; }
    memcpy(op, m->parts, sizeof(BrmPart) * (size_t)np);
    memcpy(oi, m->idx, sizeof(u16) * h->nidx);
    for (int i = 0; i < np; i++) key[i] = op[i].mat < h->nmats ? m->tex[op[i].mat] : 0, done[i] = 0;
    BrmPart *dp = (BrmPart *)m->parts;
    u16 *di = (u16 *)m->idx;
    u32 at = 0;
    int n = 0;
    for (int pass = 0; pass < 2; pass++) /* (pass 0: the untextured, pass 1: the textured, grouped) */
        for (int i = 0; i < np; i++) {
            if (done[i] || (pass == 0) != (key[i] == 0)) continue;
            for (int j = i; j < np; j++) {
                if (done[j] || key[j] != key[i]) continue;
                if (op[j].first + op[j].count > h->nidx) { arena_reset_to(a, mark); memcpy(dp, op, sizeof(BrmPart) * (size_t)np); memcpy(di, oi, sizeof(u16) * h->nidx); return; }
                dp[n] = op[j];
                dp[n].first = at;
                memcpy(di + at, oi + op[j].first, sizeof(u16) * op[j].count);
                at += op[j].count, done[j] = 1, n++;
            }
        }
    arena_reset_to(a, mark);
}

static Model *model_load_ex(Arena *a, const char *root, const char *rel, f32 sc, f32 sy, f32 dy, f32 neck);
Model *model_load(Arena *a, const char *root, const char *rel) { return model_load_ex(a, root, rel, 1.0f, 1.0f, 0.0f, 0.0f); }
/* 24-12: as model_load, x/z scaled by sc, y by sy and lifted dy before the upload (a driver-builder hat into our head's space) */
Model *model_load_xf(Arena *a, const char *root, const char *rel, f32 sc, f32 sy, f32 dy) { return model_load_ex(a, root, rel, sc, sy, dy, 0.0f); }
/* a minifig head: its neck's lower edge `neck` further down - the head can sit higher without a gap over the torso */
Model *model_load_head(Arena *a, const char *root, const char *rel, f32 sc, f32 neck) { return model_load_ex(a, root, rel, sc, sc, 0.0f, neck); }
static Model *model_load_ex(Arena *a, const char *root, const char *rel, f32 sc, f32 sy, f32 dy, f32 neck) {
    char path[256];
    snprintf(path, sizeof path, "%s/%s", root, rel);
    size_t mark = arena_mark(a), size = 0;
    u8 *blob = (u8 *)arena_load_file(a, path, &size);
    if (!blob || size < sizeof(BrmHeader) || memcmp(blob, "BRM1", 4)) goto fail;
    const BrmHeader *h = (const BrmHeader *)blob;
    size_t off = sizeof *h;
    Model *m = (Model *)arena_alloc(a, sizeof *m, 8);
    if (!m) goto fail;
    m->h = h;
    m->mats = (const BrmMat *)(blob + off);
    off += h->nmats * sizeof(BrmMat);
    m->parts = (const BrmPart *)(blob + off);
    off = ALIGN_UP(off + h->nparts * sizeof(BrmPart), 32);
    m->verts = (const BrmVert *)(blob + off);
    off = ALIGN_UP(off + h->nverts * sizeof(BrmVert), 32);
    m->idx = (const u16 *)(blob + off);
    off += h->nidx * sizeof(u16);
    if (off > size) goto fail;
    if (h->nparts > 1 && strstr(rel, "hats/rk_hat.brm")) /* the king's crown: a flat square with a gold reflection picture stands on top of it - left out */
        for (int i = 0; i < h->nparts; i++) if (m->mats[m->parts[i].mat].flags & MAT_TEXTURED) ((BrmPart *)m->parts)[i].count = 0;
    if (sc != 1.0f || sy != 1.0f || dy != 0.0f) { /* (the blob is the arena's own copy: change it before it is uploaded) */
        f32 ps = (f32)(1 << h->pos_frac);
        BrmVert *wv = (BrmVert *)m->verts;
        for (u32 i = 0; i < h->nverts; i++)
            for (int c = 0; c < 3; c++) {
                f32 q = c == 1 ? (f32)wv[i].pos[c] * sy + dy * ps : (f32)wv[i].pos[c] * sc;
                wv[i].pos[c] = (s16)(q > 32767.0f ? 32767 : q < -32768.0f ? -32768 : lrintf(q));
            }
        BrmHeader *wh = (BrmHeader *)h;
        for (int c = 0; c < 3; c++) wh->bmin[c] = c == 1 ? wh->bmin[c] * sy + dy : wh->bmin[c] * sc, wh->bmax[c] = c == 1 ? wh->bmax[c] * sy + dy : wh->bmax[c] * sc;
        wh->radius = wh->radius * (sc > sy ? sc : sy) + (dy > 0 ? dy : -dy);
    }
    if (neck > 0.0f) {
        f32 ps = (f32)(1 << h->pos_frac);
        BrmVert *wv = (BrmVert *)m->verts;
        for (u32 i = 0; i < h->nverts; i++)
            if ((f32)wv[i].pos[1] < 0.03f * ps) wv[i].pos[1] = (s16)(wv[i].pos[1] - lrintf(neck * ps));
        ((BrmHeader *)h)->bmin[1] -= neck;
    }
    m->tex = (u32 *)arena_alloc(a, sizeof(u32) * (h->nmats ? h->nmats : 1), 4);
    if (!m->tex) goto fail;
    for (int i = 0; i < h->nmats; i++)
        m->tex[i] = (m->mats[i].flags & MAT_TEXTURED) ? texcache_get(m->mats[i].tex) : 0;
    size_t nlen = strlen(rel) + 1;
    char *name = (char *)arena_alloc(a, nlen, 1);
    if (name) memcpy(name, rel, nlen);
    m->name = name;
    m->gpu = NULL;
    model_sort_parts(m, a);
    r_model_upload(m, a);
    return m;
fail:
    LOG("model load failed: %s", path);
    arena_reset_to(a, mark);
    return NULL;
}
