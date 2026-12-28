/* The SPICY TACO stand (world: buildings.c taco_stand, World.taco_*). Tacos are free: {X} at the counter, and people passing by
 * come over by themselves and stand in the queue. For TACO_TIME s whoever ate one has a red face, and every 4 s a long flame
 * shoots out of his bottom (in a car: out behind it) - who stands behind him catches fire (never Redbeard's own pirates or the sellers). */
#ifndef BRW_TACO_H
#define BRW_TACO_H

#include "play.h"

#define TACO_TIME 120.0f /* two minutes */
#define TACO_FLAME 13.0f /* how far the flame reaches */

/* people passing by come over to a stand by themselves and stand in line: at = where the first one is served, f = which way the line goes */
typedef struct { const char *name; int q[5], n; f32 qt[5], serve, pick; } StandQ;
int stand_queue(Play *p, StandQ *Q, Vec3 at, Vec3 f, f32 dt); /* the one just served (-1: nobody) */

void taco_init(Arena *a, const char *root);
int taco_near(const World *w, Vec3 p); /* at the counter */
int taco_buy(Play *p);                 /* 0: he is still eating */
void taco_update(Play *p, f32 dt);
void taco_pose(Actor *hero);           /* before he is drawn: the red face, the hand at his mouth */
void taco_draw(const Play *p);         /* the tacos in their hands */

#endif
