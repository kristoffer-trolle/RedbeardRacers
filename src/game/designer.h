/* round 62: the barracks' menu - design your own soldier (hat, face, body, legs, weapon), like LEGO Racers' car builder:
 * one row per part, left/right flips through it, the figure turns on the right of the screen; BYG costs CUSTOM_PRICE */
#ifndef BRW_DESIGNER_H
#define BRW_DESIGNER_H
#include "peds.h"
#include "../platform/platform.h"

void designer_open(void);
void designer_close(void);
void designer_open_outfit(const u8 cur[OUT_ROWS]); /* round 65: the clothes shop - Redbeard's hat, shirt, trousers (KØB = OUTFIT_PRICE) */
int designer_mode(void);                           /* 0 = a soldier, 1 = Redbeard's clothes */
const u8 *designer_outfit_sel(void);
int designer_is_open(void);
int designer_update(const Input *in, f32 dt); /* 1: BYG was chosen (the game takes the gold and hires him) */
const u8 *designer_sel(void);
/* the figure, drawn in the world a few steps in front of the camera, on the right (eye, camera forward) */
void designer_draw3d(Peds *ps, Vec3 eye, Vec3 fwd, f32 dt);
void designer_hud(const Peds *ps, int sw, int sh, f32 sc, int gold);

#endif
