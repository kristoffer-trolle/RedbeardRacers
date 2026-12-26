/* 22-12: Ben Gunn. Hired (GUNN_PRICE gold, {X} by him on his island) he follows Redbeard like a soldier but never
 * shoots: every GUNN_COOL s he throws a broom at the nearest enemy. Where it lands a big yellow puddle of cheese spreads
 * (GUNN_POOL_R, GUNN_POOL_T s); everyone standing in it who is not on Redbeard's side (not him, not his pirates, soldiers, Ben
 * Gunn) moves and attacks at half speed (Ped.cheese_t: peds_update runs them on half the time) and loses 0.5 health every 3 s. He shouts about cheese when he
 * throws (voices_tts/gun_a*). (Before, 20-12: an aura - his friends attacked twice as fast. Gone.) */
#ifndef BRW_GUNN_H
#define BRW_GUNN_H

#include "play.h"

#define GUNN_RANGE 40.0f  /* how far he throws */
#define GUNN_COOL 7.0f    /* seconds between two brooms */
#define GUNN_POOL_R 18.9f /* the cheese puddle's radius: 40 % wider than the slime gun's 13.5 (22-12) */
#define GUNN_POOL_T 12.0f /* how long it lies there */
#define GUNN_SLOW 0.5f    /* in it: this much of the normal speed */
#define GUNN_HURT (0.5f / 3.0f) /* ... and a little hurt: 0.5 every 3 s (gathered: a whole 1 at a time - hp is whole numbers) */

void gunn_init(Arena *a);
void gunn_update(Play *p, f32 dt);
void gunn_draw(const Play *p);
int gunn_try_hire(Play *p);           /* {X} by Ben Gunn: hire him (1 = took the press) */
const char *gunn_hint(const Play *p); /* "hire Ben Gunn" by him (NULL: none) */
int gunn_pool_at(Vec3 p);             /* (tests) 1 = p is in a cheese puddle */

#endif
