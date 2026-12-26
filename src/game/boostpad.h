/* 19-12: speed boost pads on the island's roads - gold with red chevrons (the player's drawing), as in arcade racing
 * games. On one lane of a long straight road (and the player's two spots in Pirathavnen). A car driving over one gets more speed
 * for a few seconds and a nitro roar: Redbeard's car x1.7 top speed, the traffic x1.4. One model, one texture = one draw call. */
#ifndef BRW_BOOSTPAD_H
#define BRW_BOOSTPAD_H

#include "play.h"

void boostpad_init(Arena *a, const World *w); /* after the world: picks the spots, builds the model */
void boostpad_update(Play *p, f32 dt);        /* who drives over one (before the car is updated) */
f32 boostpad_player_mul(void);                /* Redbeard's car: top speed and acceleration x this (1 = no boost) */
void boostpad_draw(const Play *p);

#endif
