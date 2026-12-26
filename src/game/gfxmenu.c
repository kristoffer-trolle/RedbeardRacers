/* The graphics menu (see gfxmenu.h) */
#ifdef BRW_GFX
#include "gfxmenu.h"
#include "../render/gfx.h"
#include "../render/render.h"
#include "icons.h"
#include "keys.h"
#include "lang.h"

#include <math.h>

static int g_open, g_row;
static f32 g_sy;

int gfxmenu_open(void) { return g_open; }
void gfxmenu_show(int on) { g_open = on; }
void gfxmenu_input(const Input *in) {
    int up = (in->pressed & BTN_UP) != 0, down = (in->pressed & BTN_DOWN) != 0, left = (in->pressed & BTN_LEFT) != 0, right = (in->pressed & BTN_RIGHT) != 0;
    f32 y = in->ly, x = in->lx;
    if (g_sy == 0) up |= y > 0.6f, down |= y < -0.6f, left |= x < -0.6f, right |= x > 0.6f; /* (the stick: one step a push) */
    g_sy = MAX(fabsf(x), fabsf(y)) > 0.35f;
    if (up || down) g_row = (g_row + (down ? 1 : -1) + GFX_COUNT) % GFX_COUNT;
    else if (left || right || (in->pressed & BTN_A)) gfx_step(g_row, left ? -1 : 1);
    else if (in->pressed & BTN_X) gfx_defaults();
    else if (in->pressed & (BTN_BACK | BTN_Y | BTN_HELP)) g_open = 0;
}
void gfxmenu_draw(int sw, int sh, f32 sc) {
    static const char *k_title[GFX_COUNT] = {"ANTI-ALIASING", "TEXTURE FILTER", "ANISOTROPIC FILTER", "RENDER SCALE", "VIEW DISTANCE", "BRIGHTNESS", "V-SYNC", "FRAME LIMIT", "FULL SCREEN", "SHOW FPS"};
    f32 w = 250.0f * sc, x = ((f32)sw - w) * 0.5f, lh = 13.0f * sc, h = lh * (GFX_COUNT + 4), y = ((f32)sh - h) * 0.5f;
    r_quad2d(0, 0, (f32)sw, (f32)sh, 0, 0, 0, 0, 0, 0x00000060);
    r_quad2d(x, y, w, h, 0, 0, 0, 0, 0, 0x101828e0);
    const char *t = lang_tr("GRAPHICS");
    font_draw_shadow(t, x + (w - font_width(t, sc * 1.6f)) * 0.5f, y + 7 * sc, sc * 1.6f, 0xF2CD37ff);
    for (int i = 0; i < GFX_COUNT; i++) {
        f32 ly = y + lh * (f32)(i + 2);
        if (i == g_row) r_quad2d(x + 4 * sc, ly - 3 * sc, w - 8 * sc, lh, 0, 0, 0, 0, 0, 0x3060b0d0);
        font_draw_shadow(lang_tr(k_title[i]), x + 12 * sc, ly, sc, 0xffffffff);
        const char *v = lang_tr(gfx_name(i));
        f32 cx = x + w - 52.0f * sc;
        font_draw_shadow(v, cx - font_width(v, sc) * 0.5f, ly, sc, 0xF2CD37ff);
        if (i == g_row) font_draw_shadow("<", cx - 42 * sc, ly, sc, 0xffffffff), font_draw_shadow(">", cx + 37 * sc, ly, sc, 0xffffffff);
    }
    char b[160];
    key_text(b, sizeof b, "{X}: STANDARD   {QUIT}: BACK");
    icon_text_draw(b, x + (w - icon_text_width(b, sc)) * 0.5f, y + lh * (GFX_COUNT + 2.6f), sc, 0xd0d0d0ff);
}
#endif
