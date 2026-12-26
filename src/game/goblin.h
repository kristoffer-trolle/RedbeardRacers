/* 20-12 (like Diablo's treasure goblin): a little all-yellow goblin with a gold-glinting grin turns up now and then
 * (GOBLIN_FIRST, then every GOBLIN_EVERY) close to Redbeard, in his sight; not met there, he turns up again
 * somewhere else near him - a giggle and gold sparkles give him away. Come near him or hit
 * him and he runs away (peds.c goblin_walk); GOBLIN_FLEE s later he is gone in a puff of magic. Killed: 10 gold coins. */
#ifndef BRW_GOBLIN_H
#define BRW_GOBLIN_H

#include "play.h"

#define GOBLIN_FIRST 300.0  /* s of play before the first (5 min) */
#define GOBLIN_EVERY 600.0  /* then every 10 min */

void goblin_update(Play *p, f32 dt);
/* his way out: which way to run from hero (mx, mz: a unit vector) - round walls, water and drops; returns 1 = jump now */
int goblin_steer(const World *w, const Actor *a, Vec3 hero, f32 t, f32 dt, f32 *mx, f32 *mz);
void goblin_draw(Play *p); /* his golden glow */

#endif
