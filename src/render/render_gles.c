/* OpenGL ES 2.0 backend (Android TV build). Same feature set as render_gl.c, done with one small shader:
 * textured x vertex-coloured triangles, alpha test (discard), linear fog by eye depth, no lighting (baked).
 * Each model is one vertex buffer + one index buffer; same-texture parts that lie side by side are one draw call.
 * Untextured draws bind a 1x1 white texture, so every draw uses the same program. The 2D overlay is batched
 * (one draw call per run of quads with the same texture). */
#include "render.h"

#include <GLES2/gl2.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../asset/model.h"

static RenderStats g_stats;
static GLuint g_prog, g_white;
static GLint u_mvp, u_mvz, u_ps, u_us, u_fog, u_fogc;
enum { A_POS, A_UV, A_COL };
static Mat4 g_proj, g_view;
static int g_fog_on, g_fog_enabled;
static f32 g_fog_s, g_fog_e, g_fog_c[3];
static int g_w = 1280, g_h = 720;

static const char *k_vs =
    "attribute vec3 a_pos;\n"
    "attribute vec2 a_uv;\n"
    "attribute vec4 a_col;\n"
    "uniform mat4 u_mvp;\n"
    "uniform vec4 u_mvz;\n" /* (row 3 of the model-view matrix: eye depth for the fog) */
    "uniform float u_ps, u_us;\n"
    "uniform vec2 u_fog;\n" /* start, 1 / (end - start) */
    "varying vec2 v_uv;\n"
    "varying vec4 v_col;\n"
    "varying float v_fog;\n"
    "void main() {\n"
    "  vec4 p = vec4(a_pos * u_ps, 1.0);\n"
    "  gl_Position = u_mvp * p;\n"
    "  v_fog = clamp((-dot(u_mvz, p) - u_fog.x) * u_fog.y, 0.0, 1.0);\n"
    "  v_uv = a_uv * u_us;\n"
    "  v_col = a_col;\n"
    "}\n";
static const char *k_fs =
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
    "precision highp float;\n"
    "#else\n"
    "precision mediump float;\n"
    "#endif\n"
    "uniform sampler2D u_tex;\n"
    "uniform vec3 u_fogc;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_col;\n"
    "varying float v_fog;\n"
    "void main() {\n"
    "  vec4 c = v_col * texture2D(u_tex, v_uv);\n"
    "  if (c.a <= 0.02) discard;\n"
    "  gl_FragColor = vec4(mix(c.rgb, u_fogc, v_fog), c.a);\n"
    "}\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        LOG("gles: shader: %s", log);
    }
    return s;
}

/* ---- shared uniform state ---- */
static void set_fog_uniform(void) {
    if (g_fog_on && g_fog_enabled && g_fog_e > g_fog_s) glUniform2f(u_fog, g_fog_s, 1.0f / (g_fog_e - g_fog_s));
    else glUniform2f(u_fog, 1e9f, 0.0f);
}
static void set_matrix(const Mat4 *proj, const Mat4 *mv) {
    Mat4 mvp = m4_mul(proj, mv);
    glUniformMatrix4fv(u_mvp, 1, GL_FALSE, mvp.m);
    glUniform4f(u_mvz, mv->m[2], mv->m[6], mv->m[10], mv->m[14]);
}

