/* Wii GX backend (libogc). Same feature set as render_gl.c.
 * - Vertex arrays are used in place from the loaded BRM blob (indexed, S16 + frac,
 *   so no float conversion); one display list per part is built at load.
 * - Textures are RGB5A3 tiled by the ripper and copied once into a texture pool. */
#include <gccore.h>
#include <string.h>

#include "../asset/model.h"
#include "render.h"
#include "../platform/platform.h"

/* round 69: the skinning cache (as on the 3DS): a figure's pose is held for 1/8 s (stop-motion) and actor_animate keeps
 * the very same bone matrices - so a pose seen again is drawn from the slot it was skinned into. Slots live in MEM2
 * (only if there is room after the main arena); a slot used this frame is never reused (the GPU reads it). */
#define SC_SLOTS 64
#define SC_CAP 1536 /* vertices per slot (bigger models: the per-frame pool) */
#define SC_POS ALIGN_UP(SC_CAP * 12, 32)
#define SC_SIZE (SC_POS + ALIGN_UP(SC_CAP * 4, 32))
static struct { u32 hash, frame; const Model *m; u8 *mem; } g_sc[SC_SLOTS];
static u32 g_frame_no = 1, g_sc_hits, g_sc_miss;

#define TEX_POOL_SIZE (8u << 20)
#define MAX_TEX 2048

static RenderStats g_stats;
static Mtx g_view;
static Arena g_texpool;
static GXTexObj g_tex[MAX_TEX];
static int g_ntex;
static u16 *g_rgba_data[MAX_TEX]; /* (21-12: the pixels of r_texture_create_rgba's textures - r_texture_update_rgba writes them again) */
static int g_w = 640, g_h = 480;
/* per-frame scratch for CPU-skinned positions; the GPU is done with last frame's
 * data because plat_swap waits for GX_DrawDone */
#define SKIN_POOL (1024u << 10) /* skinned vertices per frame (~25 figures fit in 256 KB: the rest vanished) */
static f32 g_skin[SKIN_POOL / 4] __attribute__((aligned(32)));
static u32 g_skin_used;

void *plat_small_alloc(size_t size);
void *plat_big_alloc(size_t size);

static void set_vtx_desc_indexed(void) {
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_INDEX16);
    GX_SetVtxDesc(GX_VA_CLR0, GX_INDEX16);
    GX_SetVtxDesc(GX_VA_TEX0, GX_INDEX16);
}

void r_init(int w, int h) {
    if (plat_big_avail() >= (size_t)SC_SLOTS * SC_SIZE + (1u << 20)) { /* (keep 1 MB of MEM2 spare) */
        u8 *mem = (u8 *)plat_big_alloc((size_t)SC_SLOTS * SC_SIZE);
        for (int i = 0; mem && i < SC_SLOTS; i++) g_sc[i].mem = mem + (size_t)i * SC_SIZE;
    }
    void *pool = plat_small_alloc(TEX_POOL_SIZE); /* MEM1: MEM2 is the world's */
    if (!pool) pool = plat_big_alloc(TEX_POOL_SIZE);
    arena_init(&g_texpool, pool, pool ? TEX_POOL_SIZE : 0, "textures");
    set_vtx_desc_indexed();
    GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_POS, GX_POS_XYZ, GX_F32, 0); /* debug geometry */
    GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetNumChans(1);
    GX_SetNumTexGens(1);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
    GX_SetNumTevStages(1);
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GX_SetCullMode(GX_CULL_NONE); /* TODO: match GL once winding is decided */
    GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
    GX_SetZCompLoc(GX_FALSE); /* depth after alpha test */
    GX_SetAlphaCompare(GX_GREATER, 5, GX_AOP_AND, GX_ALWAYS, 0);
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    GX_SetColorUpdate(GX_TRUE);
    r_resize(w, h);
}

void r_resize(int w, int h) {
    g_w = w;
    g_h = h;
}

