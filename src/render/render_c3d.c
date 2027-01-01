/* 3DS backend (citro3d, PICA200) - same feature set as render_gx.c / render_gl.c (round 41).
 * - One small vertex shader (c3d_shader.v.pica): the BRM vertices are drawn straight from the loaded blob (s16 position +
 *   uv, u8 colour, scaled in the shader), so nothing is converted at load. The whole game arena lives in the linear heap
 *   (platform_3ds.c), which the GPU reads.
 * - Textures: the PC data (RGBA8 rows) is converted once at load to RGBA5551 / RGBA4 (half the memory), 8x8 Morton tiles,
 *   power-of-two sizes.
 * - Fog: the PICA's fog unit with a table built for our linear start..end.
 * - Skinned figures: positions skinned on the CPU into a per-frame pool (floats), like the Wii.
 * The top screen is 400x240; the GPU's frame buffer is rotated (PerspTilt / OrthoTilt). */
#include <3ds.h>
#include <citro3d.h>
#include <stdio.h>
#include <string.h>

#include "../asset/model.h"
#include "../platform/platform.h"
#include "render.h"
#include "c3d_shader_shbin.h"
#include <stdlib.h>

/* BRW_C3D_SKIP (env.txt) = bits: 1 models, 2 figures, 4 immediate quads, 8 the 2D overlay (finding a real-3DS GPU hang) */
static int g_skip;
/* round 62: a test mode chosen in the pause on a real 3DS (Select), each turns one suspect off - finding the depth/see-through glitch
 * that Azahar does not show */
static int g_dbg, g_fog_dirty;
static const char *k_dbg[] = {"NORMAL", "INGEN TÅGE", "INGEN GENNEMSIGTIGHED", "INGEN DYBDE-SKIFT", "INGEN GLØD", "INGEN SKIN-CACHE",
                              "2D EN AD GANGEN", "INGEN TEKSTURER", "INGEN ALFA-TEST", "GAMMEL TÅGE (PICA)"};
#define NDBG (int)(sizeof k_dbg / sizeof k_dbg[0])
static int g_blend_on;
static void blend_normal(void) {
    if (g_dbg == 2) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    else C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}
int r_debug_mode(int m) {
    if (m >= 0) {
        g_dbg = m % NDBG;
        C3D_AlphaTest(g_dbg != 8, GPU_GREATER, 5);
        blend_normal();
        g_fog_dirty = 1; /* (the fog table again: the fog test modes build it differently) */
    }
    return g_dbg;
}
const char *r_debug_name(int m) { return m >= 0 && m < NDBG ? k_dbg[m] : ""; }

#define MAX_TEX 2048
#define SKIN_POOL (768u << 10) /* skinned vertices per frame (20 bytes each) */
#define SC_SLOTS 64            /* the skinning cache: a pose seen again (the figures pose 12 times a second) is not skinned again */
#define SC_CAP 1536            /* vertices per cache slot (bigger models: the per-frame pool) */

typedef struct { f32 p[3]; s16 uv[2]; u8 c[4]; } SkinVert; /* 20 bytes */
typedef struct { f32 p[3]; f32 uv[2]; u8 c[4]; } Vert2D;  /* 24 bytes: the 2D overlay, batched */
#ifdef BRW_N3DS
#define C3D_CMDBUF_KB 4096
#else
#define C3D_CMDBUF_KB 2048
#endif
#define POOL2D 24576 /* 2D vertices per frame (4096 quads; the icons are a quad per pixel - 6144 could run out: HUD blinking) */

static DVLB_s *g_dvlb;
static shaderProgram_s g_prog;
static int u_proj, u_mv, u_scale, u_fog, u_bones, u_skin = -1;
#define GPU_BONES 28 /* (c3d_shader.v.pica: bones[84]) */
static int g_gpu_skin = 1; /* 18-12: skinning in the vertex shader (BRW_CPU_SKIN=1: the old CPU way) */
static u32 g_gs_draws, g_gs_cpu; /* (test log: figure draws skinned on the GPU / on the CPU) */
static const C3D_Tex *g_fog_tex; /* round 62: the fog ramp (alpha 0 -> 1 along u) on texture unit 1 */
static int g_fog_stage = -1;     /* texenv stage 1: 0 off, 1 fog */
static u32 g_fog_abgr;
static C3D_AttrInfo g_attr_brm, g_attr_skin, g_attr_imm, g_attr_2d;
static Vert2D *g_v2d;
static u32 g_v2d_used, g_v2d_first, g_v2d_peak;
static const C3D_Tex *g_v2d_tex;
static int g_v2d_textured;
static C3D_Tex g_tex[MAX_TEX];
static int g_ntex;
static C3D_RenderTarget *g_target;
static C3D_Mtx g_proj, g_view, g_proj2d;
static C3D_FogLut g_fog;
static f32 g_fog_s = -1, g_fog_e = -1, g_near = 0.5f, g_far = 1000.0f;
static u32 g_fog_rgb;
static int g_fog_on;
static RenderStats g_stats;
static SkinVert *g_skin;
static u32 g_skin_used;
static struct { u32 hash, frame; const Model *m; SkinVert *buf; } g_sc[SC_SLOTS];
static u32 g_frame_no;
static int g_sc_hits, g_sc_miss;
static u64 g_skin_ticks, g_skinned_verts; /* (test log: CPU time in the skinning loop) */
static u32 g_skin_tint;
static int g_in_frame, g_proj_dirty = 1;
/* what the GPU is set to now: every change costs commands (and CPU time on the 3DS) - only send what changed */
static int g_env_mode = -1, g_attr_mode = -1;
static const C3D_Tex *g_bound;
static f32 g_scale[3] = {-1, -1, -1};
static f32 g_scale_w; /* New 3DS: 1 = the 3D world (moved for each eye), 0 = the 2D overlay */
#ifdef BRW_N3DS
/* Stereoscopic 3D (only while the slider is up): the frame's draw commands are recorded ONCE and the GPU runs the same list twice.
 * Nothing in the list says which eye it is for: the frame buffer and the eye's shift (uniform `eye`) are set by two small lists of
 * their own, one before each run. So the CPU does no extra work, only the GPU draws twice. */
#define EYE_SHIFT 0.035f /* how far apart the eyes see the horizon, slider at the top: this x half the screen's width, for each eye */
#define VIEW_MAX 520.0f
#define VIEW_MIN 320.0f    /* (the old 3DS's fixed distance) */
#define VIEW_MIN_3D 200.0f /* (measured on the console: the GPU needs ~26 ms for two pictures at 260 - so 3D goes for a steady 30 a second) */
#define VIEW_MAX_3D 400.0f
f32 stereo_slider(void); /* platform_3ds.c */
static f32 g_px = 1.0f;  /* the projection's x scale */
void C3Di_UpdateContext(void);                /* (citro3d's own: send all state that changed / end the command list so far) */
bool C3Di_SplitFrame(u32 **buf, u32 *size);
static int u_eye;
static C3D_RenderTarget *g_target_r; /* the right eye's picture */
static f32 g_slider, g_focus = 14.0f; /* (g_slider: this frame's; 0 = one picture) */
static u32 *g_eye_list, g_eye_size;   /* the right eye's small list (NULL: this frame is drawn once) */
static f32 g_view_dist = VIEW_MIN;
static double g_t_call, g_t_begun, g_t_end; /* this frame: asked for / begun (the GPU was done) / handed over */
#endif
static void state_reset(void) { g_fog_stage = -1; g_env_mode = g_attr_mode = -1; g_bound = NULL; g_scale[0] = -1; g_proj_dirty = 1; }
static void set_attr(int mode) {
    if (mode == g_attr_mode) return;
    g_attr_mode = mode;
    C3D_SetAttrInfo(mode == 0 ? &g_attr_brm : mode == 1 ? &g_attr_skin : mode == 2 ? &g_attr_imm : &g_attr_2d);
}
static void set_scale(f32 a, f32 b) {
    if (a == g_scale[0] && b == g_scale[1] && g_scale_w == g_scale[2]) return;
    g_scale[0] = a, g_scale[1] = b, g_scale[2] = g_scale_w;
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u_scale, a, b, 1.0f / 255.0f, g_scale_w);
}
static void bind_tex(const C3D_Tex *t) {
    if (t == g_bound) return;
    g_bound = t;
    C3D_TexBind(0, (C3D_Tex *)t);
}
static char g_shot[256];
static u32 *g_shot_buf;
static int g_w = 400, g_h = 240;

