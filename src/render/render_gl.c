/* OpenGL 1.x fixed-function backend (PC). Mirrors what GX can do.
 * Each model is compiled into one display list at load time (same idea as GX
 * display lists on Wii): drawing a model = one glCallList. */
#include "render.h"
#include "gfx.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../asset/model.h"

static RenderStats g_stats;

void r_init(int w, int h) {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE); /* TODO: decide LR winding, then enable culling */
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.02f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glShadeModel(GL_SMOOTH);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glViewport(0, 0, w, h);
}

void r_resize(int w, int h) {
    gfx_frame(w, h);
    glViewport(0, 0, (int)((f32)w * gfx_scale() + 0.5f), (int)((f32)h * gfx_scale() + 0.5f));
}


u32 r_texture_create(int w, int h, int fmt, const u8 *px) {
    (void)fmt; /* PC data is always RGBA8 */
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
    gfx_texture(id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return id;
}

typedef struct { GLuint list; u32 tris; } GLModel;

void r_model_release(Model *m) {
    GLModel *g = m ? (GLModel *)m->gpu : NULL;
    if (g && g->list) glDeleteLists(g->list, 1), g->list = 0;
    if (m) m->gpu = NULL;
}

static void model_list(Model *m, GLModel *g) {
    const BrmHeader *h = m->h;
    f32 ps = 1.0f / (f32)(1 << h->pos_frac), us = 1.0f / (f32)(1 << h->uv_frac);
    g->list = glGenLists(1);
    g->tris = h->nidx / 3;
    glNewList(g->list, GL_COMPILE);
    glMatrixMode(GL_TEXTURE);
    glPushMatrix();
    glLoadIdentity();
    glScalef(us, us, 1.0f);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glScalef(ps, ps, ps);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(3, GL_SHORT, sizeof(BrmVert), m->verts[0].pos);
    glTexCoordPointer(2, GL_SHORT, sizeof(BrmVert), m->verts[0].uv);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(BrmVert), m->verts[0].rgba);
    u32 bound = 0xffffffffu;
    for (int i = 0; i < h->nparts; i++) {
        const BrmPart *p = &m->parts[i];
        if (!p->count) continue;
        u32 t = p->mat < h->nmats ? m->tex[p->mat] : 0;
        if (t != bound) {
            if (t) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, t);
            } else {
                glDisable(GL_TEXTURE_2D);
            }
            bound = t;
        }
        glDrawElements(GL_TRIANGLES, (GLsizei)p->count, GL_UNSIGNED_SHORT, m->idx + p->first);
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glPopMatrix();
    glMatrixMode(GL_TEXTURE);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glEndList();
    m->gpu = g;
}
void r_model_upload(Model *m, Arena *a) {
    GLModel *g = (GLModel *)arena_alloc(a, sizeof *g, 4);
    if (g) model_list(m, g);
}
void r_model_refresh(Model *m) {
    GLModel *g = (GLModel *)m->gpu;
    if (!g) return;
    r_model_release(m);
    model_list(m, g);
}

static Mat4 g_view;
static int g_fog_on;
static f32 g_fog_s, g_fog_e;
static f32 g_fog_c[4];

