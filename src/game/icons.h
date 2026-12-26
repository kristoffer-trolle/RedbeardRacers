/* Little 10x10 pixel pictures for everything written on the screen (a five-year-old can't read the messages).
 * Text with icons: "[NAME]" anywhere in a string is drawn as that picture, e.g. "[POLICE][X] YOU GOT AWAY FROM THE POLICE".
 * Names: GOLD POLICE CAR FIRE X OK HEART PISTOL AMMO MINIGUN SWORD BOW LASER BAZOOKA MUSKET SLIME ICE PIRATE HELI
 *        CHEST CANNON DRAGON FIST BUILD UP DOWN FUEL SKULL STAR SAW ... BAT (see k_names) */
#ifndef BRW_ICONS_H
#define BRW_ICONS_H

#include <string.h>

#include "../core/base.h"
#include "../render/render.h"

int icon_find(const char *name, int len);           /* -1: no such icon */
void icon_draw(int icon, f32 x, f32 y, f32 px);     /* top left, px = size of one of its 10x10 pixels */
f32 icon_text_width(const char *s, f32 sc);         /* width of a text with [ICON]s at font scale sc */
void icon_text_draw(const char *s, f32 x, f32 y, f32 sc, u32 rgba); /* the icons in a row (in order), then the text */

/* small helpers the menus share */
static inline int icon_of(const char *n) { return icon_find(n, (int)strlen(n)); } /* by its whole name ("GOLD") */
static inline f32 ui_fit_text(const char *t, f32 w, f32 s) { /* the font scale (at most s) that fits t into width w */
    f32 tw = icon_text_width(t, s);
    return tw > w && tw > 0 ? s * w / tw : s;
}
static inline void ui_frame2d(f32 x, f32 y, f32 w, f32 h, f32 b, u32 c) { /* a frame b thick inside the box */
    r_quad2d(x, y, w, b, 0, 0, 0, 0, 0, c), r_quad2d(x, y + h - b, w, b, 0, 0, 0, 0, 0, c);
    r_quad2d(x, y, b, h, 0, 0, 0, 0, 0, c), r_quad2d(x + w - b, y, b, h, 0, 0, 0, 0, 0, c);
}

#endif