#define DISPLAY_TRANSFER_FLAGS \
    (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | \
     GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

/* GL-style column-major Mat4 -> citro3d rows */
static void to_c3d(const Mat4 *m, C3D_Mtx *o) {
    for (int r = 0; r < 4; r++) {
        o->r[r].x = m->m[0 * 4 + r];
        o->r[r].y = m->m[1 * 4 + r];
        o->r[r].z = m->m[2 * 4 + r];
        o->r[r].w = m->m[3 * 4 + r];
    }
}

static void env_textured(int tex) { /* texture x vertex colour, or the colour alone */
    int mode = tex != 0;
    if (mode == g_env_mode) return;
    g_env_mode = mode;
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    if (tex) {
        C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
        C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    } else {
        C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, 0, 0);
        C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    }
}

/* round 62: our own fog - texenv stage 1 = mix(previous, fog colour, ramp texture alpha at texcoord1) (the PICA fog unit drew
 * wrongly on a real 3DS: whitish haze, the cave ceiling looked see-through - Azahar showed nothing) */
static u32 tex_from_rgba(int w, int h, const u8 *px, int clamp_nearest);
static void tex_fill(C3D_Tex *t, int w, int h, const u8 *px, int soft, int alpha);
static void fog_stage(int on) {
    if (!g_fog_tex) on = 0;
    if (on == g_fog_stage) return;
    g_fog_stage = on;
    C3D_TexEnv *env = C3D_GetTexEnv(1);
    C3D_TexEnvInit(env);
    if (on) {
        C3D_TexEnvSrc(env, C3D_RGB, GPU_CONSTANT, GPU_PREVIOUS, GPU_TEXTURE1);
        C3D_TexEnvOpRgb(env, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA);
        C3D_TexEnvFunc(env, C3D_RGB, GPU_INTERPOLATE);
        C3D_TexEnvSrc(env, C3D_Alpha, GPU_PREVIOUS, 0, 0);
        C3D_TexEnvFunc(env, C3D_Alpha, GPU_REPLACE);
        C3D_TexEnvColor(env, g_fog_abgr);
    } else {
        C3D_TexEnvSrc(env, C3D_Both, GPU_PREVIOUS, 0, 0);
        C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    }
}

