/* The NOOB: a passer-by with a dribbling square-eyed face, one at a time. He follows the pavements like the others, but in
 * zigzags, and every few seconds something takes his fancy: he storms at it - people he runs into fall over (unhurt), props go to
 * pieces. Now and then he farts: a big see-through green cloud, and whoever stands in it is sick (fish.c). Talks gibberish. */
#ifndef BRW_NOOB_H
#define BRW_NOOB_H

#include "play.h"

void noob_init(Arena *a, const char *root);
void noob_update(Play *p, f32 dt);
/* which way he wants to go (length = pace), towards `lane` when nothing has his attention; returns 1: running (peds.c) */
int noob_feet(const Peds *ps, int i, Vec3 lane, f32 *mx, f32 *mz);
int noob_storming(void); /* off the pavement, after something */
void noob_draw(const Play *p); /* late in the picture: the cloud is see-through */

#endif