u32 r_texture_create(int w, int h, int fmt, const u8 *px) {
    if (fmt != 1 || g_ntex >= MAX_TEX) return 0;
    u32 size = GX_GetTexBufferSize(w, h, GX_TF_RGB5A3, GX_FALSE, 0);
    void *dst = arena_alloc(&g_texpool, size, 32);
    if (!dst) return 0;
    memcpy(dst, px, size);
    DCFlushRange(dst, size);
    GX_InitTexObj(&g_tex[g_ntex], dst, w, h, GX_TF_RGB5A3, GX_REPEAT, GX_REPEAT, GX_FALSE);
    GX_InitTexObjLOD(&g_tex[g_ntex], GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
    return (u32)++g_ntex;
}

typedef struct { void *dl; u32 size; } GXPart;
typedef struct { GXPart *parts; u32 tris; } GXModel;

/* round 74: a model rebuilt at the same address must not hit poses skinned from the old one */
static void sc_forget(const Model *m) { for (int i = 0; i < SC_SLOTS; i++) if (g_sc[i].m == m) g_sc[i].m = NULL; }
void r_model_upload(Model *m, Arena *a) {
    sc_forget(m);
    const BrmHeader *h = m->h;
    GXModel *g = (GXModel *)arena_alloc(a, sizeof *g, 4);
    if (!g) return;
    g->parts = (GXPart *)arena_alloc(a, sizeof(GXPart) * (h->nparts ? h->nparts : 1), 4);
    if (!g->parts) return;
    g->tris = h->nidx / 3;
    DCFlushRange((void *)m->verts, h->nverts * sizeof(BrmVert));
    for (int i = 0; i < h->nparts; i++) {
        const BrmPart *p = &m->parts[i];
        /* 3 attrs * u16 index per vertex + GX_Begin header, rounded to 32 */
        u32 cap = (u32)ALIGN_UP(p->count * 6 + 64, 32);
        void *buf = p->count ? arena_alloc(a, cap, 32) : NULL;
        g->parts[i].dl = buf;
        g->parts[i].size = 0;
        if (!buf) continue;
        DCInvalidateRange(buf, cap);
        GX_BeginDispList(buf, cap);
        GX_Begin(GX_TRIANGLES, GX_VTXFMT0, (u16)p->count);
        for (u32 k = 0; k < p->count; k++) {
            u16 v = m->idx[p->first + k];
            GX_Position1x16(v);
            GX_Color1x16(v);
            GX_TexCoord1x16(v);
        }
        GX_End();
        g->parts[i].size = GX_EndDispList();
    }
    m->gpu = g;
}

static void to_gx_mtx(const Mat4 *m, Mtx out) {
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++) out[r][c] = m->m[c * 4 + r];
}

/* ab = a * b. Our own: libogc's paired-single guMtxConcat reads a constant through the small data register, which linked wrongly
 * with devkitPPC r51 / libogc 3.2 (its 12-bit offset cannot hold it): the whole world was drawn stretched */
static void mtx_concat(const Mtx a, const Mtx b, Mtx ab) {
    for (int r = 0; r < 3; r++) {
        f32 x = a[r][0], y = a[r][1], z = a[r][2];
        ab[r][0] = x * b[0][0] + y * b[1][0] + z * b[2][0];
        ab[r][1] = x * b[0][1] + y * b[1][1] + z * b[2][1];
        ab[r][2] = x * b[0][2] + y * b[1][2] + z * b[2][2];
        ab[r][3] = x * b[0][3] + y * b[1][3] + z * b[2][3] + a[r][3];
    }
}

typedef struct { int on; f32 s, e, n, f; GXColor c; } GXFogSave;
static Mtx44 g_proj;
static GXFogSave g_fog;
void r_model_alpha(u8 a) { /* stage 1: the colour as it is, the alpha x konst alpha */
    if (a < 255) {
        GX_SetTevKColor(GX_KCOLOR0, (GXColor){255, 255, 255, a});
        GX_SetTevKAlphaSel(GX_TEVSTAGE1, GX_TEV_KASEL_K0_A);
        GX_SetTevOrder(GX_TEVSTAGE1, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLORNULL);
        GX_SetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_CPREV);
        GX_SetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_APREV, GX_CA_KONST, GX_CA_ZERO);
        GX_SetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
        GX_SetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
        GX_SetNumTevStages(2);
    } else {
        GX_SetNumTevStages(1);
    }
}