void r_init(int w, int h) {
    { const char *e = plat_getenv("BRW_C3D_SKIP"); g_skip = e ? atoi(e) : 0; if (g_skip) LOG("c3d: skipping %d", g_skip); }
    g_dvlb = DVLB_ParseFile((u32 *)c3d_shader_shbin, c3d_shader_shbin_size);
    shaderProgramInit(&g_prog);
    shaderProgramSetVsh(&g_prog, &g_dvlb->DVLE[0]);
    C3D_BindProgram(&g_prog);
    u_proj = shaderInstanceGetUniformLocation(g_prog.vertexShader, "projection");
    u_mv = shaderInstanceGetUniformLocation(g_prog.vertexShader, "modelView");
    u_scale = shaderInstanceGetUniformLocation(g_prog.vertexShader, "scale");
    u_fog = shaderInstanceGetUniformLocation(g_prog.vertexShader, "fogp");
    u_bones = shaderInstanceGetUniformLocation(g_prog.vertexShader, "bones");
    { int sl = shaderInstanceGetUniformLocation(g_prog.vertexShader, "skin"); u_skin = sl >= 0x68 ? sl : -1; /* (a bool's location is 0x68 + its number: C3D_BoolUnifSet takes it as it is) */
      if (u_bones < 0 || u_skin < 0 || plat_getenv("BRW_CPU_SKIN")) g_gpu_skin = 0;
      LOG("c3d: skinning on the %s (bones at %d, skin bool %d)", g_gpu_skin ? "GPU" : "CPU", u_bones, u_skin);
      if (u_skin >= 0) C3D_BoolUnifSet(GPU_VERTEX_SHADER, u_skin, false); }
    AttrInfo_Init(&g_attr_brm); /* the BRM vertex: s16 pos[3], s16 uv[2], u8 rgba[4], (u16 bone) - 16 bytes */
    AttrInfo_AddLoader(&g_attr_brm, 0, GPU_SHORT, 3);
    AttrInfo_AddLoader(&g_attr_brm, 1, GPU_SHORT, 2);
    AttrInfo_AddLoader(&g_attr_brm, 2, GPU_UNSIGNED_BYTE, 4);
    AttrInfo_AddLoader(&g_attr_brm, 3, GPU_SHORT, 1); /* the bone (unused): the attributes must fill the whole 16-byte stride -
                                                        * a real 3DS GPU hangs on 14 bytes in a 16-byte vertex (Azahar does not care) */
    AttrInfo_Init(&g_attr_skin); /* skinned: f32 pos[3], s16 uv[2], u8 rgba[4] - 20 bytes */
    AttrInfo_AddLoader(&g_attr_skin, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(&g_attr_skin, 1, GPU_SHORT, 2);
    AttrInfo_AddLoader(&g_attr_skin, 2, GPU_UNSIGNED_BYTE, 4);
    AttrInfo_Init(&g_attr_imm); /* immediate mode (2D, tint quads): 3 x float4 */
    AttrInfo_AddLoader(&g_attr_imm, 0, GPU_FLOAT, 4);
    AttrInfo_AddLoader(&g_attr_imm, 1, GPU_FLOAT, 4);
    AttrInfo_AddLoader(&g_attr_imm, 2, GPU_FLOAT, 4);
    AttrInfo_Init(&g_attr_2d); /* the 2D batch: f32 pos[3], f32 uv[2], u8 rgba[4] */
    AttrInfo_AddLoader(&g_attr_2d, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(&g_attr_2d, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(&g_attr_2d, 2, GPU_UNSIGNED_BYTE, 4);
    g_v2d = (Vert2D *)linearAlloc(POOL2D * sizeof(Vert2D));
    g_target = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(g_target, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
#ifdef BRW_N3DS
    u_eye = shaderInstanceGetUniformLocation(g_prog.vertexShader, "eye");
    g_target_r = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    if (g_target_r) C3D_RenderTargetSetOutput(g_target_r, GFX_TOP, GFX_RIGHT, DISPLAY_TRANSFER_FLAGS);
    LOG("c3d: stereoscopic 3D %s (eye uniform %d)", g_target_r && u_eye >= 0 ? "ready" : "not possible", u_eye);
#endif
    g_skin = (SkinVert *)linearAlloc(SKIN_POOL);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_AlphaTest(true, GPU_GREATER, 5);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    { /* the fog ramp: white, alpha 0 .. 255 along u (linear filter, clamped: before the start no fog, past the end all fog) */
        static u8 px[64 * 8 * 4];
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 64; x++) {
                u8 *q = px + (y * 64 + x) * 4;
                q[0] = q[1] = q[2] = 255, q[3] = (u8)(x * 255 / 63);
            }
        u32 t = tex_from_rgba(64, 8, px, 1);
        if (t) {
            C3D_TexSetFilter(&g_tex[t - 1], GPU_LINEAR, GPU_LINEAR);
            g_fog_tex = &g_tex[t - 1];
            C3D_TexBind(1, (C3D_Tex *)g_fog_tex);
        }
    }
    r_resize(w, h);
}

void r_resize(int w, int h) {
    g_w = w;
    g_h = h;
}

/* ---- textures ---- */
static int pow2(int v) {
    int p = 8;
    while (p < v && p < 1024) p <<= 1;
    return p;
}
static inline u32 morton(u32 x, u32 y) { /* within an 8x8 tile: bits x0 y0 x1 y1 x2 y2 */
    return (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
}
/* rows in OpenGL order (row 0 = v 0); a non power-of-two picture is stretched (nearest) to the next power of two */
static u32 tex_from_rgba(int w, int h, const u8 *px, int clamp_nearest) {
    if (g_ntex >= MAX_TEX || w <= 0 || h <= 0) return 0;
    int W = pow2(w), H = pow2(h), alpha = 0, soft = 0;
    for (int i = 0; i < w * h; i++) {
        u8 a = px[i * 4 + 3];
        if (a < 250) alpha = 1;
        if (a > 8 && a < 248) soft = 1;
    }
    GPU_TEXCOLOR fmt = soft ? GPU_RGBA4 : GPU_RGBA5551;
    C3D_Tex *t = &g_tex[g_ntex];
    if (!C3D_TexInit(t, (u16)W, (u16)H, fmt)) return 0;
    { static u32 kb_all; kb_all += (u32)W * H * 2; /* (test BRW_TEXLOG: what the textures take of the linear heap) */
      if (plat_getenv("BRW_TEXLOG") && (g_ntex % 100 == 0 || W * H >= 128 * 128)) LOG("c3d: texture %d %dx%d, %u KB in all, linear free %u KB", g_ntex, W, H, kb_all >> 10, (unsigned)(linearSpaceFree() >> 10)); }
    tex_fill(t, w, h, px, soft, alpha);
    C3D_TexSetFilter(t, clamp_nearest ? GPU_NEAREST : GPU_LINEAR, clamp_nearest ? GPU_NEAREST : GPU_LINEAR);
    C3D_TexSetWrap(t, clamp_nearest ? GPU_CLAMP_TO_EDGE : GPU_REPEAT, clamp_nearest ? GPU_CLAMP_TO_EDGE : GPU_REPEAT);
    return (u32)++g_ntex;
}
void r_texture_update_rgba(u32 tex, int w, int h, const u8 *rgba) { /* (21-12: the painted sign - opaque, so RGBA5551 as created) */
    if (!tex || tex > (u32)g_ntex) return;
    C3D_Tex *t = &g_tex[tex - 1];
    if (t->fmt != GPU_RGBA5551) return;
    tex_fill(t, w, h, rgba, 0, 0);
}
static void tex_fill(C3D_Tex *t, int w, int h, const u8 *px, int soft, int alpha) {
    int W = t->width, H = t->height;
    u16 *d = (u16 *)t->data;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int sx = x * w / W, sy = y * h / H;
            const u8 *p = px + ((size_t)sy * w + sx) * 4;
            u16 c = soft ? (u16)((p[0] >> 4) << 12 | (p[1] >> 4) << 8 | (p[2] >> 4) << 4 | (p[3] >> 4))
                         : (u16)((p[0] >> 3) << 11 | (p[1] >> 3) << 6 | (p[2] >> 3) << 1 | (!alpha || p[3] >= 128));
            /* the GPU's texture memory starts with the picture's top row of tiles (v = 1) */
            u32 ty = (u32)(H - 1 - y);
            d[((ty >> 3) * (W >> 3) + (x >> 3)) * 64 + morton((u32)x & 7, ty & 7)] = c;
        }
    C3D_TexFlush(t);
}

/* fmt 0: RGBA8 (converted here); 22-12: fmt 2 / 3 = already the GPU's own RGBA5551 / RGBA4, power-of-two, tiled and flipped as
 * tex_fill lays them out (tools/make_3ds.py: half the size of RGBA8 in pack.bin, and no converting while loading) - copied as they are */
u32 r_texture_create(int w, int h, int fmt, const u8 *px) {
    if (fmt == 0) return tex_from_rgba(w, h, px, 0);
    if ((fmt != 2 && fmt != 3) || g_ntex >= MAX_TEX || w != pow2(w) || h != pow2(h)) return 0;
    C3D_Tex *t = &g_tex[g_ntex];
    if (!C3D_TexInit(t, (u16)w, (u16)h, fmt == 3 ? GPU_RGBA4 : GPU_RGBA5551)) return 0;
    memcpy(t->data, px, (size_t)w * h * 2);
    C3D_TexFlush(t);
    C3D_TexSetFilter(t, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(t, GPU_REPEAT, GPU_REPEAT);
    return (u32)++g_ntex;
}
void r_texture_repeat(u32 tex) {
    if (tex && tex <= (u32)g_ntex) C3D_TexSetWrap(&g_tex[tex - 1], GPU_REPEAT, GPU_REPEAT);
}
u32 r_texture_create_rgba(int w, int h, const u8 *rgba) { return tex_from_rgba(w, h, rgba, 1); }

/* ---- models: drawn straight from the blob (no extra data) ---- */
/* round 74: a model rebuilt at the same address (the clothes shop / barracks figures) must not hit poses skinned from the old one */
static struct { const Model *m; int mb; } g_maxb[256]; /* model_max_bone's cache */
static u32 maxb_key(const Model *m) { u32 a = (u32)(uintptr_t)m; return ((a >> 4) ^ (a >> 12) ^ (a >> 20)) & 255; }
static void sc_forget(const Model *m) {
    for (int i = 0; i < SC_SLOTS; i++) if (g_sc[i].m == m) g_sc[i].m = NULL;
    if (g_maxb[maxb_key(m)].m == m) g_maxb[maxb_key(m)].m = NULL; /* (22-12: a model rebuilt at the same address kept its old highest bone) */
}
void r_model_release(Model *m) { if (m) m->gpu = NULL; sc_forget(m); }
void r_model_refresh(Model *m) {
    sc_forget(m);
    GSPGPU_FlushDataCache(m->verts, m->h->nverts * sizeof(BrmVert)); /* (cars have no bones: no copy of the vertices) */
}

/* 18-12, GPU skinning: a model whose vertices use bone 28 or higher (the figures' bodies: up to 31 bones, but only ~20 of them carry
 * vertices) gets a copy of its vertices with the bones numbered over the ones used - the shader has room for 28. */
typedef struct { BrmVert *verts; const BrmVert *src; u8 map[GPU_BONES]; u8 n; } GpuSkin; /* (src: the vertices copied - a model struct copied with other vertices goes to the CPU way) */
#define GS_PLAIN ((void *)1) /* bones as they are */
#define GS_CPU ((void *)2)   /* more than 28 bones used: CPU skinning */
void r_model_upload(Model *m, Arena *a) {
    sc_forget(m);
    GSPGPU_FlushDataCache(m->verts, m->h->nverts * sizeof(BrmVert));
    GSPGPU_FlushDataCache(m->idx, m->h->nidx * sizeof(u16));
    m->gpu = GS_PLAIN;
    u32 nv = m->h->nverts;
    int maxb = 0;
    for (u32 i = 0; i < nv; i++) maxb = MAX(maxb, (int)m->verts[i].bone);
    if (maxb < GPU_BONES) return;
    if (maxb >= 256) { m->gpu = GS_CPU; return; } /* (not a figure: the beam etc.) */
    s16 to[256];
    memset(to, -1, sizeof to);
    int n = 0;
    for (u32 i = 0; i < nv; i++) {
        int b = m->verts[i].bone;
        if (to[b] < 0) { if (n == GPU_BONES) { m->gpu = GS_CPU; return; } to[b] = (s16)n++; }
    }
    GpuSkin *g = a ? arena_alloc(a, sizeof *g, 8) : NULL;
    BrmVert *v = g ? arena_alloc(a, nv * sizeof(BrmVert), 32) : NULL;
    if (!v) { m->gpu = GS_CPU; return; }
    memcpy(v, m->verts, nv * sizeof(BrmVert));
    for (u32 i = 0; i < nv; i++) v[i].bone = (u16)to[v[i].bone];
    for (int b = 0; b < 256; b++) if (to[b] >= 0) g->map[to[b]] = (u8)b;
    g->n = (u8)n, g->verts = v, g->src = m->verts;
    GSPGPU_FlushDataCache(v, nv * sizeof(BrmVert));
    m->gpu = g;
}

/* the PICA fog table for linear fog start..end (depth 0 = far .. 1 = near) */
static void fog_table(f32 s, f32 e, f32 n, f32 f) {
    float data[256];
    for (int i = 0; i <= 128; i++) {
        f32 z = FogLut_CalcZ(i / 128.0f, n, f);
        f32 v = e > s ? CLAMP((e - z) / (e - s), 0.0f, 1.0f) : 1.0f;
        if (i < 128) data[i] = v;
        if (i > 0) data[i + 127] = v - data[i - 1];
    }
    FogLut_FromArray(&g_fog, data);
    C3D_FogLutBind(&g_fog);
}

void r_blend_add(int on) {
    g_blend_on = on;
    if (!on) { blend_normal(); return; }
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_SRC_ALPHA, GPU_ONE);
}
/* round 62: a change of the depth write mask mid-frame: flush the PICA's frame buffer cache first (a real 3DS lost the depth
 * writes after a toggle - Azahar does not emulate the cache) */
static int g_dmask = 1;
static void depth_mask(int on) {
    if (on == g_dmask || g_dbg == 3) return;
    g_dmask = on;
    GPUCMD_AddWrite(GPUREG_FRAMEBUFFER_FLUSH, 1);
    C3D_DepthTest(true, GPU_GREATER, on ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
}
void r_depth_write(int on) { depth_mask(on); }
/* (no depth-range / depth-mask tricks mid-frame on a real 3DS: round 62) - round 69: instead the projection's z row is squeezed
 * towards the near end, so the designer's figure is drawn in front of a wall the camera is pressed against */
static int g_near_on;
void r_depth_near(int on) {
    if (g_near_on == on) return;
    g_near_on = on;
    g_proj_dirty = 1;
}
void r_fog(int on) {
    int f = on && g_fog_on && g_dbg != 1;
    C3D_FogGasMode(f && g_dbg == 9 ? GPU_FOG : GPU_NO_FOG, GPU_PLAIN_DENSITY, false); /* (9: the old PICA fog, for comparison) */
    fog_stage(f && g_dbg != 9);
}


#ifdef BRW_N3DS
f32 r_view_dist(void) { return g_view_dist; }
f32 r_stereo(void) { return g_slider; }
void r_stereo_focus(f32 dist) { /* (eased: the camera jumps closer when a wall is in the way) */
    if (dist > 0.0f && dist < 1e6f) g_focus += (CLAMP(dist, 4.0f, 40.0f) - g_focus) * 0.1f;
}
static void stereo_frame_start(void) { /* the GPU is done with the last frame, its picture swapped in: the mode may change now */
    f32 s = stereo_slider();
    g_slider = g_target_r && u_eye >= 0 ? s : 0.0f;
    if ((g_slider > 0.0f) != gfxIs3D()) gfxSet3D(g_slider > 0.0f);
    g_eye_list = NULL;
    /* the log: every time 3D goes on or off, and 10 frames later what the screen itself is set to (format bit 5 = 3D; two pictures) */
    static int was = -1, check;
    int on = g_slider > 0.0f;
    if (on != was) {
        was = on, check = 10;
        LOG("3D: %s (slider %.2f, console's own %.2f)", on ? "on" : "off", s, osGet3DSliderState());
    } else if (check && --check == 0) {
        u32 fmt = 0, l = 0, r = 0;
        GSPGPU_ReadHWRegs(0x400470, &fmt, 4), GSPGPU_ReadHWRegs(0x400468, &l, 4), GSPGPU_ReadHWRegs(0x400494, &r, 4);
        LOG("3D: the top screen: format %05x (3D %s), left %08x, right %08x", (unsigned)fmt, fmt & 0x20 ? "yes" : "no", (unsigned)l, (unsigned)r);
    }
}
/* one eye's small list: its frame buffer and shift + everything the frame's list changes on its way back to how it starts */
static void eye_state(C3D_RenderTarget *t, f32 e) {
    C3D_FrameDrawOn(t);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    for (int i = 0; i < 3; i++) C3D_GetTexEnv(i); /* (marks it changed: sent again) */
    if (u_skin >= 0) C3D_BoolUnifSet(GPU_VERTEX_SHADER, u_skin, false);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u_eye, e, e / g_focus, 0, 0);
    C3Di_UpdateContext();
}
static void stereo_setup(f32 px) { /* px: the projection's x scale */
    g_px = px;
    if (g_slider <= 0.0f) { C3D_FVUnifSet(GPU_VERTEX_SHADER, u_eye, 0, 0, 0, 0); return; }
    f32 e = g_slider * EYE_SHIFT * g_focus / px;
    eye_state(g_target, e);
    C3D_FrameSplit(0);
    eye_state(g_target_r, -e); /* (run between the two runs of the frame's list: c3d_present) */
    C3Di_SplitFrame(&g_eye_list, &g_eye_size);
}
static void stereo_present(void) { /* the frame's list for the left eye, the right eye's state, the same list again */
    u32 *buf, size;
    if (!g_eye_list || !C3Di_SplitFrame(&buf, &size)) return;
    GX_ProcessCommandList(buf, size * 4, 0);
    GX_ProcessCommandList(g_eye_list, g_eye_size * 4, 0);
    GX_ProcessCommandList(buf, size * 4, 0);
    g_eye_list = NULL;
}
/* The view distance follows the frame time: the drawing (CPU), then the longer of the next update (CPU) and the GPU must fit in 1/60 s.
 * Room to spare = see further; too slow = the fog comes closer, a little at a time. In 3D the GPU draws two pictures: 1/30 s. */
static void view_adapt(void) {
    static f32 need = 14.0f, sum[3];
    static int n;
    static double t0;
    if (g_t_end <= 0.0) return;
    f32 draw = (f32)(g_t_end - g_t_begun) * 1000.0f, upd = (f32)(g_t_call - g_t_end) * 1000.0f, gpu = C3D_GetDrawingTime();
    const int d3 = g_slider > 0.0f;
    static int was3;
    f32 lo = d3 ? VIEW_MIN_3D : VIEW_MIN, hi = d3 ? VIEW_MAX_3D : VIEW_MAX, now = draw + MAX(upd, gpu);
    if (d3 != was3) was3 = d3, need = d3 ? 30.0f : 15.0f; /* (measure afresh: neither further nor nearer yet) */
    const char *e = plat_getenv("BRW_VIEW"); /* (test: a fixed distance; "auto" = as in the game) */
    int adapt = e ? !strcmp(e, "auto") : !plat_getenv("BRW_SHOT");
    if (!adapt) g_view_dist = e ? (f32)atof(e) : VIEW_MAX;
    else {
        need += (MIN(now, 40.0f) - need) * 0.05f; /* (one long frame - loading a voice - changes nothing) */
        if (need > (d3 ? 31.0f : 16.0f)) g_view_dist -= 1.0f;
        else if (need < (d3 ? 28.0f : 14.0f)) g_view_dist += 0.3f;
        g_view_dist = CLAMP(g_view_dist, lo, hi);
    }
    sum[0] += draw, sum[1] += upd, sum[2] += gpu;
    if (++n == 1800 || (n == 120 && plat_getenv("BRW_SHOT"))) { /* (about every 30 s: how the real console does) */
        LOG("new3ds: %.1f fps, draw %.1f + max(update %.1f, GPU %.1f) ms, view %.0f, 3D slider %.2f, focus %.0f, commands %.0f %%", n / MAX(g_t_call - t0, 0.001),
            sum[0] / n, sum[1] / n, sum[2] / n, g_view_dist, g_slider, g_focus, C3D_GetCmdBufUsage() * 100.0f);
        n = 0, sum[0] = sum[1] = sum[2] = 0;
    }
    if (!n || t0 == 0.0) t0 = g_t_call;
}
#endif
double g_r_wait;
static void frame_start(void);
static void r_frame_setup(const Mat4 *proj, const Mat4 *view, u32 rgb, f32 fog_start, f32 fog_end);
void r_gpu_wait(void) { if (g_frame_no > 0) frame_start(); } /* (the next frame begins here: C3D_FrameBegin waits for the GPU to finish the last
                                                              * one; not while loading - the slideshow may be drawing) */
void r_frame_begin(const Mat4 *proj, const Mat4 *view, u32 rgb, f32 fog_start, f32 fog_end) {
    frame_start();
    r_frame_setup(proj, view, rgb, fog_start, fog_end);
}
static void frame_start(void) {
    if (!g_in_frame) {
        static double wait_sum;
        static int wait_n;
        double t0 = plat_time();
        if (g_frame_no < 3) LOG("c3d: frame %d begin (waiting for the GPU)", g_frame_no + 1); /* (a real 2DS hung at the start) */
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        if (g_frame_no < 3) LOG("c3d: frame %d begun", g_frame_no + 1);
#ifdef BRW_N3DS
        g_t_call = t0, stereo_frame_start(), view_adapt(), g_t_begun = plat_time();
#endif
        wait_sum += plat_time() - t0;
        { extern double g_r_wait; g_r_wait = plat_time() - t0; } /* (test: this frame's wait - drive.c's frame histogram) */
        if (++wait_n % 60 == 0 && plat_getenv("BRW_SHOT")) LOG("c3d: waited for the GPU %.2f ms a frame", wait_sum / 60.0 * 1000.0), wait_sum = 0;
        g_in_frame = 1;
        g_skin_used = 0;
        if (g_v2d_used > g_v2d_peak) g_v2d_peak = g_v2d_used;
        if (g_frame_no % 120 == 0 && plat_getenv("BRW_SHOT")) LOG("c3d: 2D peak %u of %u vertices", g_v2d_peak, POOL2D);
        g_v2d_used = g_v2d_first = 0;
        g_frame_no++;
        if (g_frame_no % 120 == 0 && plat_getenv("BRW_SHOT")) LOG("c3d: skin cache %d hits, %d skinned (%llu verts, %.2f ms a frame skinning); figure draws: %u on the GPU, %u on the CPU", g_sc_hits, g_sc_miss, (unsigned long long)g_skinned_verts, (double)g_skin_ticks / SYSCLOCK_ARM11 * 1000.0 / 120.0, g_gs_draws, g_gs_cpu), g_sc_hits = g_sc_miss = 0, g_skin_ticks = g_skinned_verts = 0, g_gs_draws = g_gs_cpu = 0;
    }
}
static void r_frame_setup(const Mat4 *proj, const Mat4 *view, u32 rgb, f32 fog_start, f32 fog_end) {
    state_reset();
    C3D_RenderTargetClear(g_target, C3D_CLEAR_ALL, (rgb << 8) | 0xff, 0);
#ifdef BRW_N3DS
    if (g_slider > 0.0f) C3D_RenderTargetClear(g_target_r, C3D_CLEAR_ALL, (rgb << 8) | 0xff, 0);
#endif
    C3D_FrameDrawOn(g_target);
    C3D_BindProgram(&g_prog);
    f32 A = proj->m[10], B = proj->m[14];
    f32 n = B / (A - 1.0f), f = B / (A + 1.0f), fovy = 2.0f * atanf(1.0f / proj->m[5]);
    Mtx_PerspTilt(&g_proj, fovy, C3D_AspectRatioTop, n, f, false);
    g_proj_dirty = 1;
    to_c3d(view, &g_view);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
    g_dmask = 1;
    g_fog_rgb = ((rgb & 0xff) << 16) | (rgb & 0xff00) | ((rgb >> 16) & 0xff); /* (the fog colour is BGR) */
    C3D_FogColor(g_fog_rgb);
    g_fog_abgr = 0xff000000u | g_fog_rgb;
    if (fog_end > fog_start) C3D_FVUnifSet(GPU_VERTEX_SHADER, u_fog, -1.0f / (fog_end - fog_start), -fog_start / (fog_end - fog_start), 0, 0);
    if (g_fog_tex) C3D_TexBind(1, (C3D_Tex *)g_fog_tex);
    g_fog_on = fog_end > fog_start;
    if (g_fog_on && (g_fog_dirty || fog_start != g_fog_s || fog_end != g_fog_e || n != g_near || f != g_far)) {
        fog_table(fog_start, fog_end, n, f);
        g_fog_s = fog_start, g_fog_e = fog_end, g_fog_dirty = 0;
    }
    g_near = n, g_far = f;
#ifdef BRW_N3DS
    stereo_setup(proj->m[0]);
    g_fog_stage = -1; /* (sent again by the frame's own list) */
#endif
    r_fog(1);
    g_stats.draw_calls = g_stats.tris = 0;
}

static void set_mv(const Mat4 *world) {
    g_scale_w = 1.0f;
    C3D_Mtx w, mv;
    to_c3d(world, &w);
    Mtx_Multiply(&mv, &g_view, &w);
    if (g_proj_dirty) { /* (only when it changed) */
        if (g_near_on) {
            C3D_Mtx np = g_proj;
            /* (PICA clip z runs -1 (near) .. 0 (far), the depth map flips it: squeeze z into the near 2 %: z' = 0.02 z - 0.98 w) */
            f32 k = g_near_on == 2 ? 0.4f : 0.02f; /* (2: the toilet's mirror - a wider slice) */
            for (int i = 0; i < 4; i++) np.r[2].c[i] = k * g_proj.r[2].c[i] - (1.0f - k) * g_proj.r[3].c[i];
            C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_proj, &np);
        } else C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_proj, &g_proj);
        g_proj_dirty = 0;
    }
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_mv, &mv);
}

