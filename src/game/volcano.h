/* The volcano: its eruptions, and two thin falls of lava from the tunnel's roof that slowly sweep across the road
 * (drive through one and the car goes up - they move slowly enough to dodge). */
#ifndef BRW_VOLCANO_H
#define BRW_VOLCANO_H

#include "play.h"

void volcano_init(Arena *a);
void volcano_update(Play *p, f32 dt);
void volcano_draw(const Play *p);
/* is p (radius r) in one of the tunnel's lava falls right now? */
int volcano_fall_hit(const World *w, double now, Vec3 p, f32 r);

#endif