/* ---- 2D / immediate quads: a batch (pos x y z, uv, rgba) flushed when the texture or the state changes ---- */
#define B_MAX 1024 /* quads */
typedef struct { f32 x, y, z, u, v; u8 c[4]; } BV;
static BV g_b[B_MAX * 4];
static u16 g_bidx[B_MAX * 6];
static int g_bn;
static u32 g_btex;
static void flush(void) {
    if (!g_bn) return;
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, g_btex ? g_btex : g_white);
    glUniform1f(u_ps, 1.0f);
    glUniform1f(u_us, 1.0f);
    glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, sizeof(BV), &g_b[0].x);
    glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof(BV), &g_b[0].u);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(BV), g_b[0].c);
    glDrawElements(GL_TRIANGLES, g_bn * 6, GL_UNSIGNED_SHORT, g_bidx);
    g_stats.draw_calls++;
    g_stats.tris += (u32)g_bn * 2;
    g_bn = 0;
}
static void bquad(const f32 *p, const f32 *uv, u32 rgba, u32 tex) {
    if (g_bn && tex != g_btex) flush();
    if (g_bn >= B_MAX) flush();
    g_btex = tex;
    BV *v = &g_b[g_bn * 4];
    for (int i = 0; i < 4; i++) {
        v[i].x = p[i * 3], v[i].y = p[i * 3 + 1], v[i].z = p[i * 3 + 2];
        v[i].u = uv[i * 2], v[i].v = uv[i * 2 + 1];
        v[i].c[0] = (u8)(rgba >> 24), v[i].c[1] = (u8)(rgba >> 16), v[i].c[2] = (u8)(rgba >> 8), v[i].c[3] = (u8)rgba;
    }
    g_bn++;
}

void r_init(int w, int h) {
    GLuint vs = compile(GL_VERTEX_SHADER, k_vs), fs = compile(GL_FRAGMENT_SHADER, k_fs);
    g_prog = glCreateProgram();
    glAttachShader(g_prog, vs);
    glAttachShader(g_prog, fs);
    glBindAttribLocation(g_prog, A_POS, "a_pos");
    glBindAttribLocation(g_prog, A_UV, "a_uv");
    glBindAttribLocation(g_prog, A_COL, "a_col");
    glLinkProgram(g_prog);
    GLint ok = 0;
    glGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(g_prog, sizeof log, NULL, log);
        LOG("gles: link: %s", log);
    }
    glUseProgram(g_prog);
    u_mvp = glGetUniformLocation(g_prog, "u_mvp");
    u_mvz = glGetUniformLocation(g_prog, "u_mvz");
    u_ps = glGetUniformLocation(g_prog, "u_ps");
    u_us = glGetUniformLocation(g_prog, "u_us");
    u_fog = glGetUniformLocation(g_prog, "u_fog");
    u_fogc = glGetUniformLocation(g_prog, "u_fogc");
    glUniform1i(glGetUniformLocation(g_prog, "u_tex"), 0);
    glEnableVertexAttribArray(A_POS);
    glEnableVertexAttribArray(A_UV);
    glEnableVertexAttribArray(A_COL);
    static const u8 white[4] = {255, 255, 255, 255};
    glGenTextures(1, &g_white);
    glBindTexture(GL_TEXTURE_2D, g_white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    for (int q = 0; q < B_MAX; q++) {
        u16 *ix = &g_bidx[q * 6], b = (u16)(q * 4);
        ix[0] = b, ix[1] = b + 1, ix[2] = b + 2, ix[3] = b, ix[4] = b + 2, ix[5] = b + 3;
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUniform2f(u_fog, 1e9f, 0.0f);
    LOG("gles: %s / %s / %s", (const char *)glGetString(GL_VENDOR), (const char *)glGetString(GL_RENDERER),
        (const char *)glGetString(GL_VERSION));
    r_resize(w, h);
}

void r_resize(int w, int h) {
    g_w = w, g_h = h;
    glViewport(0, 0, w, h);
}

static int pot(int v) { return v > 0 && (v & (v - 1)) == 0; }
u32 r_texture_create(int w, int h, int fmt, const u8 *px) {
    (void)fmt; /* the PC data (RGBA8) */
    flush();
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    /* (ES 2.0: a texture that is not a power of two may not repeat - it would sample black) */
    GLint wrap = pot(w) && pot(h) ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return id;
}

typedef struct { u32 tex, first, count; } Run;
typedef struct { GLuint vbo, ibo; u32 tris; int nruns; Run runs[]; } GLModel;

void r_model_release(Model *m) {
    GLModel *g = m ? (GLModel *)m->gpu : NULL;
    if (g) {
        if (g->vbo) glDeleteBuffers(1, &g->vbo);
        if (g->ibo) glDeleteBuffers(1, &g->ibo);
        g->vbo = g->ibo = 0;
    }
    if (m) m->gpu = NULL;
}

void r_model_upload(Model *m, Arena *a) {
    const BrmHeader *h = m->h;
    GLModel *g = (GLModel *)arena_alloc(a, sizeof *g + sizeof(Run) * (h->nparts ? h->nparts : 1), 4);
    if (!g) return;
    g->nruns = 0;
    g->tris = h->nidx / 3;
    for (int i = 0; i < h->nparts; i++) { /* (runs: same texture, next to each other in the index list = one draw) */
        const BrmPart *p = &m->parts[i];
        if (!p->count) continue;
        u32 t = p->mat < h->nmats ? m->tex[p->mat] : 0;
        Run *r = g->nruns ? &g->runs[g->nruns - 1] : NULL;
        if (r && r->tex == t && r->first + r->count == p->first) r->count += p->count;
        else g->runs[g->nruns++] = (Run){t, p->first, p->count};
    }
    glGenBuffers(1, &g->vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)h->nverts * sizeof(BrmVert), m->verts, GL_STATIC_DRAW);
    glGenBuffers(1, &g->ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)h->nidx * 2, m->idx, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    m->gpu = g;
}