static void draw_parts(const Model *m) {
    const BrmHeader *h = m->h;
    u32 bound = 0xffffffffu;
    for (int i = 0; i < h->nparts; i++) {
        const BrmPart *p = &m->parts[i];
        if (!p->count) continue;
        u32 t = p->mat < h->nmats ? m->tex[p->mat] : 0;
        if (t != bound) {
            if (t) bind_tex(&g_tex[t - 1]);
            env_textured(t != 0 && g_dbg != 7);
            bound = t;
        }
        u32 cnt = p->count; /* (18-12: the next parts with the same texture, their indices right after: one call - model_sort_parts) */
        while (i + 1 < h->nparts) {
            const BrmPart *q = &m->parts[i + 1];
            u32 tq = q->mat < h->nmats ? m->tex[q->mat] : 0;
            if (tq != t || q->first != p->first + cnt) break;
            cnt += q->count, i++;
        }
        C3D_DrawElements(GPU_TRIANGLES, (int)cnt, C3D_UNSIGNED_SHORT, m->idx + p->first);
        g_stats.draw_calls++;
    }
    g_stats.tris += h->nidx / 3;
}

void (*g_rcap)(const Model *m, const Mat4 *world, const Mat4 *bones, int nbones);
void r_draw_model(const Model *m, const Mat4 *world) {
    if (g_rcap) g_rcap(m, world, NULL, 0);
    if (!m->gpu || (g_skip & 1) || (g_dbg == 4 && g_blend_on)) return;
    const BrmHeader *h = m->h;
    set_mv(world);
    set_scale(1.0f / (f32)(1 << h->pos_frac), 1.0f / (f32)(1 << h->uv_frac));
    set_attr(0);
    C3D_BufInfo *bi = C3D_GetBufInfo();
    BufInfo_Init(bi);
    BufInfo_Add(bi, m->verts, sizeof(BrmVert), 4, 0x3210);
    draw_parts(m);
}

