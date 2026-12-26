/* The SPICY TACO stand (world: buildings.c taco_stand, World.taco_*). Tacos are free: {X} at the counter, and people passing by
 * come over by themselves and stand in the queue. For TACO_TIME s whoever ate one has a red face, and every 4 s a long flame
 * shoots out of his bottom (in a car: out behind it) - who stands behind him catches fire (never Redbeard's own pirates or the sellers). */
#ifndef BRW_TACO_H
#define BRW_TACO_H

#include "play.h"

#define TACO_TIME 420.0f /* seven minutes */
#define TACO_FLAME 13.0f /* how far the flame reaches */

void taco_init(Arena *a, const char *root);
int taco_near(const World *w, Vec3 p); /* at the counter */
int taco_buy(Play *p);                 /* 0: he is still eating */
void taco_update(Play *p, f32 dt);
void taco_pose(Actor *hero);           /* before he is drawn: the red face, the hand at his mouth */
void taco_draw(const Play *p);         /* the tacos in their hands */

#endif
