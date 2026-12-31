/* Fire on the roofs: the Brickosaurus breathes at a house and its roof burns for a minute. Only to look at - it hurts nobody and
 * changes nothing. The houses: World.house. */
#ifndef BRW_HOUSEFIRE_H
#define BRW_HOUSEFIRE_H

#include "play.h"

#define HFIRE_T 60.0f

void housefire_init(Arena *a);
void housefire_check(const World *w); /* test: BRW_LOGHOUSES */
int housefire_roof(const World *w, f32 x, f32 z, Vec3 *top);          /* 1: a roof there; top: the place on it */
int housefire_find(const World *w, Vec3 at, Vec3 f, Vec3 *top);       /* a roof ahead (f) of at that does not burn yet */
int housefire_light(const World *w, Vec3 top);                        /* it burns from now on */
void housefire_update(f32 dt);
void housefire_draw(const Play *p);
void housefire_glow(const Play *p);

#endif
