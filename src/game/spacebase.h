/* The space base under the island: its cars and spaceship (the cavern is built by worldgen). */
#ifndef BRW_SPACEBASE_H
#define BRW_SPACEBASE_H

#include "play.h"

int spacebase_underground(const World *w, Vec3 p);
/* the tunnel down to the base: is p in it (or up to `before` in front of its mouth)? floor_y: the road's height there, across: how far
 * from its middle line, side: that way (unit) */
int spacebase_tunnel(const World *w, Vec3 p, f32 before, f32 *floor_y, f32 *across, Vec3 *side); /* in the cavern or the ramp down to it (below the sea, no water) */
void spacebase_update(Play *p, f32 dt);
void spacebase_draw(const Play *p);
int spacebase_ufo_enemy(const Peds *ps, int i); /* round 57: the patrolling UFO shoots at this one */
void spacebase_park_cars(const World *w, PlayerState *pl); /* three real space cars parked in the cavern (if missing) */

#endif