void r_blend_add(int on) { GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, on ? GX_BL_ONE : GX_BL_INVSRCALPHA, GX_LO_CLEAR); }
int r_debug_mode(int m) { (void)m; return 0; }
const char *r_debug_name(int m) { (void)m; return ""; }
void r_gpu_wait(void) {} /* (plat_swap waits for GX_DrawDone) */
void r_depth_near(int on) { GX_SetViewport(0, 0, g_w, g_h, 0, on == 2 ? 0.4f : on ? 0.02f : 1.0f); }
void r_depth_write(int on) { GX_SetZMode(GX_TRUE, GX_LEQUAL, on ? GX_TRUE : GX_FALSE); }

void r_fog(int on) {
    if (!g_fog.on) return;
    if (on)
        GX_SetFog(GX_FOG_LIN, g_fog.s, g_fog.e, g_fog.n, g_fog.f, g_fog.c);
    else
        GX_SetFog(GX_FOG_NONE, 0, 1, 0.1f, 1, g_fog.c);
}

static f32 g_near = 0.5f, g_far = 1000.0f;

/* round 69: what r_draw_model last set up - the next draw of the same model skips the vertex format + arrays, a part with
 * the texture already bound skips the texture/TEV (~1000 draws a frame). Anything else that touches them calls gx_dirty(). */
static const Model *g_last_model;
static u32 g_bound_tex = 0xffffffffu;
static void gx_dirty(void) { g_last_model = NULL, g_bound_tex = 0xffffffffu; }
void r_model_release(Model *m) { if (m) m->gpu = NULL; gx_dirty(); sc_forget(m); } /* (display lists live in the model's arena; a rebuilt model may get the same address) */
void r_model_refresh(Model *m) {
    gx_dirty(), sc_forget(m);
    DCFlushRange((void *)m->verts, m->h->nverts * sizeof(BrmVert)); /* (the lists hold only indices) */
    GX_InvVtxCache();
}

void r_frame_begin(const Mat4 *proj, const Mat4 *view, u32 rgb, f32 fog_start, f32 fog_end) {
    gx_dirty();
    if (++g_frame_no % 600 == 0 && plat_getenv("BRW_SHOT")) LOG("gx: skin cache %u hits, %u skinned", g_sc_hits, g_sc_miss);
    GXColor bg = {(u8)(rgb >> 16), (u8)(rgb >> 8), (u8)rgb, 255};
    GX_SetCopyClear(bg, GX_MAX_Z24);
    GX_SetViewport(0, 0, g_w, g_h, 0, 1);
    GX_SetScissor(0, 0, g_w, g_h);
    /* GL-style projection -> GX (depth range [-w, 0]) */
    f32 A = proj->m[10], B = proj->m[14];
    f32 n = B / (A - 1.0f), f = B / (A + 1.0f);
    Mtx44 p;
    memset(p, 0, sizeof p);
    p[0][0] = proj->m[0];
    p[1][1] = proj->m[5];
    p[2][2] = -n / (f - n);
    p[2][3] = -(f * n) / (f - n);
    p[3][2] = -1.0f;
    GX_LoadProjectionMtx(p, GX_PERSPECTIVE);
    memcpy(g_proj, p, sizeof g_proj);
    to_gx_mtx(view, g_view);
    if (fog_end > fog_start)
        GX_SetFog(GX_FOG_LIN, fog_start, fog_end, n, f, bg);
    else
        GX_SetFog(GX_FOG_NONE, 0, 1, 0.1f, 1, bg);
    g_fog = (GXFogSave){fog_end > fog_start, fog_start, fog_end, n, f, bg};
    g_near = n;
    g_far = f;
    g_stats.draw_calls = g_stats.tris = 0;
    g_skin_used = 0;
}

