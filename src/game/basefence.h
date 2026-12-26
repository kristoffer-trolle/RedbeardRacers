/* 18-12: the pirate base's see-through fence - bought once at the gate (BUILD_FENCE, 3 gold), it stands along the whole
 * palisade in 16 pieces. Redbeard (and his friends) walk through it; his enemies (the hostile, raiders, the knights' army, Shadow
 * Redbeard, Basil-Brine) are stopped and bang on it - long enough and a piece breaks. A broken piece is built again for 1 gold
 * ({X} beside the hole). */
#ifndef BRW_BASEFENCE_H
#define BRW_BASEFENCE_H
#include "play.h"

#define FENCE_SEGS 16
#define FENCE_HP 90.0f      /* x 1/3 = seconds of an event boss banging (19-12: only they break it; 19-12 (11): 45 -> 90, twice) */
#define FENCE_FIX_PRICE 1

void basefence_init(Arena *a, const World *w);
void basefence_update(Play *p, f32 dt);   /* after peds_update: who may not come in */
void basefence_draw(const Play *p);       /* late in the frame (no depth writes) */
int basefence_near_hole(const Play *p);   /* a broken piece within reach of Redbeard (-1: none) */
int basefence_fix(Play *p, int seg);      /* {X}: build it again (1: done) */
#endif
