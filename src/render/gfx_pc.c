/* The PC's graphics settings (see gfx.h): anti-aliasing and render scale (an off-screen buffer), texture filters, brightness, vsync,
 * a frame limit. A driver that lacks something: those choices are not there. */
#include "gfx.h"
#include "../core/arena.h"
#include "../platform/platform.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *key; int n, def; const char *name[8]; } Row;
static const Row k_row[GFX_COUNT] = {
    {"antialiasing", 4, 2, {"OFF", "2X", "4X", "8X"}},
    {"filter", 4, 1, {"PIXELS", "ORIGINAL", "BILINEAR", "TRILINEAR"}},
    {"anisotropic", 5, 4, {"OFF", "2X", "4X", "8X", "16X"}},
    {"scale", 3, 0, {"100%", "150%", "200%"}},
    {"view", 3, 0, {"NORMAL", "FAR", "VERY FAR"}},
    {"brightness", 7, 2, {"80%", "90%", "100%", "110%", "120%", "130%", "140%"}},
    {"vsync", 2, 1, {"OFF", "ON"}},
    {"limit", 6, 0, {"OFF", "30", "60", "120", "144", "240"}},
    {"fullscreen", 2, 1, {"OFF", "ON"}},
    {"showfps", 2, 0, {"OFF", "ON"}},
};
static int g_v[GFX_COUNT] = {0, 1, 0, 0, 0, 2, 1, 0, 0, 0}, g_test = 1;

#define MAX_TEX 4096
static struct { u32 id; u8 kind; } g_tex[MAX_TEX];
static int g_ntex;
static f32 g_max_aniso;

static PFNGLGENFRAMEBUFFERSPROC p_gen;
static PFNGLBINDFRAMEBUFFERPROC p_bind;
static PFNGLGENRENDERBUFFERSPROC p_rgen;
static PFNGLBINDRENDERBUFFERPROC p_rbind;
static PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC p_store;
static PFNGLFRAMEBUFFERRENDERBUFFERPROC p_attach;
static PFNGLCHECKFRAMEBUFFERSTATUSPROC p_check;
static PFNGLBLITFRAMEBUFFERPROC p_blit;
static int g_fbo_ok, g_max_aa;
static GLuint g_fb[2], g_rb[3]; /* [0] what is drawn into (colour + depth, samples), [1] the same without samples */
static int g_w, g_h, g_bw, g_bh, g_smp = -1, g_on, g_bad;

static const char *path(void) {
    static char p[512];
    if (!p[0]) {
        char *b = SDL_GetBasePath();
        snprintf(p, sizeof p, "%sbrw_gfx.txt", b ? b : "");
        SDL_free(b);
    }
    return p;
}
static void save(void) {
    FILE *f = g_test ? NULL : fopen(path(), "w");
    if (!f) return;
    for (int i = 0; i < GFX_COUNT; i++) fprintf(f, "%s %d\n", k_row[i].key, g_v[i]);
    fclose(f);
}

int gfx_choices(int r) {
    int n = k_row[r].n;
    if (r == GFX_AA) while (n > 1 && (1 << (n - 1)) > g_max_aa) n--;
    if (r == GFX_ANISO) while (n > 1 && (f32)(1 << (n - 1)) > g_max_aniso) n--;
    if (r == GFX_SCALE && !g_fbo_ok) n = 1;
    return n;
}

static void tex_params(int k) {
    int mag = GL_LINEAR, min = GL_LINEAR, filt = g_v[GFX_FILTER], aniso = 1 << g_v[GFX_ANISO];
    if (g_tex[k].kind == 2 || filt == 0 || (g_tex[k].kind == 1 && filt == 1)) mag = min = GL_NEAREST;
    if (g_tex[k].kind != 2 && filt && (filt == 3 || aniso > 1)) min = filt == 2 ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min);
    if (g_max_aniso > 1) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, g_tex[k].kind == 2 || !filt ? 1.0f : (f32)aniso);
}
static void tex_add(u32 id, int kind) {
    int k = 0;
    while (k < g_ntex && g_tex[k].id != id) k++;
    if (k == MAX_TEX) return;
    if (k == g_ntex) g_ntex++;
    g_tex[k].id = id, g_tex[k].kind = (u8)kind;
    tex_params(k);
}
void gfx_texture(u32 id) { tex_add(id, 0); }
void gfx_texture_art(u32 id) { tex_add(id, 1); }
void gfx_texture_ui(u32 id) {
    glBindTexture(GL_TEXTURE_2D, id);
    tex_add(id, 2);
}

