/* The NOOB: a passer-by with a dribbling square-eyed face, one at a time. He follows the pavements like the others, but in
 * zigzags, and every few seconds something takes his fancy: he storms at it - people he runs into fall over (unhurt), props go to
 * pieces. He also has his way with the traffic: lifts a car and carries it over into the other lane, so it drives back where it
 * came from; pulls a driver out and leaves the car; jumps on a roof and surfs along until he falls off; dances in the middle of the road while they all wait. Now and then he farts: a big see-through green cloud, and whoever stands in it is sick (fish.c). Talks gibberish. */
#ifndef BRW_NOOB_H
#define BRW_NOOB_H

#include "play.h"

void noob_init(Arena *a, const char *root);
void noob_update(Play *p, f32 dt);
/* which way he wants to go (length = pace), towards `lane` when nothing has his attention; returns 1: running (peds.c) */
int noob_feet(const Peds *ps, int i, Vec3 lane, f32 *mx, f32 *mz);
int noob_storming(void); /* off the pavement, after something */
int noob_at(const Peds *ps, Vec3 *p, f32 *yaw); /* (tests: the camera on him) */
int noob_busy(void); /* with the traffic: the cars do not run him over */
void noob_pose(Actor *a, f32 t); /* his arms, and the dance */
void noob_draw(const Play *p); /* late in the picture: the cloud is see-through */

#endif
