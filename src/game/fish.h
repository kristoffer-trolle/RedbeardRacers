/* The ROTTEN FISH stand (world: buildings.c fish_stand, World.fish_*). The fish are free: {X} at the counter, and people passing by
 * queue up for them. A moment after eating one it comes up again, and then every SICK_EVERY s for SICK_TIME s - Redbeard's too.
 * What is left on the ground makes whoever walks past it sick as well. */
#ifndef BRW_FISH_H
#define BRW_FISH_H

#include "play.h"

#define SICK_TIME 20.0f
#define SICK_EVERY 5.0f /* the pause from one to the next */

void fish_init(Arena *a, const char *root);
int fish_near(const World *w, Vec3 p); /* at the counter */
int fish_buy(Play *p);                 /* 0: he is still eating */
void fish_update(Play *p, f32 dt);
int fish_sicken(Peds *ps, int i, f32 secs); /* it turns this one's stomach for so long (0: not him, not now, or enough are sick already) */
void fish_pose(Actor *hero);           /* before he is drawn: the hand at his mouth */
void fish_draw(const Play *p);

#endif
