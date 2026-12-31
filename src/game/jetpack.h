/* The jetpack power-up (PU_JET, the jetpack shop: gen/buildings.c): while it is chosen {A} held lifts Redbeard up into the air and the stick steers
 * him; let go and he sinks slowly. The flying itself is in actor.c (Actor.jet), here are the pack on his back, its flames and roar. */
#ifndef BRW_JETPACK_H
#define BRW_JETPACK_H

#include "play.h"

void jetpack_init(Arena *a, const char *root);
const Model *jetpack_model(void); /* (the shop shows it) */
void jetpack_update(Play *p, f32 dt);
void jetpack_edge(Play *p, Vec3 from); /* after his step from `from`: never out past the edge of the sea */
void jetpack_draw(Play *p);

#endif