void (*g_rcap)(const Model *m, const Mat4 *world, const Mat4 *bones, int nbones);
void r_draw_model(const Model *m, const Mat4 *world) {
    if (g_rcap) g_rcap(m, world, NULL, 0);
    const GXModel *g = (const GXModel *)m->gpu;
    if (!g) return;
    const BrmHeader *h = m->h;
    Mtx w, mv;
    to_gx_mtx(world, w);
    mtx_concat(g_view, w, mv);
    GX_LoadPosMtxImm(mv, GX_PNMTX0);
    if (m != g_last_model) {
        GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_S16, (u8)h->pos_frac);
        GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
        GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_S16, (u8)h->uv_frac);
        GX_SetArray(GX_VA_POS, (void *)m->verts[0].pos, sizeof(BrmVert));
        GX_SetArray(GX_VA_CLR0, (void *)m->verts[0].rgba, sizeof(BrmVert));
        GX_SetArray(GX_VA_TEX0, (void *)m->verts[0].uv, sizeof(BrmVert));
        GX_InvVtxCache();
        g_last_model = m;
    }
    u32 bound = g_bound_tex;
    for (int i = 0; i < h->nparts; i++) {
        if (!g->parts[i].size) continue;
        u32 t = m->parts[i].mat < h->nmats ? m->tex[m->parts[i].mat] : 0;
        if (t != bound) {
            if (t) {
                GX_LoadTexObj(&g_tex[t - 1], GX_TEXMAP0);
                GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
            } else {
                GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
            }
            bound = t;
        }
        GX_CallDispList(g->parts[i].dl, g->parts[i].size);
        g_stats.draw_calls++;
    }
    g_bound_tex = bound;
    g_stats.tris += g->tris;
}

void r_draw_ground(f32 s, f32 y, u32 rgb) {
    gx_dirty();
    GX_LoadPosMtxImm(g_view, GX_PNMTX0);
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    u32 c = (rgb << 8) | 0xff;
    GX_Begin(GX_QUADS, GX_VTXFMT1, 4);
    GX_Position3f32(-s, y, -s); GX_Color1u32(c);
    GX_Position3f32(-s, y, s);  GX_Color1u32(c);
    GX_Position3f32(s, y, s);   GX_Color1u32(c);
    GX_Position3f32(s, y, -s);  GX_Color1u32(c);
    GX_End();
    set_vtx_desc_indexed();
    g_stats.draw_calls++;
    g_stats.tris += 2;
}

RenderStats r_frame_end(void) { return g_stats; }
/* Copies the EFB to RAM as RGBA8 (4x4 tiles, AR plane then GB plane per tile)
 * and writes a TGA - works on real hardware and in Dolphin (SD folder sync). */
int r_read_rgb(u8 *dst, int w, int h) { (void)dst; (void)w; (void)h; return 0; }

void r_wii_brighten(void);
int r_screenshot(const char *path, int w, int h) {
    w &= ~3;
    h &= ~3;
    u32 size = GX_GetTexBufferSize(w, h, GX_TF_RGBA8, GX_FALSE, 0);
    size_t mark = arena_mark(&g_texpool);
    u8 *buf = (u8 *)arena_alloc(&g_texpool, size + (size_t)w * h * 3, 32);
    if (!buf) return 0;
    u8 *rgb = buf + size;
    r_wii_brighten(); /* (the picture as the TV gets it) */
    GX_SetTexCopySrc(0, 0, w, h);
    GX_SetTexCopyDst(w, h, GX_TF_RGBA8, GX_FALSE);
    GX_CopyTex(buf, GX_FALSE);
    GX_PixModeSync();
    GX_DrawDone();
    DCInvalidateRange(buf, size);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const u8 *t = buf + ((y >> 2) * (w >> 2) + (x >> 2)) * 64 + (((y & 3) << 2) + (x & 3)) * 2;
            u8 *o = rgb + ((size_t)(h - 1 - y) * w + x) * 3;
            o[0] = t[33]; o[1] = t[32]; o[2] = t[1]; /* B G R */
        }
    int ok = 0;
    FILE *f = fopen(path, "wb");
    if (f) {
        u8 hd[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, (u8)w, (u8)(w >> 8), (u8)h, (u8)(h >> 8), 24, 0};
        ok = fwrite(hd, 1, 18, f) == 18 && fwrite(rgb, 1, (size_t)w * h * 3, f) == (size_t)w * h * 3;
        fclose(f);
    }
    arena_reset_to(&g_texpool, mark);
    return ok;
}