void r_frame_begin(const Mat4 *proj, const Mat4 *view, u32 rgb, f32 fog_start, f32 fog_end) {
    flush();
    f32 c[3] = {((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f};
    glDepthMask(GL_TRUE);
    glClearColor(c[0], c[1], c[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    g_proj = *proj;
    g_view = *view;
    g_fog_on = fog_end > fog_start;
    g_fog_enabled = 1;
    g_fog_s = fog_start, g_fog_e = fog_end;
    for (int k = 0; k < 3; k++) g_fog_c[k] = c[k];
    glUniform3f(u_fogc, c[0], c[1], c[2]);
    set_fog_uniform();
    g_stats.draw_calls = g_stats.tris = 0;
}

static FILE *g_cap;
void r_capture(const char *path) { /* (test hook of the PC build: the TV build writes nothing) */
    if (g_cap) fclose(g_cap), g_cap = NULL;
    (void)path;
}

void (*g_rcap)(const Model *m, const Mat4 *world, const Mat4 *bones, int nbones);

void r_draw_model(const Model *m, const Mat4 *world) {
    if (g_rcap) g_rcap(m, world, NULL, 0);
    const GLModel *g = (const GLModel *)m->gpu;
    if (!g || !g->vbo) return;
    flush();
    const BrmHeader *h = m->h;
    Mat4 mv = m4_mul(&g_view, world);
    set_matrix(&g_proj, &mv);
    glUniform1f(u_ps, 1.0f / (f32)(1 << h->pos_frac));
    glUniform1f(u_us, 1.0f / (f32)(1 << h->uv_frac));
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo);
    glVertexAttribPointer(A_POS, 3, GL_SHORT, GL_FALSE, sizeof(BrmVert), (const void *)0);
    glVertexAttribPointer(A_UV, 2, GL_SHORT, GL_FALSE, sizeof(BrmVert), (const void *)6);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(BrmVert), (const void *)10);
    for (int i = 0; i < g->nruns; i++) {
        const Run *r = &g->runs[i];
        glBindTexture(GL_TEXTURE_2D, r->tex ? r->tex : g_white);
        glDrawElements(GL_TRIANGLES, (GLsizei)r->count, GL_UNSIGNED_SHORT, (const void *)(size_t)(r->first * 2));
        g_stats.draw_calls++;
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    g_stats.tris += g->tris;
}

void r_draw_ground(f32 s, f32 y, u32 rgb) {
    flush();
    set_matrix(&g_proj, &g_view);
    f32 p[12] = {-s, y, -s, -s, y, s, s, y, s, s, y, -s}, uv[8] = {0};
    bquad(p, uv, rgb << 8 | 255, 0);
    flush();
}

void r_model_alpha(u8 a) {
    flush();
    if (a < 255) {
        glBlendColor(0, 0, 0, (f32)a / 255.0f);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
    } else {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}

void r_blend_add(int on) {
    flush();
    glBlendFunc(GL_SRC_ALPHA, on ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
}
int r_debug_mode(int m) { (void)m; return 0; }
const char *r_debug_name(int m) { (void)m; return ""; }
void r_gpu_wait(void) {}
void r_depth_near(int on) {
    flush();
    glDepthRangef(0.0f, on == 2 ? 0.4f : on ? 0.02f : 1.0f);
}
void r_depth_write(int on) {
    flush();
    glDepthMask(on ? GL_TRUE : GL_FALSE);
}

void r_fog(int on) {
    flush();
    g_fog_enabled = on;
    set_fog_uniform();
}

void r_tint_screen(u32 rgb) {
    flush();
    Mat4 o = m4_identity(), id = m4_identity();
    set_matrix(&o, &id);
    glUniform2f(u_fog, 1e9f, 0.0f);
    glDisable(GL_DEPTH_TEST);
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    f32 p[12] = {-1, -1, 0, -1, 1, 0, 1, 1, 0, 1, -1, 0}, uv[8] = {0};
    bquad(p, uv, rgb << 8 | 255, 0);
    flush();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    set_fog_uniform();
}

RenderStats r_frame_end(void) {
    flush();
    return g_stats;
}

/* the back buffer as BGR rows, bottom row first (as the PC's GL_BGR read) */
int r_read_rgb(u8 *dst, int w, int h) {
    flush();
    u8 *px = malloc((size_t)w * h * 4);
    if (!px) return 0;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    for (int i = 0; i < w * h; i++) dst[i * 3] = px[i * 4 + 2], dst[i * 3 + 1] = px[i * 4 + 1], dst[i * 3 + 2] = px[i * 4];
    free(px);
    return 1;
}

int r_screenshot(const char *path, int w, int h) {
    u8 *px = malloc((size_t)w * h * 3);
    if (!px || !r_read_rgb(px, w, h)) { free(px); return 0; }
    FILE *f = fopen(path, "wb");
    if (!f) { free(px); return 0; }
    u8 hd[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, (u8)w, (u8)(w >> 8), (u8)h, (u8)(h >> 8), 24, 0};
    fwrite(hd, 1, 18, f);
    fwrite(px, 1, (size_t)w * h * 3, f);
    fclose(f);
    free(px);
    return 1;
}

u32 r_texture_create_rgba(int w, int h, const u8 *rgba) {
    u32 t = r_texture_create(w, h, 0, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); /* crisp pixel font */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return t;
}

void r_texture_update_rgba(u32 tex, int w, int h, const u8 *rgba) {
    if (!tex) return;
    flush();
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}

void r_begin_2d(int w, int h) {
    flush();
    Mat4 o = {{0}}, id = m4_identity(); /* (pixels: 0,0 top-left) */
    o.m[0] = 2.0f / w, o.m[5] = -2.0f / h, o.m[10] = -1.0f, o.m[12] = -1.0f, o.m[13] = 1.0f, o.m[15] = 1.0f;
    set_matrix(&o, &id);
    glUniform2f(u_fog, 1e9f, 0.0f);
    glDisable(GL_DEPTH_TEST);
}

void r_quad2d(f32 x, f32 y, f32 w, f32 h, u32 tex, f32 u0, f32 v0, f32 u1, f32 v1, u32 c) {
    f32 p[12] = {x, y, 0, x, y + h, 0, x + w, y + h, 0, x + w, y, 0};
    f32 uv[8] = {u0, v0, u0, v1, u1, v1, u1, v0};
    bquad(p, uv, c, tex);
}

void r_end_2d(void) {
    flush();
    glEnable(GL_DEPTH_TEST);
    set_fog_uniform();
}

/* the loading slideshow (platform_android.c): a picture over the whole screen, rows top first, at a brightness */
void r_gles_picture(u32 tex, f32 u0, f32 v0, f32 u1, f32 v1, f32 bright) {
    flush();
    Mat4 id = m4_identity();
    set_matrix(&id, &id);
    glUniform2f(u_fog, 1e9f, 0.0f);
    glViewport(0, 0, g_w, g_h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    u8 b = (u8)(CLAMP(bright, 0.0f, 1.0f) * 255.0f);
    f32 p[12] = {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0};
    f32 uv[8] = {u0, v1, u1, v1, u1, v0, u0, v0};
    bquad(p, uv, (u32)b << 24 | (u32)b << 16 | (u32)b << 8 | 255, tex);
    flush();
    glEnable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

static u32 g_skin_tint;
void r_skin_tint(u32 rgb) { g_skin_tint = rgb; }
static u8 g_skin_alpha = 255;
void r_skin_alpha(u8 a) { g_skin_alpha = a; }
static void tint_colours(u8 *dst, const BrmVert *v, u32 n, u32 rgb) {
    f32 tr = (f32)((rgb >> 16) & 255), tg = (f32)((rgb >> 8) & 255), tb = (f32)(rgb & 255);
    for (u32 i = 0; i < n; i++) {
        f32 l = 0.45f + 0.75f * (f32)(v[i].rgba[0] + v[i].rgba[1] + v[i].rgba[2]) / 765.0f;
        dst[i * 4] = (u8)MIN(255.0f, tr * l);
        dst[i * 4 + 1] = (u8)MIN(255.0f, tg * l);
        dst[i * 4 + 2] = (u8)MIN(255.0f, tb * l);
        dst[i * 4 + 3] = v[i].rgba[3];
    }
}

/* figures: skinned on the CPU into a float array, drawn from client memory */
void r_draw_skinned(const Model *m, const Mat4 *world, const Mat4 *bones, int nbones) {
    if (g_rcap) g_rcap(m, world, bones, nbones);
    flush();
    static f32 pos[65535 * 3];
    static u8 col[65535 * 4];
    const BrmHeader *h = m->h;
    f32 ps = 1.0f / (f32)(1 << h->pos_frac);
    for (u32 i = 0; i < h->nverts; i++) {
        const BrmVert *v = &m->verts[i];
        Vec3 p = v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps);
        p = m4_point(&bones[v->bone < nbones ? v->bone : 0], p);
        pos[i * 3] = p.x, pos[i * 3 + 1] = p.y, pos[i * 3 + 2] = p.z;
    }
    Mat4 mv = m4_mul(&g_view, world);
    set_matrix(&g_proj, &mv);
    glUniform1f(u_ps, 1.0f);
    glUniform1f(u_us, 1.0f / (f32)(1 << h->uv_frac));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, 12, pos);
    glVertexAttribPointer(A_UV, 2, GL_SHORT, GL_FALSE, sizeof(BrmVert), m->verts[0].uv);
    if (g_skin_tint || g_skin_alpha < 255) {
        if (g_skin_tint) tint_colours(col, m->verts, h->nverts, g_skin_tint);
        for (u32 i = 0; i < h->nverts; i++) {
            if (!g_skin_tint) memcpy(&col[i * 4], m->verts[i].rgba, 4);
            col[i * 4 + 3] = (u8)(col[i * 4 + 3] * g_skin_alpha / 255);
        }
        glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, 4, col);
    } else {
        glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(BrmVert), m->verts[0].rgba);
    }
    if (g_skin_alpha < 255) glDepthMask(GL_FALSE);
    u32 bound = 0xffffffffu, first = 0, count = 0;
    for (int i = 0; i <= h->nparts; i++) { /* (same-texture neighbours in one draw) */
        const BrmPart *p = i < h->nparts ? &m->parts[i] : NULL;
        if (p && !p->count) continue;
        u32 t = p ? (p->mat < h->nmats && !g_skin_tint ? m->tex[p->mat] : 0) : 0xfffffffeu;
        if (p && t == bound && first + count == p->first) { count += p->count; continue; }
        if (count) {
            glBindTexture(GL_TEXTURE_2D, bound ? bound : g_white);
            glDrawElements(GL_TRIANGLES, (GLsizei)count, GL_UNSIGNED_SHORT, m->idx + first);
            g_stats.draw_calls++;
        }
        if (p) bound = t, first = p->first, count = p->count;
    }
    if (g_skin_alpha < 255) glDepthMask(GL_TRUE);
    g_stats.tris += h->nidx / 3;
}