void r_frame_begin(const Mat4 *proj, const Mat4 *view, u32 rgb, f32 fog_start, f32 fog_end) {
    f32 c[4] = {((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, 1};
    glClearColor(c[0], c[1], c[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(proj->m);
    glMatrixMode(GL_MODELVIEW);
    g_view = *view;
    if (fog_end > fog_start) {
        glEnable(GL_FOG);
        glFogfv(GL_FOG_COLOR, c);
        glFogf(GL_FOG_START, fog_start);
        glFogf(GL_FOG_END, fog_end);
        g_fog_on = 1;
        g_fog_s = fog_start;
        g_fog_e = fog_end;
        for (int k = 0; k < 4; k++) g_fog_c[k] = c[k];
    } else {
        glDisable(GL_FOG);
        g_fog_on = 0;
    }
    g_stats.draw_calls = g_stats.tris = 0;
}

static FILE *g_cap;
void r_capture(const char *path) {
    if (g_cap) fclose(g_cap), g_cap = NULL;
    if (path) g_cap = fopen(path, "w");
}
/* one line a triangle: x y z (3 times), r g b of the first corner, the material's texture, its uvs */
static void cap_model(const Model *m, const Mat4 *world, const Mat4 *bones, int nb) {
    const BrmHeader *h = m->h;
    f32 ps = 1.0f / (f32)(1 << h->pos_frac), us = 1.0f / (f32)(1 << h->uv_frac);
    for (int pi = 0; pi < h->nparts; pi++) {
        const BrmPart *pt = &m->parts[pi];
        const char *tex = pt->mat < h->nmats && m->mats[pt->mat].tex[0] ? m->mats[pt->mat].tex : "-";
        for (u32 k = 0; k + 2 < pt->count; k += 3) {
            for (int c = 0; c < 3; c++) {
                const BrmVert *v = &m->verts[m->idx[pt->first + k + c]];
                Vec3 p = v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps);
                if (bones) p = m4_point(&bones[v->bone < nb ? v->bone : 0], p);
                p = m4_point(world, p);
                fprintf(g_cap, "%.4f %.4f %.4f ", p.x, p.y, p.z);
            }
            const BrmVert *v0 = &m->verts[m->idx[pt->first + k]];
            fprintf(g_cap, "%d %d %d %s", v0->rgba[0], v0->rgba[1], v0->rgba[2], tex);
            for (int c = 0; c < 3; c++) {
                const BrmVert *v = &m->verts[m->idx[pt->first + k + c]];
                fprintf(g_cap, " %.4f %.4f", v->uv[0] * us, v->uv[1] * us);
            }
            fputc('\n', g_cap);
        }
    }
}

void (*g_rcap)(const Model *m, const Mat4 *world, const Mat4 *bones, int nbones);
void r_draw_model(const Model *m, const Mat4 *world) {
    if (g_cap) cap_model(m, world, NULL, 0);
    if (g_rcap) g_rcap(m, world, NULL, 0);
    const GLModel *g = (const GLModel *)m->gpu;
    if (!g) return;
    Mat4 mv = m4_mul(&g_view, world);
    glLoadMatrixf(mv.m);
    glCallList(g->list);
    g_stats.draw_calls++;
    g_stats.tris += g->tris;
}

void r_draw_ground(f32 s, f32 y, u32 rgb) {
    glLoadMatrixf(g_view.m);
    glDisable(GL_TEXTURE_2D);
    glColor3ub((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    glBegin(GL_QUADS);
    glVertex3f(-s, y, -s);
    glVertex3f(-s, y, s);
    glVertex3f(s, y, s);
    glVertex3f(s, y, -s);
    glEnd();
    glColor3ub(255, 255, 255);
    g_stats.draw_calls++;
    g_stats.tris += 2;
}

static void (APIENTRY *p_blend_color)(GLfloat, GLfloat, GLfloat, GLfloat);
void r_model_alpha(u8 a) {
    if (!p_blend_color) p_blend_color = (void (APIENTRY *)(GLfloat, GLfloat, GLfloat, GLfloat))SDL_GL_GetProcAddress("glBlendColor");
    if (!p_blend_color) return;
    if (a < 255) {
        p_blend_color(0, 0, 0, (f32)a / 255.0f);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
    } else {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}

void r_blend_add(int on) { glBlendFunc(GL_SRC_ALPHA, on ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA); }
int r_debug_mode(int m) { (void)m; return 0; }
const char *r_debug_name(int m) { (void)m; return ""; }
void r_gpu_wait(void) {}
void r_depth_near(int on) { glDepthRange(0.0, on == 2 ? 0.4 : on ? 0.02 : 1.0); }
void r_depth_write(int on) { glDepthMask(on ? GL_TRUE : GL_FALSE); }

void r_fog(int on) {
    if (!g_fog_on) return;
    if (on) glEnable(GL_FOG); else glDisable(GL_FOG);
}


void r_tint_screen(u32 rgb) {
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, 1, 0, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_FOG);
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    glColor4ub((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255);
    glBegin(GL_QUADS);
    glVertex2f(0, 0);
    glVertex2f(0, 1);
    glVertex2f(1, 1);
    glVertex2f(1, 0);
    glEnd();
    glColor4ub(255, 255, 255, 255);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    if (g_fog_on) glEnable(GL_FOG);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

RenderStats r_frame_end(void) { return g_stats; }

int r_read_rgb(u8 *dst, int w, int h) {
    gfx_resolve();
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_BGR, GL_UNSIGNED_BYTE, dst);
    return 1;
}

int r_screenshot(const char *path, int w, int h) {
    static u8 px[1920 * 1080 * 3];
    if (w * h * 3 > (int)sizeof px) return 0;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    gfx_resolve();
    glReadPixels(0, 0, w, h, GL_BGR, GL_UNSIGNED_BYTE, px);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    u8 hd[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, (u8)w, (u8)(w >> 8), (u8)h, (u8)(h >> 8), 24, 0};
    fwrite(hd, 1, 18, f);
    fwrite(px, 1, (size_t)(w * h * 3), f);
    fclose(f);
    return 1;
}

u32 r_texture_create_rgba(int w, int h, const u8 *rgba) {
    u32 t = r_texture_create(w, h, 0, rgba);
    gfx_texture_art(t); /* crisp pixels */
    return t;
}

void r_texture_update_rgba(u32 tex, int w, int h, const u8 *rgba) {
    if (!tex) return;
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}

void r_texture_repeat(u32 tex) { (void)tex; } /* (they all do) */

void r_begin_2d(int w, int h) {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, w, h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
}

void r_quad2d(f32 x, f32 y, f32 w, f32 h, u32 tex, f32 u0, f32 v0, f32 u1, f32 v1, u32 c) {
    if (tex) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, tex);
    } else {
        glDisable(GL_TEXTURE_2D);
    }
    glColor4ub((c >> 24) & 255, (c >> 16) & 255, (c >> 8) & 255, c & 255);
    glBegin(GL_QUADS);
    glTexCoord2f(u0, v0); glVertex2f(x, y);
    glTexCoord2f(u0, v1); glVertex2f(x, y + h);
    glTexCoord2f(u1, v1); glVertex2f(x + w, y + h);
    glTexCoord2f(u1, v0); glVertex2f(x + w, y);
    glEnd();
}

void r_end_2d(void) {
    glColor4ub(255, 255, 255, 255);
    glEnable(GL_DEPTH_TEST);
}

static u32 g_skin_tint;
void r_skin_tint(u32 rgb) { g_skin_tint = rgb; }
static unsigned long long g_blush;
void r_skin_blush(unsigned long long bones) { g_blush = bones; }
static u8 g_skin_alpha = 255;
void r_skin_alpha(u8 a) { g_skin_alpha = a; }
/* tinted colours: the vertex colour's brightness times the tint (slime-green figures) */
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

void r_draw_skinned(const Model *m, const Mat4 *world, const Mat4 *bones, int nbones) {
    if (g_cap) cap_model(m, world, bones, nbones);
    if (g_rcap) g_rcap(m, world, bones, nbones);
    static f32 pos[65535 * 3];
    static u8 col[65535 * 4];
    const BrmHeader *h = m->h;
    f32 ps = 1.0f / (f32)(1 << h->pos_frac), us = 1.0f / (f32)(1 << h->uv_frac);
    for (u32 i = 0; i < h->nverts; i++) {
        const BrmVert *v = &m->verts[i];
        Vec3 p = v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps);
        p = m4_point(&bones[v->bone < nbones ? v->bone : 0], p);
        pos[i * 3] = p.x; pos[i * 3 + 1] = p.y; pos[i * 3 + 2] = p.z;
    }
    Mat4 mv = m4_mul(&g_view, world);
    glLoadMatrixf(mv.m);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glScalef(us, us, 1.0f);
    glMatrixMode(GL_MODELVIEW);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, pos);
    glTexCoordPointer(2, GL_SHORT, sizeof(BrmVert), m->verts[0].uv);
    if (g_skin_tint || g_blush || g_skin_alpha < 255) {
        if (g_skin_tint) tint_colours(col, m->verts, h->nverts, g_skin_tint);
        for (u32 i = 0; i < h->nverts; i++) {
            if (!g_skin_tint) memcpy(&col[i * 4], m->verts[i].rgba, 4);
            if (g_blush && !g_skin_tint && r_blush_has(g_blush, m->verts[i].bone)) col[i * 4 + 1] = (u8)(col[i * 4 + 1] * SKIN_BLUSH_G), col[i * 4 + 2] = (u8)(col[i * 4 + 2] * SKIN_BLUSH_B);
            col[i * 4 + 3] = (u8)(col[i * 4 + 3] * g_skin_alpha / 255);
        }
        glColorPointer(4, GL_UNSIGNED_BYTE, 4, col);
    } else {
        glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(BrmVert), m->verts[0].rgba);
    }
    if (g_skin_alpha < 255) glDepthMask(GL_FALSE);
    for (int i = 0; i < h->nparts; i++) {
        const BrmPart *p = &m->parts[i];
        if (!p->count) continue;
        u32 t = p->mat < h->nmats && !g_skin_tint ? m->tex[p->mat] : 0;
        if (t) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, t);
        } else {
            glDisable(GL_TEXTURE_2D);
        }
        glDrawElements(GL_TRIANGLES, (GLsizei)p->count, GL_UNSIGNED_SHORT, m->idx + p->first);
        g_stats.draw_calls++;
    }
    if (g_skin_alpha < 255) glDepthMask(GL_TRUE);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    g_stats.tris += h->nidx / 3;
}