void r_skin_tint(u32 rgb) { g_skin_tint = rgb; }
static unsigned long long g_blush;
void r_skin_blush(unsigned long long bones) { g_blush = bones; }
void r_model_alpha(u8 a) { /* texenv stage 2 (after the fog): the colour as it is, the alpha x the constant's */
    static u8 cur = 255;
    if (a == cur) return;
    cur = a;
    C3D_TexEnv *env = C3D_GetTexEnv(2);
    C3D_TexEnvInit(env);
    if (a < 255) {
        C3D_TexEnvSrc(env, C3D_RGB, GPU_PREVIOUS, 0, 0);
        C3D_TexEnvFunc(env, C3D_RGB, GPU_REPLACE);
        C3D_TexEnvSrc(env, C3D_Alpha, GPU_PREVIOUS, GPU_CONSTANT, 0);
        C3D_TexEnvFunc(env, C3D_Alpha, GPU_MODULATE);
        C3D_TexEnvColor(env, (u32)a << 24);
    }
}
static u8 g_skin_alpha = 255;
void r_skin_alpha(u8 a) { g_skin_alpha = a; }

/* the highest bone a model's vertices use (cached by model; a vertex past the bones given goes to the CPU way) */
static int model_max_bone(const Model *m) {
    u32 k = maxb_key(m); /* (22-12: mixed address bits - models 4 KB apart shared a slot and scanned their vertices on every draw) */
    if (g_maxb[k].m == m) return g_maxb[k].mb;
    int mb = 0;
    for (u32 i = 0; i < m->h->nverts; i++) mb = MAX(mb, (int)m->verts[i].bone);
    g_maxb[k].m = m, g_maxb[k].mb = mb;
    return mb;
}

