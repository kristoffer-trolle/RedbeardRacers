/* Renderer API. Deliberately fixed-function level so the same feature set maps
 * 1:1 onto Wii GX (render_gx.c) and OpenGL 1.x (render_gl.c):
 * textured + vertex-colored triangles, alpha test, fog, no lighting (baked). */
#ifndef BRW_RENDER_H
#define BRW_RENDER_H

#include "../core/arena.h"
#include "../core/vmath.h"

struct Model;

typedef struct {
    u32 draw_calls, tris;
} RenderStats;

void r_init(int width, int height);
void r_resize(int width, int height);
u32 r_texture_create(int w, int h, int fmt, const u8 *pixels); /* returns handle, 0 = fail */

/* Builds backend data (display lists). Called once at load. */
void r_model_upload(struct Model *m, Arena *a);
/* round 70: the model's memory is about to be reused (a rebuilt car): frees what the backend holds outside the arena (GL lists) */
void r_model_release(struct Model *m);
/* its vertices' colours (and its one texture) were changed where they lie, same parts and indices: on to the graphics chip. Not while
 * the chip may still be drawing it */
void r_model_refresh(struct Model *m);

void r_frame_begin(const Mat4 *proj, const Mat4 *view, u32 clear_rgb, f32 fog_start, f32 fog_end);
void r_draw_model(const struct Model *m, const Mat4 *world);
#ifdef BRW_N3DS /* the New 3DS version */
f32 r_view_dist(void);          /* how far the world is drawn now: follows how much time the frames take */
f32 r_stereo(void);             /* the 3D slider: 0 (down: one picture) .. 1 */
void r_2d_depth(f32 px);        /* the 2D quads from here on: this many pixels out of the screen (< 0: behind it), slider at the top; r_begin_2d: 0 */
void r_stereo_focus(f32 dist);  /* what is this far from the camera sits in the screen; nearer comes out, further goes in */
#endif
void r_draw_ground(f32 size, f32 y, u32 rgb); /* flat debug ground quad */
/* Rigid-skinned model: each vertex follows bones[vertex.bone] (model space).
 * Positions are skinned on the CPU (cheap at minifig vertex counts). */
void r_draw_skinned(const struct Model *m, const Mat4 *world, const Mat4 *bones, int nbones);
/* 20-12: set = every r_draw_model / r_draw_skinned also calls it (bones NULL for a static model) - the gold statue takes
 * Redbeard's shape from one frame's drawing */
extern void (*g_rcap)(const struct Model *m, const Mat4 *world, const Mat4 *bones, int nbones);
void r_capture(const char *path); /* 20-12 (test, PC only): the triangles drawn until r_capture(NULL) go to this text file (world space) */
/* the next r_draw_skinned calls are drawn in this colour (shading kept from the vertex colours, no textures); 0 = off */
void r_skin_tint(u32 rgb);
/* the next r_draw_skinned calls: the vertices on these bones (a bit each) glow red, textures kept (a hot face); 0 = off */
void r_skin_blush(unsigned long long bones);
#define SKIN_BLUSH_G 0.36f
#define SKIN_BLUSH_B 0.42f
static inline int r_blush_has(unsigned long long mask, int bone) { return bone < 64 && ((mask >> bone) & 1); }
/* the next skinned draws see-through: vertex alpha x a/255, no depth writes (255 = normal). Round 47k: the ultra soldier
 * between the camera and Redbeard. */
void r_skin_alpha(u8 a);
/* 18-12: everything drawn next is see-through: its alpha x a/255 (255 = normal again). Static models too (a constant alpha in the
 * blend (PC) / an extra TEV stage (Wii) / texenv stage 2 (3DS) - no vertex copies). The caller turns depth writes off and draws
 * these late in the frame (world_draw_faded: what the title screen's drone flies through). */
void r_model_alpha(u8 a);
void r_fog(int on);
void r_blend_add(int on); /* round 58f: additive blending (glow) / back to normal alpha blending */
/* 19-12 (3): wait till the GPU has drawn the last frame - call it in the update before overwriting the data of a model that was drawn
 * (3DS: the GPU draws the last frame while the next update runs - the clothes shop's preview, rebuilt in an arena it still read,
 * froze a real 3DS after ~1.5 h of flipping hats). PC / Wii: nothing (they wait at the end of the frame already) */
void r_gpu_wait(void);
void r_depth_near(int on); /* round 67: on = what is drawn now goes in front of everything already drawn (the designer's figure;
                            * PC/Wii depth range 0..0.02; 3DS: no-op) - 19-12 (3): on = 2: 0..0.4, more depth steps (the toilet's
                            * mirror: its many close faces flickered in the thin slice; nothing in the world is that near) */
void r_depth_write(int on); /* round 51: off = drawn but nothing hides behind it (the far Ice Planet: the world draws over it) */
int r_debug_mode(int m);           /* round 62 (3DS): a render test mode (m < 0: just read it); other backends: none */
const char *r_debug_name(int m);
/* multiply everything drawn so far by rgb (time of day). 3D drawing can continue afterwards. */
void r_tint_screen(u32 rgb);
/* on: everything drawn becomes this flat colour (via full-strength fog) - burnt-out wrecks */
RenderStats r_frame_end(void);
int r_screenshot(const char *path, int w, int h); /* debug: writes .tga of backbuffer */
int r_read_rgb(u8 *dst, int w, int h); /* the back buffer as BGR rows, bottom row first (PC; Wii: 0) */

/* RGBA8 pixels from code (font, UI); the backend converts to its native format. */
u32 r_texture_create_rgba(int w, int h, const u8 *rgba);
/* 21-12: new pixels for a texture from r_texture_create_rgba (the same size, opaque). The 3DS GPU may still read it: r_gpu_wait() first */
void r_texture_update_rgba(u32 tex, int w, int h, const u8 *rgba);
void r_texture_repeat(u32 tex); /* one made by r_texture_create_rgba: tiles instead of clamping */
/* 2D overlay in pixel coordinates (0,0 = top-left). tex 0 = untextured. */
void r_begin_2d(int w, int h);
void r_quad2d(f32 x, f32 y, f32 w, f32 h, u32 tex, f32 u0, f32 v0, f32 u1, f32 v1, u32 rgba);
void r_end_2d(void);

/* font.c */
void font_init(void);
void font_glyph_rows(char c, u8 rows[7]); /* a letter's 5x7 pixels (low 5 bits, 0x10 = left; lang.c: Latin in a Chinese sign) */
/* 21-12: the Chinese glyph sheet (tools/lang_font.py); scratch >= font_cjk_bytes(count) for its pixels while it is made - 1 = ok */
size_t font_cjk_bytes(int count);
int font_cjk_load(const u8 *blob, int len, u8 *scratch, size_t scratch_size);
f32 font_width(const char *s, f32 scale);
void font_draw(const char *s, f32 x, f32 y, f32 scale, u32 rgba);
void font_draw_shadow(const char *s, f32 x, f32 y, f32 scale, u32 rgba);

#endif
