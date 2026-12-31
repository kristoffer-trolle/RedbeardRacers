/* What the Brickosaurus leaves behind it (kaiju.c): a big lump of lava. Where it lands it runs out into a pool of lava over the
 * ground, cools to black stone after LAVA_T and is gone after STONE_T more. One at a time. */
#ifndef BRW_KAIJUDUNG_H
#define BRW_KAIJUDUNG_H

#include "play.h"

#define LAVA_R 25.0f
#define LAVA_T 10.0f
#define STONE_T 10.0f

void dung_init(Arena *a);
int dung_busy(void);                              /* one is about */
void dung_out(Vec3 top, f32 k);                   /* on its way out: its upper end, how much of it (0..1); 0: none after all */
void dung_drop(void);                             /* lets go of it */
int dung_update(Play *p, f32 dt, Vec3 *at);       /* 1: it hit the ground now, at */
int dung_lava(Vec3 *at, f32 *r);                  /* there is hot lava on the ground: where, how wide */
void dung_draw(const Play *p);
void dung_glow(const Play *p);
void dung_censor(const Play *p, Vec3 at, f32 size); /* a square of coarse picture dots in front of there */

#endif
