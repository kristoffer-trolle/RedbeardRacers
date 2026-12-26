/* The PC's graphics settings (gfx_pc.c; the menu in the pause: game/gfxmenu.c), kept in brw_gfx.txt beside the exe. Only in the PC
 * build (BRW_GFX). */
#ifndef BRW_GFX_H
#define BRW_GFX_H

#include "../core/base.h"

enum { GFX_AA, GFX_FILTER, GFX_ANISO, GFX_SCALE, GFX_VIEW, GFX_BRIGHT, GFX_VSYNC, GFX_LIMIT, GFX_FULL, GFX_FPS, GFX_COUNT };

void gfx_init(int test);          /* the GL context is there; test: a test run - everything off, no file */
int gfx_get(int row);             /* the choice, 0.. */
int gfx_choices(int row);         /* how many this computer has */
void gfx_step(int row, int d);    /* the next / the one before, at once and saved */
void gfx_defaults(void);
const char *gfx_name(int row);    /* the choice as text */
f32 gfx_view(void);               /* how far the world is drawn */
f32 gfx_fps(void);                /* pictures a second just now */

/* render_gl.c / platform_sdl.c */
void gfx_texture(u32 id);         /* a texture (bound) was just made: the settings' filter */
void gfx_texture_art(u32 id);     /* ... one of the small drawn ones: crisp pixels unless the filter is chosen */
void gfx_texture_ui(u32 id);      /* ... letters: always crisp */
void gfx_frame(int w, int h);     /* before the first drawing of a frame: draw into the big / smooth buffer */
f32 gfx_scale(void);              /* that buffer's size against the window */
void gfx_resolve(void);           /* ... and out in the window (before a swap or reading the picture) */
void gfx_present(void);           /* gfx_resolve + the brightness, just before the swap */
void gfx_swapped(void);           /* after the swap: the frame limit */

#endif