static void apply(int r) {
    if (r == GFX_FILTER || r == GFX_ANISO) {
        for (int k = 0; k < g_ntex; k++) glBindTexture(GL_TEXTURE_2D, g_tex[k].id), tex_params(k);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    if (r == GFX_VSYNC) SDL_GL_SetSwapInterval(g_v[r]);
    if (r == GFX_FULL && !g_test) plat_fullscreen(g_v[r]);
}

void gfx_init(int test) {
    g_test = test;
    if (SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic")) glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &g_max_aniso);
    if (SDL_GL_ExtensionSupported("GL_ARB_framebuffer_object")) {
        p_gen = (PFNGLGENFRAMEBUFFERSPROC)SDL_GL_GetProcAddress("glGenFramebuffers");
        p_bind = (PFNGLBINDFRAMEBUFFERPROC)SDL_GL_GetProcAddress("glBindFramebuffer");
        p_rgen = (PFNGLGENRENDERBUFFERSPROC)SDL_GL_GetProcAddress("glGenRenderbuffers");
        p_rbind = (PFNGLBINDRENDERBUFFERPROC)SDL_GL_GetProcAddress("glBindRenderbuffer");
        p_store = (PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC)SDL_GL_GetProcAddress("glRenderbufferStorageMultisample");
        p_attach = (PFNGLFRAMEBUFFERRENDERBUFFERPROC)SDL_GL_GetProcAddress("glFramebufferRenderbuffer");
        p_check = (PFNGLCHECKFRAMEBUFFERSTATUSPROC)SDL_GL_GetProcAddress("glCheckFramebufferStatus");
        p_blit = (PFNGLBLITFRAMEBUFFERPROC)SDL_GL_GetProcAddress("glBlitFramebuffer");
        g_fbo_ok = p_gen && p_bind && p_rgen && p_rbind && p_store && p_attach && p_check && p_blit;
        if (g_fbo_ok) glGetIntegerv(GL_MAX_SAMPLES, &g_max_aa);
    }
    if (!test) for (int i = 0; i < GFX_COUNT; i++) g_v[i] = k_row[i].def;
#ifdef BRW_DEV
    g_v[GFX_FULL] = 0;
#endif
    if (getenv("BRW_WINDOW")) g_v[GFX_FULL] = 0;
    FILE *f = test ? NULL : fopen(path(), "r");
    char key[32];
    int v;
    while (f && fscanf(f, "%31s %d", key, &v) == 2)
        for (int i = 0; i < GFX_COUNT; i++) if (!strcmp(key, k_row[i].key) && v >= 0 && v < k_row[i].n) g_v[i] = v;
    if (f) fclose(f);
    const char *e = getenv("BRW_GFX"); /* test: the choices as digits, in the menu's order */
    for (int i = 0; e && e[i] && i < GFX_COUNT; i++) g_v[i] = CLAMP(e[i] - '0', 0, k_row[i].n - 1);
    for (int i = 0; i < GFX_COUNT; i++) g_v[i] = MIN(g_v[i], gfx_choices(i) - 1);
    LOG("graphics: %s, up to %dx anti-aliasing, %.0fx anisotropic; AA %s, textures %s, anisotropic %s, scale %s", (const char *)glGetString(GL_RENDERER), g_max_aa, g_max_aniso,
        gfx_name(GFX_AA), gfx_name(GFX_FILTER), gfx_name(GFX_ANISO), gfx_name(GFX_SCALE));
    apply(GFX_VSYNC);
    if (!test) apply(GFX_FULL);
}
int gfx_get(int r) { return g_v[r]; }
const char *gfx_name(int r) { return k_row[r].name[g_v[r]]; }
void gfx_step(int r, int d) {
    int n = gfx_choices(r);
    g_v[r] = (g_v[r] + d + n) % n;
    apply(r);
    save();
}
void gfx_defaults(void) {
    for (int i = 0; i < GFX_COUNT; i++) {
        int v = MIN(k_row[i].def, gfx_choices(i) - 1);
        if (v != g_v[i]) g_v[i] = v, apply(i);
    }
    save();
}
f32 gfx_view(void) { return g_v[GFX_VIEW] == 2 ? 1500.0f : g_v[GFX_VIEW] ? 950.0f : 600.0f; }
f32 gfx_scale(void) { return g_on ? 1.0f + 0.5f * (f32)g_v[GFX_SCALE] : 1.0f; }

static int make(int fb, int rb, int smp) {
    p_bind(GL_FRAMEBUFFER, g_fb[fb]);
    p_rbind(GL_RENDERBUFFER, g_rb[rb]);
    p_store(GL_RENDERBUFFER, smp, GL_RGBA8, g_bw, g_bh);
    p_attach(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g_rb[rb]);
    if (!fb) {
        p_rbind(GL_RENDERBUFFER, g_rb[2]);
        p_store(GL_RENDERBUFFER, smp, GL_DEPTH_COMPONENT24, g_bw, g_bh);
        p_attach(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_rb[2]);
    }
    return p_check(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}
void gfx_frame(int w, int h) {
    if (g_on) return; /* (a second picture in the same frame) */
    int smp = g_v[GFX_AA] ? 1 << g_v[GFX_AA] : 0;
    if (!g_fbo_ok || g_bad || w < 8 || h < 8 || (!smp && !g_v[GFX_SCALE])) return;
    int bw = w + w * g_v[GFX_SCALE] / 2, bh = h + h * g_v[GFX_SCALE] / 2;
    if (bw != g_bw || bh != g_bh || smp != g_smp) {
        g_bw = bw, g_bh = bh, g_smp = smp;
        if (!g_fb[0]) p_gen(2, g_fb), p_rgen(3, g_rb);
        if (!make(1, 1, 0) || !make(0, 0, smp)) {
            LOG("graphics: no buffer of %d x %d with %d samples", bw, bh, smp);
            g_bad = 1;
            p_bind(GL_FRAMEBUFFER, 0);
            return;
        }
    }
    p_bind(GL_FRAMEBUFFER, g_fb[0]);
    g_w = w, g_h = h, g_on = 1;
}
void gfx_resolve(void) {
    if (g_on) {
        g_on = 0;
        GLuint from = g_fb[0];
        if (g_smp && (g_bw != g_w || g_bh != g_h)) { /* (samples and size cannot be taken down in one go) */
            p_bind(GL_READ_FRAMEBUFFER, g_fb[0]), p_bind(GL_DRAW_FRAMEBUFFER, g_fb[1]);
            p_blit(0, 0, g_bw, g_bh, 0, 0, g_bw, g_bh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            from = g_fb[1];
        }
        p_bind(GL_READ_FRAMEBUFFER, from), p_bind(GL_DRAW_FRAMEBUFFER, 0);
        p_blit(0, 0, g_bw, g_bh, 0, 0, g_w, g_h, GL_COLOR_BUFFER_BIT, g_bw != g_w ? GL_LINEAR : GL_NEAREST);
        p_bind(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, g_w, g_h);
    }
}

/* the whole window lighter / darker: the picture times a colour (lighter: itself added once more, that much of it) */
static void brightness(void) {
    f32 k = 0.8f + 0.1f * (f32)g_v[GFX_BRIGHT];
    if (g_v[GFX_BRIGHT] == 2) return;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    for (int m = 0; m < 2; m++) glMatrixMode(m ? GL_MODELVIEW : GL_PROJECTION), glPushMatrix(), glLoadIdentity();
    glDisable(GL_TEXTURE_2D), glDisable(GL_DEPTH_TEST), glDisable(GL_FOG), glDisable(GL_ALPHA_TEST), glEnable(GL_BLEND);
    glBlendFunc(k < 1 ? GL_ZERO : GL_DST_COLOR, k < 1 ? GL_SRC_COLOR : GL_ONE);
    k = k < 1 ? k : k - 1.0f;
    glColor4f(k, k, k, 1);
    glRectf(-1, -1, 1, 1);
    for (int m = 0; m < 2; m++) glMatrixMode(m ? GL_MODELVIEW : GL_PROJECTION), glPopMatrix();
    glPopAttrib();
}

static double g_last, g_fps_t;
static int g_fps_n;
static f32 g_fps;
f32 gfx_fps(void) { return g_fps; }
void gfx_present(void) { gfx_resolve(), brightness(); }
void gfx_swapped(void) {
    static const int k_lim[6] = {0, 30, 60, 120, 144, 240};
    double now = plat_time();
    int lim = k_lim[g_v[GFX_LIMIT]];
    if (lim) {
        double next = g_last + 1.0 / lim;
        while (now < next) {
            if (next - now > 0.002) SDL_Delay(1);
            now = plat_time();
        }
        g_last = now - next > 0.05 ? now : MAX(next, g_last);
    }
    g_fps_n++;
    if (now - g_fps_t >= 0.5) g_fps = (f32)(g_fps_n / (now - g_fps_t)), g_fps_n = 0, g_fps_t = now;
}
