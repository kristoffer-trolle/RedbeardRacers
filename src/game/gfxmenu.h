/* The graphics menu in the pause (PC only: render/gfx.h) */
#ifndef BRW_GFXMENU_H
#define BRW_GFXMENU_H

#include "../core/base.h"
#include "../platform/platform.h"

int gfxmenu_open(void);            /* 1: it is on the screen */
void gfxmenu_show(int on);
void gfxmenu_input(const Input *in); /* up / down, left / right; back closes it */
void gfxmenu_draw(int sw, int sh, f32 sc);

#endif