void r_draw_skinned(const Model *m, const Mat4 *world, const Mat4 *bones, int nbones) {
    if (g_rcap) g_rcap(m, world, bones, nbones);
    if (g_skip & 2) return;
    const BrmHeader *h = m->h;
    /* 18-12 (speed): on the GPU - the model's own vertices (as r_draw_model) + its bone matrices as uniforms; the shader moves each
     * vertex by its bone. No CPU skinning, no cache. Tinted / see-through figures (colours changed per vertex) stay on the CPU. */
    const GpuSkin *gs = (m->gpu != GS_PLAIN && m->gpu != GS_CPU) ? (const GpuSkin *)m->gpu : NULL;
    int gpu_ok = gs ? gs->src == m->verts && gs->map[gs->n - 1] < nbones && model_max_bone(m) < nbones : m->gpu == GS_PLAIN && nbones <= GPU_BONES && model_max_bone(m) < nbones;
    if (g_gpu_skin && gpu_ok && !g_skin_tint && !g_blush && g_skin_alpha == 255 && nbones > 0 && g_dbg != 5) {
        set_mv(world);
        set_scale(1.0f / (f32)(1 << h->pos_frac), 1.0f / (f32)(1 << h->uv_frac));
        set_attr(0);
        C3D_BufInfo *bi = C3D_GetBufInfo();
        BufInfo_Init(bi);
        BufInfo_Add(bi, gs ? gs->verts : m->verts, sizeof(BrmVert), 4, 0x3210);
        int nb = gs ? gs->n : nbones;
        C3D_FVec *u = C3D_FVUnifWritePtr(GPU_VERTEX_SHADER, u_bones, nb * 3);
        for (int b = 0; b < nb; b++) {
            const f32 *q = bones[gs ? gs->map[b] : b].m;
            for (int r = 0; r < 3; r++) u[b * 3 + r] = FVec4_New(q[r], q[4 + r], q[8 + r], q[12 + r]);
        }
        C3D_BoolUnifSet(GPU_VERTEX_SHADER, u_skin, true);
        draw_parts(m);
        C3D_BoolUnifSet(GPU_VERTEX_SHADER, u_skin, false);
        g_gs_draws++;
        return;
    }
    g_gs_cpu++;
    if (plat_getenv("BRW_SHOT")) { static int seen[8], ns; int key = nbones * 1000 + (g_gpu_skin ? model_max_bone(m) : 0); int k = 0;
        while (k < ns && seen[k] != key) k++;
        if (k == ns && ns < 8) { seen[ns++] = key; LOG("c3d: CPU skinning: %s - %d bones given, its vertices use up to bone %d (tint %d, alpha %d)", m->name ? m->name : "?", nbones, model_max_bone(m), g_skin_tint != 0, g_skin_alpha); } }
    if (!g_skin || (h->nverts > SC_CAP && g_skin_used + h->nverts > SKIN_POOL / sizeof(SkinVert))) {
        static int warned;
        if (!warned++) LOG("render: skin pool full - skinned models skipped this frame");
        return;
    }
    /* the pose's fingerprint: the bone matrices (+ model, tint) */
    u32 hash = (2166136261u ^ (u32)(uintptr_t)m ^ g_skin_tint * 16777619u) + g_skin_alpha * 2654435761u + (g_blush ? 0x9e3779b1u : 0u);
    {
        const u32 *bw = (const u32 *)bones;
        int nw = MIN(nbones, 64) * 16;
        for (int i = 0; i < nw; i++) hash = (hash ^ bw[i]) * 16777619u;
    }
    SkinVert *o = NULL;
    int slot = -1, oldest = 0;
    if (h->nverts <= SC_CAP && g_dbg != 5)
        for (int i = 0; i < SC_SLOTS; i++) {
            if (g_sc[i].buf && g_sc[i].hash == hash && g_sc[i].m == m) { slot = i; break; }
            if (g_sc[i].frame < g_sc[oldest].frame) oldest = i;
        }
    if (slot >= 0) { /* seen this pose: draw it as it was skinned */
        g_sc[slot].frame = g_frame_no;
        o = g_sc[slot].buf;
        g_sc_hits++;
        goto draw;
    }
    if (h->nverts <= SC_CAP && g_dbg != 5 && g_sc[oldest].frame != g_frame_no) { /* (never a slot the GPU still reads this frame) */
        if (!g_sc[oldest].buf) g_sc[oldest].buf = (SkinVert *)linearAlloc(SC_CAP * sizeof(SkinVert));
        if (g_sc[oldest].buf) {
            g_sc[oldest].hash = hash, g_sc[oldest].m = m, g_sc[oldest].frame = g_frame_no;
            o = g_sc[oldest].buf;
        }
    }
    if (!o) {
        if (g_skin_used + h->nverts > SKIN_POOL / sizeof(SkinVert)) return; /* (the pool is full this frame) */
        o = g_skin + g_skin_used;
        g_skin_used += h->nverts;
    }
    g_sc_miss++;
    u64 t0_ = svcGetSystemTick();
    f32 ps = 1.0f / (f32)(1 << h->pos_frac);
    f32 tr = (f32)((g_skin_tint >> 16) & 255), tg = (f32)((g_skin_tint >> 8) & 255), tb = (f32)(g_skin_tint & 255);
    for (u32 i = 0; i < h->nverts; i++) {
        const BrmVert *v = &m->verts[i];
        Vec3 p = m4_point(&bones[v->bone < nbones ? v->bone : 0], v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps));
        o[i].p[0] = p.x, o[i].p[1] = p.y, o[i].p[2] = p.z;
        o[i].uv[0] = v->uv[0], o[i].uv[1] = v->uv[1];
        if (g_skin_tint) { /* slime: the vertex colour's brightness times the tint, no textures */
            f32 l = 0.45f + 0.75f * (f32)(v->rgba[0] + v->rgba[1] + v->rgba[2]) / 765.0f;
            o[i].c[0] = (u8)MIN(255.0f, tr * l), o[i].c[1] = (u8)MIN(255.0f, tg * l), o[i].c[2] = (u8)MIN(255.0f, tb * l);
            o[i].c[3] = (u8)(v->rgba[3] * g_skin_alpha / 255);
        } else {
            memcpy(o[i].c, v->rgba, 4);
            if (g_skin_alpha < 255) o[i].c[3] = (u8)(v->rgba[3] * g_skin_alpha / 255);
            if (g_blush && r_blush_has(g_blush, v->bone)) o[i].c[1] = (u8)(o[i].c[1] * SKIN_BLUSH_G), o[i].c[2] = (u8)(o[i].c[2] * SKIN_BLUSH_B);
        }
    }
    GSPGPU_FlushDataCache(o, h->nverts * sizeof(SkinVert));
    g_skin_ticks += svcGetSystemTick() - t0_, g_skinned_verts += h->nverts;
