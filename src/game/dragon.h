/* The dragon by the knights' castle: for sale, then a flying vehicle (PlayerState.heli / Parked.heli = 2). */
#ifndef BRW_DRAGON_H
#define BRW_DRAGON_H

#include "play.h"

void dragon_init(Arena *a, const char *root);
void dragon_update(Play *p, int fire, f32 dt); /* fire: the fire button this frame (fire bombs while he flies it) */
void dragon_draw(const Play *p);               /* the dragon for sale, its bombs */
void dragon_draw_vehicle(const Mat4 *cm);      /* the dragon as a vehicle drawn with the car matrix cm */
Vec3 dragon_seat(const Mat4 *cm);              /* where Redbeard stands in its basket */
int dragon_owned(const PlayerState *pl);
const Sound *dragon_fart(void);              /* 16-12: the fart sound (the burgers use it too) */

#endif
