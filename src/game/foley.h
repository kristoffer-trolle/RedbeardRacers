/* 16-12: the small sounds of Redbeard's body (before, nothing was heard when he jumped in the water or walked):
 * footsteps by what he walks on (grass, road, wood, snow, sand, stone, the space base's plastic floor), jumping and soft
 * landings, splashes into / out of the water, swimming strokes with bubbling water, ladder rungs, car doors, lifting. */
#ifndef BRW_FOLEY_H
#define BRW_FOLEY_H

#include "play.h"

void foley_init(Arena *a, const char *root);
void foley_update(Play *p, f32 dt);  /* after his movement each frame */
void foley_door(int enter, int heli); /* got in (1) / out (0) of a car, helicopter, the dragon (heli 2) or the spaceship */
void foley_lift(int box);             /* picked up a person (0) or a crate / barrel (1) */
void foley_splash(f32 vol);           /* something big went into the sea (his car) */

#endif