draw:
    set_mv(world);
    set_scale(1.0f, 1.0f / (f32)(1 << h->uv_frac));
    set_attr(1);
    C3D_BufInfo *bi = C3D_GetBufInfo();
    BufInfo_Init(bi);
    BufInfo_Add(bi, o, sizeof(SkinVert), 3, 0x210);
    if (g_skin_alpha < 255) depth_mask(0);
    if (g_skin_tint) { /* (no textures while tinted) */
        env_textured(0);
        for (int i = 0; i < h->nparts; i++)
            if (m->parts[i].count) {
                u32 cnt = m->parts[i].count, f0 = m->parts[i].first; /* (one call for every run of parts back to back) */
                while (i + 1 < h->nparts && m->parts[i + 1].first == f0 + cnt) cnt += m->parts[++i].count;
                C3D_DrawElements(GPU_TRIANGLES, (int)cnt, C3D_UNSIGNED_SHORT, m->idx + f0);
                g_stats.draw_calls++;
            }
        g_stats.tris += h->nidx / 3;
    } else {
        draw_parts(m);
    }
    if (g_skin_alpha < 255) depth_mask(1);
}

/* ---- immediate mode: the 2D overlay, the debug ground, the time-of-day tint ---- */
static void imm_vert(f32 x, f32 y, f32 z, f32 u, f32 v, u32 rgba) {
    C3D_ImmSendAttrib(x, y, z, 1.0f);
    C3D_ImmSendAttrib(u, v, 0.0f, 0.0f);
    C3D_ImmSendAttrib((f32)(rgba >> 24), (f32)((rgba >> 16) & 255), (f32)((rgba >> 8) & 255), (f32)(rgba & 255));
}
static void imm_quad(f32 x0, f32 y0, f32 x1, f32 y1, f32 z, f32 u0, f32 v0, f32 u1, f32 v1, u32 rgba) {
    if (g_skip & 4) return;
    C3D_ImmDrawBegin(GPU_TRIANGLES);
    imm_vert(x0, y0, z, u0, v0, rgba); imm_vert(x0, y1, z, u0, v1, rgba); imm_vert(x1, y1, z, u1, v1, rgba);
    imm_vert(x0, y0, z, u0, v0, rgba); imm_vert(x1, y1, z, u1, v1, rgba); imm_vert(x1, y0, z, u1, v0, rgba);
    C3D_ImmDrawEnd();
}

void r_draw_ground(f32 s, f32 y, u32 rgb) {
    if (g_skip & 4) return;
    Mat4 id = m4_identity();
    set_mv(&id);
    set_scale(1.0f, 1.0f);
    set_attr(2);
    env_textured(0);
    C3D_ImmDrawBegin(GPU_TRIANGLES);
    u32 c = (rgb << 8) | 0xff;
    imm_vert(-s, y, -s, 0, 0, c); imm_vert(-s, y, s, 0, 0, c); imm_vert(s, y, s, 0, 0, c);
    imm_vert(-s, y, -s, 0, 0, c); imm_vert(s, y, s, 0, 0, c); imm_vert(s, y, -s, 0, 0, c);
    C3D_ImmDrawEnd();
    g_stats.draw_calls++;
}

static void begin_flat2d(f32 w, f32 h) {
    Mtx_OrthoTilt(&g_proj2d, 0.0f, w, h, 0.0f, 0.0f, 1.0f, true);
    C3D_Mtx id;
    Mtx_Identity(&id);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_proj, &g_proj2d);
    g_proj_dirty = 1; /* (the 3D projection goes back up with the next model) */
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_mv, &id);
    g_scale_w = 0.0f;
    set_scale(1.0f, 1.0f);
    set_attr(2);
    GPUCMD_AddWrite(GPUREG_FRAMEBUFFER_FLUSH, 1);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    g_dmask = 0;
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    fog_stage(0);
}

