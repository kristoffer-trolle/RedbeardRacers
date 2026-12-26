/* 20-12: Redbeard's gold statue on its tall plinth in town (gen/statue.c): his own figure, as he looks when the game starts, turned
 * into a hollow shell of gold bricks. Every gold coin given at the emblem (X; held = one after another) builds the next part,
 * STATUE_COINS coins in all; the coins given are kept in the save file ("statue <n>"). The shape is taken from one frame's drawing of
 * him (g_rcap) and voxelised at run time (nothing derived from the game data is stored).
 * Test: BRW_STATUE_N = coins given at the start, BRW_STATUE_S = its size (times Redbeard's), BRW_STATUE_CELL = brick width in his units,
 * BRW_STATUE_HOLD = hold X from this frame (with BRW_TEST_GOLD). */
#ifndef BRW_STATUE_H
#define BRW_STATUE_H

#include "play.h"

#define STATUE_COINS 1000

void statue_init(Arena *a);
void statue_capture_begin(const Play *p); /* around drawing Redbeard: takes his shape the first time (returns at once after) */
void statue_capture_end(void);
int statue_input(Play *p, u32 pressed, u32 held, f32 dt); /* 1 = X was used (giving coins) */
void statue_update(Play *p, f32 dt);
void statue_draw(Play *p);
void statue_view(const Play *p, Vec3 *eye, Vec3 *target, f32 dt); /* 21-12: a coin given: the camera out, the whole statue in view */
void statue_lights(Play *p, f32 night); /* 22-12: floodlights round the plinth at night (after the tint) */
void statue_glow(Play *p); /* (its twinkles and the shine running up it, with the glows after the tint) */
const char *statue_hint(const Play *p);
int statue_coins(void);
void statue_set_coins(int n);

#endif