/* RGBA8 -> RGB5A3 4x4 tiles (same packing as the ripper) into the texture pool */
static void rgba_to_5a3(u16 *dst, int w, int h, const u8 *rgba) {
    u16 *o = dst;
    for (int ty = 0; ty < h; ty += 4)
        for (int tx = 0; tx < w; tx += 4)
            for (int y = ty; y < ty + 4; y++)
                for (int x = tx; x < tx + 4; x++) {
                    const u8 *p = rgba + ((size_t)y * w + x) * 4;
                    *o++ = p[3] >= 0xE0 ? (u16)(0x8000 | (p[0] >> 3) << 10 | (p[1] >> 3) << 5 | (p[2] >> 3))
                                        : (u16)((p[3] >> 5) << 12 | (p[0] >> 4) << 8 | (p[1] >> 4) << 4 | (p[2] >> 4));
                }
    DCFlushRange(dst, (u32)w * h * 2);
}
void r_texture_update_rgba(u32 tex, int w, int h, const u8 *rgba) {
    if (!tex || tex > (u32)g_ntex || !g_rgba_data[tex - 1]) return;
    rgba_to_5a3(g_rgba_data[tex - 1], w, h, rgba);
    GX_InvalidateTexAll();
}
void r_texture_repeat(u32 tex) {
    if (tex && tex <= (u32)g_ntex) GX_InitTexObjWrapMode(&g_tex[tex - 1], GX_REPEAT, GX_REPEAT);
}
u32 r_texture_create_rgba(int w, int h, const u8 *rgba) {
    if (g_ntex >= MAX_TEX || (w & 3) || (h & 3)) return 0;
    u32 size = (u32)w * h * 2;
    u16 *dst = (u16 *)arena_alloc(&g_texpool, size, 32);
    if (!dst) return 0;
    rgba_to_5a3(dst, w, h, rgba);
    g_rgba_data[g_ntex] = dst;
    GX_InitTexObj(&g_tex[g_ntex], dst, w, h, GX_TF_RGB5A3, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_InitTexObjLOD(&g_tex[g_ntex], GX_NEAR, GX_NEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
    return (u32)++g_ntex;
}

static void screen_quad(u32 rgb, int sf, int df);
void r_tint_screen(u32 rgb) { screen_quad(rgb, GX_BL_DSTCLR, GX_BL_ZERO); }

/* 14-12: the Wii picture looked darker than PC/3DS on the TV (cheap HDMI adapter) - a small lift
   of the whole finished frame just before it is copied out: x1.08 (dst + dst*0.08), then a light
   "screen" (dst + 0.035*(1-dst)) so the shadows open up a little without greying the blacks much. */
void r_wii_brighten(void) {
    /* (17-12: still dark, at night most - a little more: x1.13 and 0.06) */
    screen_quad(0x212121, GX_BL_DSTCLR, GX_BL_ONE);
    screen_quad(0x0f0f0f, GX_BL_INVDSTCLR, GX_BL_ONE);
}

static void screen_quad(u32 rgb, int sf, int df) {
    gx_dirty();
    Mtx44 o;
    Mtx id;
    guOrtho(o, 0, 1, 0, 1, 0, 1);
    GX_LoadProjectionMtx(o, GX_ORTHOGRAPHIC);
    guMtxIdentity(id);
    id[2][3] = -0.5f;
    GX_LoadPosMtxImm(id, GX_PNMTX0);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_SetFog(GX_FOG_NONE, 0, 1, 0.1f, 1, (GXColor){0, 0, 0, 0});
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_POS, GX_POS_XY, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GX_SetBlendMode(GX_BM_BLEND, sf, df, GX_LO_CLEAR);
    GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    u32 c = (rgb << 8) | 0xff;
    GX_Begin(GX_QUADS, GX_VTXFMT2, 4);
    GX_Position2f32(0, 0); GX_Color1u32(c); GX_TexCoord2f32(0, 0);
    GX_Position2f32(0, 1); GX_Color1u32(c); GX_TexCoord2f32(0, 0);
    GX_Position2f32(1, 1); GX_Color1u32(c); GX_TexCoord2f32(0, 0);
    GX_Position2f32(1, 0); GX_Color1u32(c); GX_TexCoord2f32(0, 0);
    GX_End();
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
    GX_LoadProjectionMtx(g_proj, GX_PERSPECTIVE);
    r_fog(1);
    set_vtx_desc_indexed();
}

void r_begin_2d(int w, int h) {
    gx_dirty();
    Mtx44 o;
    Mtx id;
    guOrtho(o, 0, h, 0, w, 0, 1);
    GX_LoadProjectionMtx(o, GX_ORTHOGRAPHIC);
    guMtxIdentity(id);
    id[2][3] = -0.5f;
    GX_LoadPosMtxImm(id, GX_PNMTX0);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_SetFog(GX_FOG_NONE, 0, 1, 0.1f, 1, (GXColor){0, 0, 0, 0});
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_POS, GX_POS_XY, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
}

void r_quad2d(f32 x, f32 y, f32 w, f32 h, u32 tex, f32 u0, f32 v0, f32 u1, f32 v1, u32 c) {
    gx_dirty();
    if (tex) {
        GX_LoadTexObj(&g_tex[tex - 1], GX_TEXMAP0);
        GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
    } else {
        GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    }
    GX_Begin(GX_QUADS, GX_VTXFMT2, 4);
    GX_Position2f32(x, y);         GX_Color1u32(c); GX_TexCoord2f32(u0, v0);
    GX_Position2f32(x, y + h);     GX_Color1u32(c); GX_TexCoord2f32(u0, v1);
    GX_Position2f32(x + w, y + h); GX_Color1u32(c); GX_TexCoord2f32(u1, v1);
    GX_Position2f32(x + w, y);     GX_Color1u32(c); GX_TexCoord2f32(u1, v0);
    GX_End();
}

void r_end_2d(void) {
    GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
    set_vtx_desc_indexed();
}

static u32 g_skin_tint;
void r_skin_tint(u32 rgb) { g_skin_tint = rgb; }
static unsigned long long g_blush;
void r_skin_blush(unsigned long long bones) { g_blush = bones; }
static u8 g_skin_alpha = 255;
void r_skin_alpha(u8 a) { g_skin_alpha = a; }

void r_draw_skinned(const Model *m, const Mat4 *world, const Mat4 *bones, int nbones) {
    if (g_rcap) g_rcap(m, world, bones, nbones);
    gx_dirty();
    const GXModel *g = (const GXModel *)m->gpu;
    const BrmHeader *h = m->h;
    u32 need = (u32)ALIGN_UP(h->nverts * 12, 32) + (g_skin_tint || g_blush || g_skin_alpha < 255 ? (u32)ALIGN_UP(h->nverts * 4, 32) : 0);
    if (!g) return;
    int want_col = g_skin_tint || g_blush || g_skin_alpha < 255;
    u32 hash = (2166136261u ^ (u32)(uintptr_t)m ^ g_skin_tint * 16777619u) + g_skin_alpha * 2654435761u + (g_blush ? 0x9e3779b1u : 0u);
    {
        const u32 *bw = (const u32 *)bones;
        int nw = MIN(nbones, 64) * 16;
        for (int i = 0; i < nw; i++) hash = (hash ^ bw[i]) * 16777619u;
    }
    f32 *pos = NULL;
    u8 *col = NULL;
    int slot = -1, oldest = 0, cacheable = g_sc[0].mem && h->nverts <= SC_CAP;
    if (cacheable)
        for (int i = 0; i < SC_SLOTS; i++) {
            if (g_sc[i].m == m && g_sc[i].hash == hash) { slot = i; break; }
            if (g_sc[i].frame < g_sc[oldest].frame) oldest = i;
        }
    if (slot >= 0) { /* seen this pose: draw it as it was skinned */
        g_sc[slot].frame = g_frame_no;
        pos = (f32 *)g_sc[slot].mem;
        if (want_col) col = g_sc[slot].mem + SC_POS;
        g_sc_hits++;
        goto draw;
    }
    if (cacheable && g_sc[oldest].frame != g_frame_no) {
        g_sc[oldest].m = m, g_sc[oldest].hash = hash, g_sc[oldest].frame = g_frame_no;
        pos = (f32 *)g_sc[oldest].mem;
        if (want_col) col = g_sc[oldest].mem + SC_POS;
        need = SC_SIZE;
    } else {
        if (g_skin_used + need > SKIN_POOL) {
            static int warned;
            if (!warned++) LOG("render: skin pool full (%u KB) - skinned models skipped this frame", SKIN_POOL >> 10);
            return;
        }
        pos = g_skin + g_skin_used / 4;
        g_skin_used += need;
        if (want_col) col = (u8 *)(pos + ALIGN_UP(h->nverts * 12, 32) / 4);
    }
    g_sc_miss++;
    f32 ps = 1.0f / (f32)(1 << h->pos_frac);
    for (u32 i = 0; i < h->nverts; i++) {
        const BrmVert *v = &m->verts[i];
        Vec3 p = m4_point(&bones[v->bone < nbones ? v->bone : 0], v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps));
        pos[i * 3] = p.x; pos[i * 3 + 1] = p.y; pos[i * 3 + 2] = p.z;
    }
    if (!g_skin_tint && (g_blush || g_skin_alpha < 255)) { /* see-through: the colours with less alpha */
        for (u32 i = 0; i < h->nverts; i++) {
            memcpy(&col[i * 4], m->verts[i].rgba, 4);
            col[i * 4 + 3] = (u8)(col[i * 4 + 3] * g_skin_alpha / 255);
            if (g_blush && r_blush_has(g_blush, m->verts[i].bone)) col[i * 4 + 1] = (u8)(col[i * 4 + 1] * SKIN_BLUSH_G), col[i * 4 + 2] = (u8)(col[i * 4 + 2] * SKIN_BLUSH_B);
        }
    }
    if (g_skin_tint) { /* slime: the vertex colour's brightness times the tint, no textures */
        f32 tr = (f32)((g_skin_tint >> 16) & 255), tg = (f32)((g_skin_tint >> 8) & 255), tb = (f32)(g_skin_tint & 255);
        for (u32 i = 0; i < h->nverts; i++) {
            const u8 *c = m->verts[i].rgba;
            f32 l = 0.45f + 0.75f * (f32)(c[0] + c[1] + c[2]) / 765.0f;
            col[i * 4] = (u8)MIN(255.0f, tr * l);
            col[i * 4 + 1] = (u8)MIN(255.0f, tg * l);
            col[i * 4 + 2] = (u8)MIN(255.0f, tb * l);
            col[i * 4 + 3] = (u8)(c[3] * g_skin_alpha / 255);
        }
    }
    DCFlushRange(pos, need);
draw:;
    Mtx w, mv;
    to_gx_mtx(world, w);
    mtx_concat(g_view, w, mv);
    GX_LoadPosMtxImm(mv, GX_PNMTX0);
    /* same indexed display lists as static models, positions now come as F32 */
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_S16, (u8)h->uv_frac);
    GX_SetArray(GX_VA_POS, pos, 12);
    if (col) GX_SetArray(GX_VA_CLR0, col, 4);
    else GX_SetArray(GX_VA_CLR0, (void *)m->verts[0].rgba, sizeof(BrmVert));
    GX_SetArray(GX_VA_TEX0, (void *)m->verts[0].uv, sizeof(BrmVert));
    GX_InvVtxCache();
    if (g_skin_alpha < 255) GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
    for (int i = 0; i < h->nparts; i++) {
        if (!g->parts[i].size) continue;
        u32 t = m->parts[i].mat < h->nmats && !g_skin_tint ? m->tex[m->parts[i].mat] : 0;
        if (t) {
            GX_LoadTexObj(&g_tex[t - 1], GX_TEXMAP0);
            GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
        } else {
            GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
        }
        GX_CallDispList(g->parts[i].dl, g->parts[i].size);
        g_stats.draw_calls++;
    }
    if (g_skin_alpha < 255) GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
    g_stats.tris += h->nidx / 3;
}


void r_capture(const char *path) { (void)path; } /* (PC only) */