void r_tint_screen(u32 rgb) {
    begin_flat2d(1.0f, 1.0f);
    env_textured(0);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_DST_COLOR, GPU_ZERO, GPU_ZERO, GPU_ONE);
    imm_quad(0, 0, 1, 1, 0.5f, 0, 0, 0, 0, (rgb << 8) | 0xff);
    blend_normal();
    GPUCMD_AddWrite(GPUREG_FRAMEBUFFER_FLUSH, 1);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
    g_dmask = 1;
    r_fog(1);
}

/* the 2D quads are collected and drawn together while the texture stays the same (text: hundreds of little quads) */
static void flush2d(void) {
    u32 n = g_v2d_used - g_v2d_first;
    if (!n) return;
    if (g_skip & 8) { g_v2d_first = g_v2d_used; return; }
    if (g_v2d_tex) bind_tex(g_v2d_tex);
    env_textured(g_v2d_textured);
    set_attr(3);
    C3D_BufInfo *bi = C3D_GetBufInfo();
    BufInfo_Init(bi);
    BufInfo_Add(bi, g_v2d + g_v2d_first, sizeof(Vert2D), 3, 0x210);
    C3D_DrawArrays(GPU_TRIANGLES, 0, (int)n); /* (22-12: the cache is flushed once for all 2D quads in c3d_present - the GPU only
                                               * reads them after C3D_FrameEnd; one GSP request per batch cost a round trip each) */
    g_stats.draw_calls++;
    g_v2d_first = g_v2d_used;
}

void r_begin_2d(int w, int h) {
    begin_flat2d((f32)w, (f32)h);
    g_v2d_first = g_v2d_used;
    g_v2d_tex = NULL;
    g_v2d_textured = 0;
}

static void v2d(f32 x, f32 y, f32 u, f32 v, u32 c) {
    Vert2D *o = &g_v2d[g_v2d_used++];
    o->p[0] = x, o->p[1] = y, o->p[2] = 0.5f;
    o->uv[0] = u, o->uv[1] = v;
    o->c[0] = (u8)(c >> 24), o->c[1] = (u8)(c >> 16), o->c[2] = (u8)(c >> 8), o->c[3] = (u8)c;
}

void r_quad2d(f32 x, f32 y, f32 w, f32 h, u32 tex, f32 u0, f32 v0, f32 u1, f32 v1, u32 c) {
    const C3D_Tex *t = tex ? &g_tex[tex - 1] : NULL;
    if (t != g_v2d_tex || (tex != 0) != g_v2d_textured) { /* another texture: draw what there is first */
        flush2d();
        g_v2d_tex = t;
        g_v2d_textured = tex != 0;
    }
    if (!g_v2d || g_v2d_used + 6 > POOL2D) {
        static int warned;
        if (!warned++) LOG("render: 2D pool full (%d vertices) - HUD quads dropped", POOL2D);
        return;
    }
    v2d(x, y, u0, v0, c); v2d(x, y + h, u0, v1, c); v2d(x + w, y + h, u1, v1, c);
    v2d(x, y, u0, v0, c); v2d(x + w, y + h, u1, v1, c); v2d(x + w, y, u1, v0, c);
    if (g_dbg == 6) flush2d();
}

void r_end_2d(void) { flush2d(); }
#ifdef BRW_N3DS
void r_2d_depth(f32 px) { /* (the shader moves the 2D by scale.w x (eye.x + eye.y / 2) - stereo_setup) */
    flush2d();
    g_scale_w = px / (EYE_SHIFT * g_focus / g_px * (1.0f + 0.5f / g_focus));
    set_scale(1.0f, 1.0f);
}
#endif

RenderStats r_frame_end(void) { return g_stats; }
int r_read_rgb(u8 *dst, int w, int h) { (void)dst; (void)w; (void)h; return 0; }

/* the screenshot is taken in c3d_present (the frame has to be finished first) */
int r_screenshot(const char *path, int w, int h) {
    (void)w; (void)h;
    snprintf(g_shot, sizeof g_shot, "%s", path);
    return 1;
}

static void shot_write(C3D_RenderTarget *t, const char *path) {
    gspWaitForP3D();
    C3D_SyncDisplayTransfer((u32 *)t->frameBuf.colorBuf, GX_BUFFER_DIM(240, 400), g_shot_buf, GX_BUFFER_DIM(240, 400),
                            DISPLAY_TRANSFER_FLAGS);
    const u8 *s = (const u8 *)g_shot_buf; /* BGR, 240 wide columns: the screen turned a quarter */
    static u8 row[400 * 3];
    FILE *f = fopen(path, "wb");
    if (!f) return;
    u8 hd[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, (u8)(400 & 255), (u8)(400 >> 8), 240, 0, 24, 0};
    fwrite(hd, 1, 18, f);
    for (int y = 0; y < 240; y++) { /* TGA rows bottom first */
        for (int x = 0; x < 400; x++) {
            const u8 *p = s + ((size_t)x * 240 + (size_t)y) * 3;
            row[x * 3] = p[0], row[x * 3 + 1] = p[1], row[x * 3 + 2] = p[2];
        }
        fwrite(row, 1, sizeof row, f);
    }
    fclose(f);
}

static f32 g_cmd_peak;
static u32 g_skin_peak;
void c3d_mem_log(void) {
    int n = 0;
    for (int i = 0; i < SC_SLOTS; i++) n += g_sc[i].buf != NULL;
    LOG("memory c3d: commands %u KB at most, skin pool %u of %u KB, %d of %d skin slots, 2D %u of %u vertices", (unsigned)(g_cmd_peak * (f32)(C3D_CMDBUF_KB)), (unsigned)(g_skin_peak * sizeof(SkinVert) >> 10),
        (unsigned)(SKIN_POOL >> 10), n, SC_SLOTS, g_v2d_peak, POOL2D);
}

/* end of the frame (plat_swap): hand it to the screen; a pending screenshot is copied out of the frame buffer */
void c3d_present(void) {
    if (!g_in_frame) return;
    flush2d();
    if (g_v2d_used) GSPGPU_FlushDataCache(g_v2d, g_v2d_used * sizeof(Vert2D));
    if (g_frame_no % 120 == 0) { void plat_mem_sample(void); plat_mem_sample(); }
    g_cmd_peak = MAX(g_cmd_peak, C3D_GetCmdBufUsage()), g_skin_peak = MAX(g_skin_peak, (u32)g_skin_used);
    if (g_frame_no <= 3) LOG("c3d: frame %d end (%u KB of commands)", g_frame_no, (unsigned)(C3D_GetCmdBufUsage() * (f32)C3D_CMDBUF_KB));
#ifdef BRW_N3DS
    stereo_present();
#endif
    C3D_FrameEnd(0);
#ifdef BRW_N3DS
    g_t_end = plat_time();
#endif
    if (g_frame_no <= 3) LOG("c3d: frame %d ended", g_frame_no);
    g_in_frame = 0;
    if (!g_shot[0]) return;
    if (!g_shot_buf) g_shot_buf = (u32 *)linearAlloc(240 * 400 * 3 + 64);
    if (g_shot_buf) {
        shot_write(g_target, g_shot);
#ifdef BRW_N3DS
        if (g_slider > 0.0f && strlen(g_shot) > 4) { /* the right eye beside it: <name>_r.tga */
            char r[264];
            snprintf(r, sizeof r, "%.*s_r.tga", (int)strlen(g_shot) - 4, g_shot);
            shot_write(g_target_r, r);
        }
#endif
    }
    g_shot[0] = 0;
}

void r_capture(const char *path) { (void)path; } /* (PC only) */
