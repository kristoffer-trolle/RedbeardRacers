/* 18-12: the painted sign over the street in Pirate Harbour (world: gen/paintsign.c, World.psign_*). {X} at the
 * computer at the foot of its post opens a painting screen (free): a big canvas (PS_CW x PS_CH cells), the colours down the left
 * side, at the bottom THIN BRUSH / THICK BRUSH / CANCEL / SAVE (icons for those who can't read). The stick moves a brush round
 * the whole screen like a mouse; {X} held paints on the canvas, {X} on a colour or a button picks it. SAVE puts the picture on
 * both faces of the board (a mesh: one quad per run of one colour in a row - no texture updates needed on Wii / 3DS) and it
 * is kept in the save file ("paint <row> <hex>", one hex digit = one cell's colour). */
#ifndef BRW_PAINTSIGN_H
#define BRW_PAINTSIGN_H

#include "../core/arena.h"
#include "../core/vmath.h"
#include "../platform/platform.h"
#include "../world/world.h"

#define PS_CW 64
#define PS_CH 32

void paintsign_init(Arena *a);
int paintsign_near(const World *w, Vec3 p);      /* at the computer (on foot) */
void paintsign_open(void);
void paintsign_open_car(int slot, int fresh);      /* a car's own paint (carvis.h CAR_ART + slot); fresh: from an empty canvas */
int paintsign_car(void);                         /* the car slot open / just saved, -1: the board */
u32 paintsign_car_tex(int slot);
void paintsign_close(void);
int paintsign_is_open(void);
int paintsign_update(const Input *in, f32 dt);   /* 1 = saved (the board has the picture), 2 = closed without saving */
int paintsign_event(void);                       /* the last thing: 1 a colour / brush picked, 2 painting (0: nothing) */
void paintsign_hud(int sw, int sh, f32 sc);
void paintsign_world_update(void);               /* (in the update: rebuilds the board's picture after a save / a load) */
void paintsign_draw(const World *w, Vec3 eye);
/* pic: 0 = the board, 1 + slot = a car's. The save file: a row as PS_CW hex digits (out: PS_CW + 1 bytes); set_row ignores anything that is not one */
void paintsign_get_row(int pic, int r, char *out);
void paintsign_set_row(int pic, int r, const char *hex);
int paintsign_blank(int pic);                       /* nothing painted (all white): not written to the save */
void paintsign_test(const char *what);           /* test: "smile" paints a face, then SAVE */

#endif
